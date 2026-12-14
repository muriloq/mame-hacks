# license:BSD-3-Clause
# copyright-holders:Murilo Queiroz
import importlib.util
from pathlib import Path
import unittest
import tempfile
import json
import sys
from types import SimpleNamespace
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts/commando"))

import mame_worker as runtime
import search_policy as policy

spec = importlib.util.spec_from_file_location(
    "commando_beam", Path(__file__).resolve().parents[2] / "scripts/commando/beam.py"
)
beam = importlib.util.module_from_spec(spec)
spec.loader.exec_module(beam)


def node(identifier, x=100, progress=10, stage=0):
    return {
        "id": identifier,
        "elapsed": 60,
        "air_used": False,
        "obs": {
            "stage": stage,
            "progress": progress,
            "score": 0,
            "fort": 0,
            "remaining": 0,
            "phase": 4,
            "exit": 0,
            "y": 60,
            "x": x,
            "threat": 100,
            "air_active": False,
            "grenades": 6,
        },
    }


class BeamPlanning(unittest.TestCase):
    def test_resume_preserves_pending_cursor_inputs_and_unique_id_sequence(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            exe = root / "commando"
            exe.write_bytes(b"same executable")
            state = {
                "format": 1,
                "exe_sha256": runtime.digest(exe),
                "target_stage": 8,
                "status": "interrupted",
                "error": "stopped",
                "next_id": 42,
                "pending": {"jobs": [{"parent": "a"}], "cursor": 1, "nodes": []},
                "best": {"path": ["a"]},
            }
            (root / "search-state.json").write_text(json.dumps(state))
            args = SimpleNamespace(
                output=root, resume=True, seed_search=None, exe=exe, target_stage=None
            )
            resumed = beam.setup(args)
            self.assertEqual(resumed["pending"], state["pending"])
            self.assertEqual(resumed["next_id"], 42)
            self.assertEqual(resumed["best"]["path"], ["a"])
            self.assertEqual(resumed["target_stage"], 8)
            self.assertNotIn("error", resumed)
            exe.write_bytes(b"different executable")
            with self.assertRaisesRegex(ValueError, "Executable changed"):
                beam.setup(args)

    def test_verified_prefix_can_seed_eight_stage_search_without_changing_source(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            source = root / "level1"
            output = root / "all-stages"
            exe = root / "commando"
            exe.write_bytes(b"fixed executable")
            for name in ("cfg", "state/commando", "inputs", "results"):
                (source / name).mkdir(parents=True, exist_ok=True)
            (source / "cfg/commando.cfg").write_text("<settings />")
            for name in ("origin", "a"):
                (source / "state/commando" / f"{name}.sta").write_bytes(b"state")
            (source / "inputs/a.tsv").write_text("input\n")
            for suffix in ("json", "ram", "driver"):
                (source / "results" / f"a.{suffix}").write_bytes(b"data")
            (source / "results/root.json").write_text("{}")
            seed = node("a", stage=1)
            seed["path"] = ["a"]
            old = {
                "exe_sha256": runtime.digest(exe),
                "checkpoint_sha256": "checkpoint",
                "best": seed,
                "depth": 45,
                "jobs": 3234,
                "next_id": 3284,
            }
            (source / "search-state.json").write_text(json.dumps(old))
            before = (source / "search-state.json").read_bytes()
            args = SimpleNamespace(
                output=output, resume=False, seed_search=source, exe=exe, target_stage=8
            )
            state = beam.setup(args)
            self.assertEqual(state["target_stage"], 8)
            self.assertEqual(state["beam"][0]["path"], ["a"])
            self.assertEqual(state["best"]["obs"]["stage"], 1)
            self.assertEqual((output / "inputs/a.tsv").read_text(), "input\n")
            self.assertEqual((source / "search-state.json").read_bytes(), before)

    def test_progress_update_retries_transient_windows_lock(self):
        with tempfile.TemporaryDirectory() as folder:
            target = Path(folder) / "progress.json"
            original = runtime.os.replace
            attempts = []

            def replace(source, destination):
                attempts.append(1)
                if len(attempts) == 1:
                    raise PermissionError("File briefly open by a reader")
                return original(source, destination)

            with patch.object(runtime.os, "replace", side_effect=replace), patch.object(
                runtime.time, "sleep"
            ):
                runtime.atomic_json(target, {"saved": True})
            self.assertEqual(len(attempts), 2)
            self.assertIn("true", target.read_text())

    def test_binary_fields_are_compared_independent_of_serialization_order(self):
        with tempfile.TemporaryDirectory() as folder:
            a, b = Path(folder) / "a", Path(folder) / "b"
            a.write_bytes(b"0/m_z=\xff\x000/m_a=\x80")
            b.write_bytes(b"0/m_a=\x800/m_z=\xff\x00")
            schema = {"0/m_a": 1, "0/m_z": 2}
            self.assertEqual(
                runtime.canonical_driver(a, schema), runtime.canonical_driver(b, schema)
            )

    def test_missing_driver_field_is_rejected(self):
        with tempfile.TemporaryDirectory() as folder:
            a = Path(folder) / "a"
            a.write_bytes(b"0/m_a=x")
            with self.assertRaises(ValueError):
                runtime.canonical_driver(a, {"0/m_a": 1, "0/m_b": 2})

    def test_actual_stage_transition_dominates_score(self):
        a = node("a", progress=1792)
        a["obs"]["score"] = 999999
        self.assertGreater(policy.rank(node("win", stage=1)), policy.rank(a))

    def test_spatial_alternatives_survive(self):
        a = node("a", x=100, progress=20)
        b = node("b", x=101, progress=19)
        c = node("c", x=170, progress=18)
        self.assertEqual([x["id"] for x in policy.select([a, b, c], 2)], ["a", "c"])

    def test_air_support_is_requested_until_used(self):
        a = node("a")
        self.assertTrue(all(action["air"] == 1 for action in policy.candidates(a, 0)))
        a["air_used"] = True
        self.assertTrue(all(action["air"] == 0 for action in policy.candidates(a, 0)))

    def test_end_sequence_waits_for_counter(self):
        a = node("a")
        a["obs"]["exit"] = 1
        actions = policy.candidates(a, 0)
        self.assertEqual(len(actions), 1)
        self.assertEqual(actions[0]["move"], -1)
        self.assertGreater(actions[0]["frames"], 60)

    def test_danger_shortens_action_horizon(self):
        a = node("a")
        a["obs"]["threat"] = 20
        self.assertTrue(all(action["frames"] < 60 for action in policy.candidates(a, 0)))


if __name__ == "__main__":
    unittest.main()

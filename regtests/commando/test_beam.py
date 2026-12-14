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
    def test_stage_target_accepts_twelve_and_rejects_counter_wrap(self):
        self.assertEqual(beam.stage_target("12"), 12)
        for value in ("0", "256", "-1"):
            with self.assertRaises(beam.argparse.ArgumentTypeError):
                beam.stage_target(value)

    def test_resume_preserves_pending_cursor_inputs_and_unique_id_sequence(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            exe = root / "commando"
            exe.write_bytes(b"same executable")
            state = {
                "format": 1,
                "worker_protocol": 2,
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
            legacy = dict(state)
            legacy.pop("worker_protocol")
            (root / "search-state.json").write_text(json.dumps(legacy))
            with self.assertRaisesRegex(ValueError, "Input handoff changed"):
                beam.setup(args)
            (root / "search-state.json").write_text(json.dumps(state))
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
                "worker_protocol": 2,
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

    def test_stalled_frontier_preserves_escape_lanes(self):
        center = [node(str(i), x=100 + i, progress=100) for i in range(8)]
        left, right = node("left", x=20, progress=90), node("right", x=220, progress=90)
        kept = policy.select(center + [left, right], 6, explore=True)
        self.assertIn("left", [n["id"] for n in kept])
        self.assertIn("right", [n["id"] for n in kept])
        self.assertEqual(len(kept), 6)
        actions = policy.candidates(center[0], 6)
        self.assertTrue(any(a["move"] == 12 and a["frames"] >= 120 for a in actions))

    def test_air_support_is_reserved_for_fort_or_stock_above_sixteen(self):
        a = node("a")
        self.assertTrue(all(action["air"] == 0 for action in policy.candidates(a, 0)))
        a["obs"]["fort"] = 1
        self.assertTrue(all(action["air"] == 1 for action in policy.candidates(a, 0)))
        a["air_used"] = True
        # A global 'used once' flag must not suppress support in later stages.
        self.assertTrue(all(action["air"] == 1 for action in policy.candidates(a, 0)))
        a["objectives"] = {"air_end_stages": [0]}
        self.assertTrue(all(action["air"] == 0 for action in policy.candidates(a, 0)))
        a["obs"]["stage"] = 1
        self.assertTrue(all(action["air"] == 1 for action in policy.candidates(a, 0)))
        a["obs"].update(fort=0, grenades=16)
        self.assertTrue(all(action["air"] == 0 for action in policy.candidates(a, 0)))
        a["obs"]["grenades"] = 17
        self.assertTrue(all(action["air"] == 1 for action in policy.candidates(a, 0)))
        a["obs"]["air_active"] = True
        self.assertTrue(all(action["air"] == 0 for action in policy.candidates(a, 0)))

    def test_objective_rewards_can_justify_a_short_detour(self):
        forward = node("forward", progress=100)
        for metric in ("grenades_collected", "officers_killed", "structures_destroyed"):
            detour = node("detour", progress=80)
            detour["objectives"] = {metric: 1}
            self.assertGreater(policy.rank(detour), policy.rank(forward), metric)

    def test_route_counters_are_cumulative_and_sibling_independent(self):
        parent = node("parent")
        parent["path"] = []
        observation = dict(
            parent["obs"],
            frames=24,
            air_used=True,
            air_calls=1,
            air_fort_stage=0,
            grenades_collected=3,
            officers_killed=1,
        )
        first = policy.extend_node(parent, observation, "first")
        second = policy.extend_node(first, observation, "second")
        sibling = policy.extend_node(parent, dict(observation, air_calls=0), "sibling")
        self.assertEqual(second["objectives"]["grenades_collected"], 6)
        self.assertEqual(second["objectives"]["air_end_stages"], [0])
        self.assertEqual(second["objectives"]["air_calls"], 2)
        self.assertEqual(sibling["objectives"]["air_calls"], 0)
        self.assertNotIn("objectives", parent)

    def test_pickup_and_priority_targets_add_actions(self):
        a = node("targets")
        a["obs"].update(
            pickup_distance=40,
            pickup_dx=40,
            pickup_dy=0,
            officer_distance=80,
            officer_dx=0,
            officer_dy=80,
            structure_distance=80,
            structure_dx=0,
            structure_dy=80,
        )
        actions = policy.candidates(a, 0)
        self.assertTrue(any(x["move"] == 4 and x["frames"] <= 24 for x in actions))
        self.assertTrue(any(x["aim"] == "officer" for x in actions))
        self.assertTrue(any(x["aim"] == "structure" and x["grenade"] for x in actions))
        a["obs"]["grenades"] = 0
        self.assertFalse(any(x["grenade"] for x in policy.candidates(a, 0)))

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

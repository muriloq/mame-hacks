# license:BSD-3-Clause
# copyright-holders:Murilo Queiroz
"""Pure file/input tests. Never launch MAME or a determinism experiment."""

import importlib.util
from pathlib import Path
import struct
import tempfile
from types import SimpleNamespace
import unittest

SPEC = importlib.util.spec_from_file_location(
    "commando_determinism", Path(__file__).resolve().parents[2] / "scripts/commando/determinism.py"
)
runner = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(runner)


class DeterminismFiles(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.directory = Path(self.tmp.name)
        self.sections = [
            {"name": "rng", "scope": "strict", "bytes": 2, "address": None},
            {"name": "work_ram", "scope": "gameplay", "bytes": 3, "address": 0xE100},
        ]

    def trace(self, name, records):
        path = self.directory / name
        with path.open("wb") as output:
            output.write(runner.HEADER.pack(runner.MAGIC, 5, len(records)))
            for index, record in enumerate(records):
                output.write(struct.pack("<I", index) + record)
        return path

    def test_exact_replay_including_checkpoint(self):
        a = self.trace("a", [b"12345", b"abcde"])
        b = self.trace("b", [b"12345", b"abcde"])
        result = runner.compare_traces(a, b, self.sections, 1)
        self.assertTrue(result["strict_match"])
        self.assertTrue(result["gameplay_match"])
        self.assertIsNone(result["first_difference"])

    def test_internal_rng_divergence_is_not_a_pass(self):
        a = self.trace("a", [b"12345", b"abcde"])
        b = self.trace("b", [b"02345", b"abcde"])
        result = runner.compare_traces(a, b, self.sections, 1)
        self.assertFalse(result["strict_match"])
        self.assertTrue(result["gameplay_match"])
        self.assertEqual(result["first_difference"]["frame"], 0)
        self.assertEqual(result["first_difference"]["section"], "rng")

    def test_gameplay_address_even_when_rng_also_differs(self):
        a = self.trace("a", [b"12345", b"abcde"])
        b = self.trace("b", [b"12345", b"XbcYe"])
        result = runner.compare_traces(a, b, self.sections, 1)
        self.assertFalse(result["gameplay_match"])
        self.assertEqual(result["first_gameplay_difference"]["frame"], 1)
        self.assertEqual(result["first_gameplay_difference"]["address"], "0xe101")
        self.assertEqual(result["first_difference"]["section"], "rng")

    def test_truncated_and_extra_records_rejected(self):
        a = self.trace("a", [b"12345", b"abcde"])
        b = self.trace("b", [b"12345", b"abcde"])
        original = b.read_bytes()
        for broken in (original[:-1], original + b"x", original[:8]):
            b.write_bytes(broken)
            with self.assertRaises(ValueError):
                runner.compare_traces(a, b, self.sections, 1)

    def test_frame_indices_must_align(self):
        a = self.trace("a", [b"12345", b"abcde"])
        b = self.trace("b", [b"12345", b"abcde"])
        raw = bytearray(b.read_bytes())
        raw[16:20] = struct.pack("<I", 99)
        b.write_bytes(raw)
        with self.assertRaises(ValueError):
            runner.compare_traces(a, b, self.sections, 1)

    def test_inputs_repeat_exactly_and_keep_air_support_pulse(self):
        document = {"version": 1, "segments": runner.default_segments()}
        actions = runner.expand_actions(document, 1200)
        self.assertEqual(actions[:600], actions[600:])
        self.assertEqual(sum(a["air_support"] for a in actions), 6)
        self.assertEqual(runner.axis_values(0), (32768, 8768))
        self.assertEqual(runner.axis_values(4), (56768, 32768))
        self.assertEqual(runner.axis_values(None), (32768, 32768))

    def test_malformed_actions_rejected(self):
        for document in (
            [],
            {},
            {"version": 1, "segments": []},
            {"version": 1, "segments": [{"frames": 1, "move": 16}]},
            {"version": 1, "segments": [{"frames": True}]},
            {"version": 1, "segments": [{"frames": 1, "air_support": 1}]},
            {"version": 1, "segments": [{"frames": 1, "unknown": 2}]},
        ):
            with self.assertRaises(ValueError):
                runner.expand_actions(document)

    def test_existing_experiment_not_overwritten(self):
        (self.directory / "precious.bin").write_bytes(b"keep")

        class Args:
            output = self.directory

        with self.assertRaises(ValueError):
            runner.prepare(Args(), [], {})
        self.assertEqual((self.directory / "precious.bin").read_bytes(), b"keep")

    def test_prepare_creates_isolated_inputs_without_launching(self):
        output = self.directory / "experiment with spaces"
        args = SimpleNamespace(
            output=output,
            checkpoint=None,
            original_bullets=False,
            trials=3,
            exe=self.directory / "commando.exe",
            rompath=self.directory / "roms",
        )
        document = {"version": 1, "segments": runner.default_segments()}
        actions = runner.expand_actions(document, 60)
        command = runner.prepare(args, actions, document)
        self.assertEqual(command[0], str(args.exe))
        self.assertIn("-nojoystick", command)
        self.assertIn("-noreadconfig", command)
        self.assertEqual(len((output / "actions.tsv").read_text().splitlines()), 60)
        self.assertIn("existing_checkpoint = false", (output / "config.lua").read_text())
        self.assertIn(
            'mask="24" defvalue="0" value="16"', (output / "cfg/commando.cfg").read_text()
        )
        self.assertFalse((output / "mame.log").exists())


if __name__ == "__main__":
    unittest.main()

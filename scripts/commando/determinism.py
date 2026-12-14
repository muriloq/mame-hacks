#!/usr/bin/env python3
# license:BSD-3-Clause
# copyright-holders:Murilo Queiroz
"""External Commando determinism experiment. Does not run on import.

Launch with native Windows Python for Windows MAME, or native Python for Linux
MAME. Every trial reloads the same scheduled save state. No emulator changes,
RAM writes, invincibility, agent service, or third-party Python packages.
"""

import argparse
import csv
import hashlib
import json
import math
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import time

MAGIC = b"CMDDET1\0"
HEADER = struct.Struct("<8sII")
INDEX = struct.Struct("<I")
HERE = Path(__file__).resolve().parent


def sha256(path):
    result = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(1024 * 1024), b""):
            result.update(block)
    return result.hexdigest()


def default_segments():
    return [
        {"frames": 3, "move": 0, "aim": 0, "air_support": True},
        {"frames": 117, "move": 0, "aim": 0},
        {"frames": 120, "move": 1, "aim": 2},
        {"frames": 120, "move": 15, "aim": 14},
        {"frames": 120, "move": 0, "aim": 0},
        {"frames": 60, "move": 2, "aim": 4},
        {"frames": 60, "move": None, "aim": 0},
    ]


def expand_actions(document, frames=None):
    if (
        not isinstance(document, dict)
        or document.get("version") != 1
        or not isinstance(document.get("segments"), list)
    ):
        raise ValueError("Action JSON needs version: 1 and a segments list")
    result = []
    allowed = {"frames", "move", "aim", "fire", "grenade", "air_support"}
    for segment in document["segments"]:
        if not isinstance(segment, dict) or set(segment) - allowed:
            raise ValueError(f"Unknown action fields: {segment!r}")
        count = segment.get("frames")
        if type(count) is not int or not 1 <= count <= 1_000_000:
            raise ValueError("Each segment needs a positive integer frames value <= 1000000")
        action = {}
        for stick in ("move", "aim"):
            value = segment.get(stick)
            if value is not None and (type(value) is not int or not 0 <= value < 16):
                raise ValueError(f"{stick} must be null or an integer from 0 through 15")
            action[stick] = value
        for button in ("fire", "grenade", "air_support"):
            value = segment.get(button, False)
            if type(value) is not bool:
                raise ValueError(f"{button} must be true or false")
            action[button] = value
        if len(result) + count > 1_000_000:
            raise ValueError("Input sequence exceeds 1000000 frames")
        result.extend([action] * count)
    if not result:
        raise ValueError("Input sequence is empty")
    if frames is not None:
        if type(frames) is not int or not 1 <= frames <= 1_000_000:
            raise ValueError("--frames must be between 1 and 1000000")
        result = (result * ((frames + len(result) - 1) // len(result)))[:frames]
    return result


def axis_values(sector):
    if sector is None:
        return 32768, 32768
    angle = sector * 2 * math.pi / 16
    return 32768 + round(24000 * math.sin(angle)), 32768 - round(24000 * math.cos(angle))


def write_actions(path, actions):
    with path.open("w", newline="", encoding="ascii") as output:
        for action in actions:
            values = (
                *axis_values(action["move"]),
                *axis_values(action["aim"]),
                *(int(action[key]) for key in ("fire", "grenade", "air_support")),
            )
            output.write("\t".join(map(str, values)) + "\n")


def read_sections(path):
    with path.open(encoding="utf-8", newline="") as source:
        sections = list(csv.DictReader(source, delimiter="\t"))
    for section in sections:
        section["bytes"] = int(section["bytes"])
        section["address"] = int(section["address"]) if section["address"] else None
        if section["bytes"] < 0 or section["scope"] not in ("gameplay", "strict"):
            raise ValueError("Invalid trace schema")
    if not sections:
        raise ValueError("Empty trace schema")
    return sections


def read_header(source, payload_bytes, records):
    raw = source.read(HEADER.size)
    if len(raw) != HEADER.size or HEADER.unpack(raw) != (MAGIC, payload_bytes, records):
        raise ValueError(f"Invalid/truncated trace header: {source.name}")


def describe_difference(frame, sections, before, after):
    offset = 0
    for section in sections:
        end = offset + section["bytes"]
        a, b = before[offset:end], after[offset:end]
        if a != b:
            index = next(i for i, pair in enumerate(zip(a, b)) if pair[0] != pair[1])
            address = section["address"]
            return {
                "frame": frame,
                "scope": section["scope"],
                "section": section["name"],
                "section_offset": index,
                "address": f"0x{address + index:04x}" if address is not None else None,
                "reference_byte": a[index],
                "replay_byte": b[index],
            }
        offset = end
    return None


def compare_traces(reference, replay, sections, frames):
    payload_bytes = sum(section["bytes"] for section in sections)
    result = {
        "gameplay_match": True,
        "strict_match": True,
        "first_difference": None,
        "first_gameplay_difference": None,
    }
    ranges, offset = [], 0
    for section in sections:
        if section["scope"] == "gameplay":
            ranges.append((offset, offset + section["bytes"]))
        offset += section["bytes"]
    with reference.open("rb") as left, replay.open("rb") as right:
        read_header(left, payload_bytes, frames + 1)
        read_header(right, payload_bytes, frames + 1)
        for frame in range(frames + 1):
            a, b = left.read(INDEX.size + payload_bytes), right.read(INDEX.size + payload_bytes)
            if len(a) != INDEX.size + payload_bytes or len(b) != len(a):
                raise ValueError(f"Truncated trace at frame {frame}")
            if INDEX.unpack(a[:4])[0] != frame or INDEX.unpack(b[:4])[0] != frame:
                raise ValueError(f"Incorrect frame index at frame {frame}")
            a, b = a[4:], b[4:]
            if a != b:
                result["strict_match"] = False
                if result["first_difference"] is None:
                    result["first_difference"] = describe_difference(frame, sections, a, b)
                if any(a[start:end] != b[start:end] for start, end in ranges):
                    result["gameplay_match"] = False
                    if result["first_gameplay_difference"] is None:
                        # Restrict diagnostics to differing gameplay sections even
                        # when an earlier strict-only section differs this frame.
                        masked = bytearray(b)
                        start = 0
                        for section in sections:
                            end = start + section["bytes"]
                            if section["scope"] != "gameplay":
                                masked[start:end] = a[start:end]
                            start = end
                        result["first_gameplay_difference"] = describe_difference(
                            frame, sections, a, masked
                        )
        if left.read(1) or right.read(1):
            raise ValueError("Unexpected trailing trace records")
    return result


def coverage(path):
    result = {}
    for line in path.read_text().splitlines():
        key, value = line.split("\t")
        result[key] = int(value)
    if set(result) != {"air_active", "air_grenades", "alive_frames", "scroll_changes"}:
        raise ValueError(f"Incomplete coverage file: {path}")
    return result


def run_emulator(command, output, timeout):
    event_offset = 0
    with (output / "mame.log").open("wb") as log:
        process = subprocess.Popen(command, cwd=output, stdout=log, stderr=subprocess.STDOUT)
        try:
            deadline = time.monotonic() + timeout
            while True:
                events = output / "events.tsv"
                if events.exists():
                    with events.open(encoding="utf-8") as source:
                        source.seek(event_offset)
                        message = source.read()
                        event_offset = source.tell()
                    if message:
                        print(message, end="", flush=True)
                try:
                    code = process.wait(timeout=0.5)
                    break
                except subprocess.TimeoutExpired:
                    if time.monotonic() >= deadline:
                        raise TimeoutError(
                            f"MAME exceeded --timeout {timeout}s; inspect mame.log and events.tsv"
                        )
            if code:
                raise RuntimeError(f'MAME exited with code {code}; inspect {output / "mame.log"}')
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait()
    text = (output / "mame.log").read_text(errors="replace")
    if (
        "[LUA ERROR]" in text
        or (output / "failed.txt").exists()
        or not (output / "completed.txt").exists()
    ):
        message = (
            (output / "failed.txt").read_text()
            if (output / "failed.txt").exists()
            else "Lua script did not finish"
        )
        raise RuntimeError(message + f'; inspect {output / "mame.log"}')


def prepare(args, actions, document):
    output = args.output
    if output.exists() and any(output.iterdir()):
        raise ValueError(
            "--output must be a new or empty directory; existing experiments are preserved"
        )
    output.mkdir(parents=True, exist_ok=True)
    for directory in ("cfg", "state/commando", "nvram", "inp", "snap", "diff"):
        (output / directory).mkdir(parents=True, exist_ok=True)
    shutil.copy2(HERE / "determinism.lua", output / "determinism.lua")
    if args.checkpoint:
        shutil.copy2(args.checkpoint, output / "state/commando/origin.sta")
    (output / "actions.json").write_text(json.dumps(document, indent=2) + "\n", encoding="utf-8")
    write_actions(output / "actions.tsv", actions)
    (output / "config.lua").write_text(
        "return {\n"
        f" frames = {len(actions)}, trials = {args.trials},\n"
        f" more_bullets = {str(not args.original_bullets).lower()},\n"
        f" existing_checkpoint = {str(bool(args.checkpoint)).lower()},\n"
        f" watchdog_frames = {7000 + args.trials * (len(actions) + 300)},\n"
        "}\n",
        encoding="ascii",
    )
    ports = [
        (":DUAL_STICK", 1, 1),
        (":DUAL_STICK", 6, 4),
        (":DUAL_STICK", 24, 16),
        (":ENHANCEMENTS", 1, 1),
        (":ENHANCEMENTS", 2, 0 if args.original_bullets else 2),
    ]
    config = "".join(
        f'<port tag="{tag}" type="CONFIG" mask="{mask}" defvalue="0" value="{value}" />'
        for tag, mask, value in ports
    )
    (output / "cfg/commando.cfg").write_text(
        '<mameconfig version="10"><system name="commando"><input>'
        + config
        + "</input></system></mameconfig>",
        encoding="utf-8",
    )
    return [
        str(args.exe),
        "commando",
        "-noreadconfig",
        "-noplugins",
        "-rompath",
        str(args.rompath),
        "-cfg_directory",
        "cfg",
        "-state_directory",
        "state",
        "-nvram_directory",
        "nvram",
        "-input_directory",
        "inp",
        "-snapshot_directory",
        "snap",
        "-diff_directory",
        "diff",
        "-autoboot_delay",
        "0",
        "-autoboot_script",
        str(output / "determinism.lua"),
        "-video",
        "none",
        "-sound",
        "none",
        "-nojoystick",
        "-nomouse",
        "-nolightgun",
        "-nothrottle",
        "-skip_gameinfo",
    ]


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--exe", type=Path, required=True, help="Current commando.exe or mame-hacks.exe"
    )
    parser.add_argument(
        "--rompath", type=Path, required=True, help="Directory containing commando.zip"
    )
    parser.add_argument("--output", type=Path, required=True, help="New/empty experiment directory")
    parser.add_argument("--trials", type=int, default=3)
    parser.add_argument(
        "--frames", type=int, help="Default: 600; repeats/truncates actions to this length"
    )
    parser.add_argument(
        "--actions", type=Path, help="Custom version-1 action JSON; default: built-in demonstration"
    )
    parser.add_argument(
        "--checkpoint", type=Path, help="Optional compatible .sta; otherwise boot and create one"
    )
    parser.add_argument(
        "--timeout", type=float, default=600, help="Whole MAME process timeout in seconds"
    )
    parser.add_argument(
        "--original-bullets", action="store_true", help="Six slots instead of More Bullets"
    )
    args = parser.parse_args(argv)
    for key in ("exe", "rompath", "output", "actions", "checkpoint"):
        value = getattr(args, key)
        if value is not None:
            setattr(args, key, value.expanduser().resolve())
    if not args.exe.is_file() or not args.rompath.is_dir():
        parser.error("--exe must name an executable file and --rompath an existing directory")
    if os.name != "nt" and args.exe.suffix.lower() == ".exe":
        parser.error(
            "Use native Windows Python for a Windows .exe (PowerShell or MSYS2 UCRT64), not WSL Python"
        )
    if not 2 <= args.trials <= 100 or not math.isfinite(args.timeout) or args.timeout <= 0:
        parser.error("--trials must be 2..100 and --timeout must be positive")
    if (
        args.actions
        and not args.actions.is_file()
        or args.checkpoint
        and not args.checkpoint.is_file()
    ):
        parser.error("--actions/--checkpoint must name existing files")
    try:
        document = (
            json.loads(args.actions.read_text(encoding="utf-8"))
            if args.actions
            else {"version": 1, "segments": default_segments()}
        )
        actions = expand_actions(
            document, args.frames if args.frames is not None else (None if args.actions else 600)
        )
        command = prepare(args, actions, document)
    except (OSError, ValueError, TypeError) as error:
        parser.error(str(error))
    manifest = {
        "format": 1,
        "status": "prepared",
        "exe": str(args.exe),
        "exe_sha256": sha256(args.exe),
        "lua_sha256": sha256(args.output / "determinism.lua"),
        "actions_sha256": sha256(args.output / "actions.tsv"),
        "frames": len(actions),
        "trials": args.trials,
        "settings": {
            "aim_directions": 16,
            "movement_directions": 16,
            "dual_stick": True,
            "air_support": True,
            "more_bullets": not args.original_bullets,
            "normal_damage": True,
        },
        "command": command,
        "python": sys.version,
        "comparisons": [],
    }
    manifest_path = args.output / "result.json"
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(
        f"External determinism check: {args.trials} trials of {len(actions)} input frames.",
        flush=True,
    )
    print(f"Artifacts: {args.output}", flush=True)
    started = time.monotonic()
    try:
        run_emulator(command, args.output, args.timeout)
        sections = read_sections(args.output / "sections.tsv")
        reference = args.output / "trial-001.bin"
        # Validate the reference even if all other trials are identical/truncated.
        compare_traces(reference, reference, sections, len(actions))
        for trial in range(2, args.trials + 1):
            replay = args.output / f"trial-{trial:03d}.bin"
            comparison = compare_traces(reference, replay, sections, len(actions))
            comparison["trial"] = trial
            comparison["trace_sha256"] = sha256(replay)
            manifest["comparisons"].append(comparison)
        manifest["reference_sha256"] = sha256(reference)
        manifest["checkpoint_sha256"] = sha256(args.output / "state/commando/origin.sta")
        manifest["coverage"] = [
            coverage(args.output / f"coverage-{trial:03d}.tsv")
            for trial in range(1, args.trials + 1)
        ]
        manifest["gameplay_match"] = all(c["gameplay_match"] for c in manifest["comparisons"])
        manifest["strict_match"] = all(c["strict_match"] for c in manifest["comparisons"])
        exercised = all(
            c["air_active"] and c["air_grenades"] > 0 and c["scroll_changes"] > 0
            for c in manifest["coverage"]
        )
        manifest["status"] = (
            "divergent"
            if not manifest["strict_match"]
            else "pass" if exercised else "insufficient_coverage"
        )
        manifest["record_bytes"] = sum(section["bytes"] for section in sections) + INDEX.size
        manifest["coverage_notes"] = {
            "scores": "Full work RAM and foreground video RAM compared; numeric score is not separately decoded.",
            "strict": "Every allocated MAME save item is compared, including global RNG, CPUs and devices.",
            "scope": "Only this checkpoint and input sequence are verified; this is not a proof for all stages or inputs.",
        }
        code = {"pass": 0, "divergent": 1, "insufficient_coverage": 3}[manifest["status"]]
    except (OSError, ValueError, RuntimeError, TimeoutError, KeyboardInterrupt) as error:
        manifest["status"], manifest["error"] = "error", str(error) or "Interrupted"
        code = 2
    finally:
        manifest["wall_seconds"] = round(time.monotonic() - started, 3)
        manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f'{manifest["status"].upper()}: {manifest_path}', flush=True)
    for comparison in manifest["comparisons"]:
        if comparison["first_difference"]:
            print(
                f'Trial {comparison["trial"]}, first difference: {comparison["first_difference"]}'
            )
    if manifest["status"] == "insufficient_coverage":
        print(
            "Identical traces, but Air Support activation/drop and vertical scrolling were not all observed. Use a longer/better action sequence."
        )
    if "error" in manifest:
        print(manifest["error"], file=sys.stderr)
    return code


if __name__ == "__main__":
    raise SystemExit(main())

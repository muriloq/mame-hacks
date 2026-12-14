#!/usr/bin/env python3
# license:BSD-3-Clause
# copyright-holders:Murilo Queiroz
"""MAME subprocess transport, atomic artifacts and endpoint signatures.

Shared by search and recording; importing this module never starts MAME.
"""

import hashlib
import json
import os
import subprocess
import time


def read_bytes(path):
    # Windows can briefly keep a just-renamed result locked (e.g. scanning).
    deadline = time.monotonic() + 5
    while True:
        try:
            return path.read_bytes()
        except PermissionError:
            if time.monotonic() >= deadline:
                raise
            time.sleep(0.02)


def digest(path):
    return hashlib.sha256(read_bytes(path)).hexdigest()


def canonical_driver(path, schema):
    """Compare binary save fields by ASCII name, independent of file ordering."""
    raw, offset, values = read_bytes(path), 0, {}
    while offset < len(raw):
        end = raw.index(b"=", offset)
        key = raw[offset:end].decode("ascii")
        if key not in schema or key in values:
            raise ValueError(f"Invalid driver field {key!r} in {path}")
        size = schema[key]
        values[key] = raw[end + 1 : end + 1 + size]
        if len(values[key]) != size:
            raise ValueError(f"Truncated driver field {key!r}")
        offset = end + 1 + size
    if set(values) != set(schema):
        raise ValueError(f"Missing driver fields in {path}")
    return b"".join(key.encode("ascii") + b"=" + values[key] for key in sorted(values))


def endpoint_digest(output, identifier, schema):
    """Hash raw work RAM followed by canonical custom gameplay-driver state."""
    sha = hashlib.sha256()
    sha.update(read_bytes(output / "results" / f"{identifier}.ram"))
    sha.update(canonical_driver(output / "results" / f"{identifier}.driver", schema))
    return sha.hexdigest()


def atomic_json(path, value):
    """Publish a complete JSON file, allowing short Windows sharing violations."""
    temporary = path.with_suffix(path.suffix + ".tmp")
    temporary.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8")
    deadline = time.monotonic() + 5
    while True:
        try:
            os.replace(temporary, path)
            break
        except PermissionError:
            if time.monotonic() >= deadline:
                raise
            time.sleep(0.02)


class Worker:
    """Persistent MAME process controlled through one command file at a time.

    Shared artifacts have controller-assigned unique IDs; command files, schema,
    configuration and logs remain private to each worker directory.
    """

    def __init__(self, exe, rompath, output, record=False, shared=None):
        self.output = output
        self.artifacts = shared or output
        if shared:
            (output / "paths.lua").write_text(
                "return " + json.dumps(shared.as_posix() + "/", ensure_ascii=False) + "\n",
                encoding="utf-8",
            )
        else:
            (output / "paths.lua").unlink(missing_ok=True)
        request = output / "record-video.txt"
        if record:
            request.write_text("run.avi\n", encoding="ascii")
        else:
            request.unlink(missing_ok=True)
        self.log = (output / "worker.log").open("wb")
        (output / "worker-error.txt").unlink(missing_ok=True)
        (output / "worker-ready.txt").unlink(missing_ok=True)
        (output / "command.tsv").unlink(missing_ok=True)
        command = [
            str(exe),
            "commando",
            "-noreadconfig",
            "-noplugins",
            "-rompath",
            str(rompath),
            "-cfg_directory",
            "cfg",
            "-state_directory",
            str(self.artifacts / "state"),
            "-nvram_directory",
            "nvram",
            "-snapshot_directory",
            str(self.artifacts),
            "-autoboot_delay",
            "0",
            "-autoboot_script",
            str(output / "beam.lua"),
            "-video",
            "none",
            "-sound",
            "auto" if record else "none",
            "-frameskip",
            "0",
            "-nojoystick",
            "-nomouse",
            "-nolightgun",
            "-nothrottle",
            "-skip_gameinfo",
        ]
        self.process = subprocess.Popen(
            command, cwd=output, stdout=self.log, stderr=subprocess.STDOUT
        )
        try:
            self.wait_for(output / "worker-ready.txt", 90)
        except BaseException:
            self.close()
            raise

    def wait_for(self, path, timeout=120):
        deadline = time.monotonic() + timeout
        while not path.exists():
            failure = self.output / "worker-error.txt"
            if failure.exists():
                raise RuntimeError(failure.read_text())
            if self.process.poll() is not None:
                raise RuntimeError(f'MAME worker exited: {self.output / "worker.log"}')
            if time.monotonic() > deadline:
                raise TimeoutError(f"Worker timeout waiting for {path}; inspect worker.log")
            time.sleep(0.01)

    def job(self, identifier, parent, frames, move=-1, aim="auto", air=0, grenade=0):
        destination = self.artifacts / "results" / f"{identifier}.json"
        if destination.exists():
            raise RuntimeError(f"Refusing to overwrite job {identifier}")
        fields = [identifier, parent, identifier, frames, move, aim, air, grenade]
        command = self.output / "command.tsv"
        temporary = command.with_suffix(".tmp")
        temporary.write_text("\t".join(map(str, fields)) + "\n", encoding="ascii")
        os.replace(temporary, command)
        self.wait_for(destination)
        observation = json.loads(read_bytes(destination).decode("utf-8"))
        schema = json.loads(read_bytes(self.output / "driver-schema.json").decode("utf-8"))
        observation["digest"] = endpoint_digest(self.artifacts, identifier, schema)
        return observation

    def close(self):
        if self.process.poll() is None:
            command = self.output / "command.tsv"
            command.write_text("STOP\n", encoding="ascii")
            try:
                self.process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                self.process.terminate()
                self.process.wait(timeout=10)
        self.log.close()

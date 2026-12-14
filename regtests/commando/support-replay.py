#!/usr/bin/env python3
# license:BSD-3-Clause
# copyright-holders:Murilo Queiroz
"""Compare checkpoint branching with continuous replay on repeated Air Support.

Requires a local compatible MAME executable, ROMs and a saved search whose input
route calls support at least twice. Never edits game RAM or changes the source
search. Unlike normal resume, this explicit regression can test a newer build.
"""

import argparse
import json
from pathlib import Path
import shutil
import sys

TOOLS = Path(__file__).resolve().parents[2] / "scripts/commando"
sys.path.insert(0, str(TOOLS))
from beam import save_partial, verify
from mame_worker import Worker, digest
from search_policy import extend_node


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("exe", "rompath", "search", "output"):
        parser.add_argument("--" + key, type=Path, required=True)
    parser.add_argument("--min-support-calls", type=int, default=2)
    parser.add_argument(
        "--max-segments", type=int, help="Test a safe input prefix after handoff changes"
    )
    args = parser.parse_args()
    for key in ("exe", "rompath", "search", "output"):
        setattr(args, key, getattr(args, key).resolve())
    if args.output.exists() and any(args.output.iterdir()):
        parser.error("Output must be new or empty")
    source = json.loads((args.search / "search-state.json").read_text())
    route = source["best"]["path"]
    if args.max_segments is not None:
        if args.max_segments < 1:
            parser.error("--max-segments must be positive")
        route = route[: args.max_segments]
    for name in ("cfg", "state/commando", "nvram", "inputs", "results", "snap"):
        (args.output / name).mkdir(parents=True, exist_ok=True)
    for name in ("cfg/commando.cfg", "state/commando/origin.sta"):
        shutil.copy2(args.search / name, args.output / name)
    shutil.copy2(TOOLS / "beam.lua", args.output / "beam.lua")
    for segment in route:
        shutil.copy2(
            args.search / "inputs" / f"{segment}.tsv", args.output / "inputs" / f"{segment}.tsv"
        )
    worker = Worker(args.exe, args.rompath, args.output)
    state = None
    try:
        worker.job("root", "origin", 0)
        node = {"path": [], "elapsed": 0, "air_used": False}
        parent = "origin"
        # Every macro explicitly reloads its parent's checkpoint. This is the
        # branch-search side of the regression, not a second continuous replay.
        for index, segment in enumerate(route):
            old = json.loads((args.search / "results" / f"{segment}.json").read_text())
            identifier = f"branch-{index:05d}"
            observed = worker.job(identifier, parent, old["frames"], aim="file:" + segment)
            if observed["dead"]:
                raise RuntimeError(f"Input route lost a life or left gameplay at {segment}")
            node = extend_node(node, observed, identifier)
            parent = identifier
            if index % 10 == 0:
                print(f"Rebranched {index + 1}/{len(route)} segments", flush=True)
        if node["objectives"]["air_calls"] < args.min_support_calls:
            raise RuntimeError("Route did not exercise the required number of support calls")
        if (
            len(route) == len(source["best"]["path"])
            and node["obs"]["stage"] < source["best"]["obs"]["stage"]
        ):
            raise RuntimeError("Route did not reproduce the source's completed-stage counter")
        state = {
            "format": 1,
            "policy_version": 2,
            "worker_protocol": 2,
            "exe_sha256": digest(args.exe),
            "checkpoint_sha256": digest(args.output / "state/commando/origin.sta"),
            "depth": len(node["path"]),
            "jobs": len(node["path"]),
            "next_id": 1,
            "beam": [node],
            "best": node,
            "archive": {},
            "pending": None,
            "stagnant": 0,
            "status": "verifying",
            "target_stage": node["obs"]["stage"],
            "source_input_search": str(args.search),
        }
        # The other side loads origin once and continues with parent='='.
        verify(worker, args.output, state)
        state["status"] = "complete"
        save_partial(args.output, state)
        print(f"PASS: {len(node['path'])} matched endpoints; {node['objectives']}", flush=True)
    except BaseException:
        if state:
            state["status"] = "error"
            save_partial(args.output, state)
        raise
    finally:
        worker.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

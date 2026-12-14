#!/usr/bin/env python3
# license:BSD-3-Clause
# copyright-holders:Murilo Queiroz
"""External, resumable beam search for Commando; no LLM or RAM writes."""

import argparse
import concurrent.futures
import json
import os
from pathlib import Path
import shutil
import sys
import time

from mame_worker import Worker, atomic_json, digest, endpoint_digest, read_bytes
from search_policy import candidates, extend_node, rank, select

HERE = Path(__file__).resolve().parent
WORKER_PROTOCOL = 2


def stage_target(value):
    """The native completed-stage counter is one byte and must not wrap."""
    value = int(value)
    if not 1 <= value <= 255:
        raise argparse.ArgumentTypeError("target stage must be between 1 and 255")
    return value


def require_compatible_handoff(state):
    """Do not silently mix legacy button-sampling boundaries with new routes."""
    if state.get("worker_protocol") != WORKER_PROTOCOL and digest(
        HERE / "beam.lua"
    ) not in state.get("worker_revisions", []):
        raise ValueError(
            "Input handoff changed; use the original tools for this search or start a fresh search"
        )


def save_partial(output, state):
    """Persist pending work and publish a compact view of the best ranked route."""
    atomic_json(output / "search-state.json", state)
    best = state["best"]
    atomic_json(
        output / "best-partial.json",
        {
            "node": best,
            "depth": state["depth"],
            "jobs": state["jobs"],
            "status": state["status"],
            "resume": True,
        },
    )
    path = output / "state/commando" / f'{best["id"]}.sta'
    if path.exists():
        shutil.copy2(path, output / "best-partial.sta")
    o = best["obs"]
    atomic_json(
        output / "progress.json",
        {
            "status": state["status"],
            "depth": state["depth"],
            "jobs": state["jobs"],
            "frontier": len(state["beam"]),
            "best_progress": o["progress"],
            "stage": o["stage"],
            "fort": o["fort"],
            "remaining": o["remaining"],
            "enemies": o["enemies"],
            "score": o["score"],
            "lives": o["lives"],
            "elapsed_frames": best["elapsed"],
            "air_used": best["air_used"],
            "objectives": best.get("objectives", {}),
            "updated_at": time.time(),
        },
    )


def setup(args):
    """Create, resume or copy a prefix without changing saved-state format 1."""
    output = args.output
    if args.seed_search:
        if args.resume:
            raise ValueError("Choose --seed-search or --resume")
        if output.exists() and any(output.iterdir()):
            raise ValueError("Seed output must be new or empty")
        previous = json.loads((args.seed_search / "search-state.json").read_text())
        require_compatible_handoff(previous)
        if previous["exe_sha256"] != digest(args.exe):
            raise ValueError("Seed executable differs")
        for folder in ("cfg", "state/commando", "nvram", "results", "inputs", "snap"):
            (output / folder).mkdir(parents=True, exist_ok=True)
        shutil.copy2(args.seed_search / "cfg/commando.cfg", output / "cfg/commando.cfg")
        shutil.copy2(
            args.seed_search / "state/commando/origin.sta", output / "state/commando/origin.sta"
        )
        seed = previous["best"]
        shutil.copy2(
            args.seed_search / "state/commando" / f'{seed["id"]}.sta',
            output / "state/commando" / f'{seed["id"]}.sta',
        )
        for identifier in seed["path"]:
            shutil.copy2(
                args.seed_search / "inputs" / f"{identifier}.tsv",
                output / "inputs" / f"{identifier}.tsv",
            )
            for suffix in ("json", "ram", "driver"):
                shutil.copy2(
                    args.seed_search / "results" / f"{identifier}.{suffix}",
                    output / "results" / f"{identifier}.{suffix}",
                )
        shutil.copy2(args.seed_search / "results/root.json", output / "results/root.json")
        state = {
            "format": 1,
            "exe_sha256": previous["exe_sha256"],
            "checkpoint_sha256": previous["checkpoint_sha256"],
            "depth": previous["depth"],
            "jobs": previous["jobs"],
            "next_id": previous["next_id"],
            "beam": [seed],
            "best": seed,
            "archive": {},
            "stagnant": 0,
            "pending": None,
            "status": "searching",
            "restarts": 0,
            "seed_search": str(args.seed_search),
        }
    elif args.resume:
        state = json.loads((output / "search-state.json").read_text())
        require_compatible_handoff(state)
        if state["exe_sha256"] != digest(args.exe):
            raise ValueError(
                "Executable changed; saved search checkpoints require the original executable"
            )
    else:
        if output.exists() and any(output.iterdir()):
            raise ValueError("Use a new output directory or --resume")
        for folder in ("cfg", "state/commando", "nvram", "results", "inputs", "snap"):
            (output / folder).mkdir(parents=True, exist_ok=True)
        shutil.copy2(args.checkpoint, output / "state/commando/origin.sta")
        ports = "".join(
            f'<port tag="{tag}" type="CONFIG" mask="{mask}" defvalue="0" value="{value}" />'
            for tag, mask, value in [
                (":DUAL_STICK", 1, 1),
                (":DUAL_STICK", 6, 4),
                (":DUAL_STICK", 24, 16),
                (":ENHANCEMENTS", 1, 1),
                (":ENHANCEMENTS", 2, 2),
            ]
        )
        (output / "cfg/commando.cfg").write_text(
            '<mameconfig version="10"><system name="commando"><input>'
            + ports
            + "</input></system></mameconfig>"
        )
        state = {
            "format": 1,
            "exe_sha256": digest(args.exe),
            "checkpoint_sha256": digest(args.checkpoint),
            "depth": 0,
            "jobs": 0,
            "next_id": 1,
            "beam": [],
            "best": None,
            "archive": {},
            "stagnant": 0,
            "pending": None,
            "status": "searching",
            "restarts": 0,
        }
    state["target_stage"] = args.target_stage or state.get("target_stage", 1)
    state["policy_version"] = 2
    state["worker_protocol"] = WORKER_PROTOCOL
    state["status"] = "searching"
    state.pop("error", None)
    shutil.copy2(HERE / "beam.lua", output / "beam.lua")
    revisions = state.setdefault("worker_revisions", [])
    sha = digest(output / "beam.lua")
    if sha not in revisions:
        revisions.append(sha)
    return state


def verify(worker, output, state):
    """Replay exact inputs from origin with no loads between route segments."""
    best = state["best"]
    checks = []
    replay_node = {"path": [], "elapsed": 0, "air_used": False}
    for index, segment in enumerate(best["path"]):
        old = json.loads((output / "results" / f"{segment}.json").read_text())
        identifier = f'verify-{state["next_id"]:07d}'
        state["next_id"] += 1
        save_partial(output, state)
        result = worker.job(
            identifier, "origin" if index == 0 else "=", old["frames"], aim="file:" + segment
        )
        replay_node = extend_node(replay_node, result, identifier)
        schema = json.loads(read_bytes(output / "driver-schema.json").decode("utf-8"))
        matched = result["digest"] == endpoint_digest(output, segment, schema)
        checks.append(
            {
                "segment": segment,
                "verification": identifier,
                "matched": matched,
                "stage": result["stage"],
                "progress": result["progress"],
            }
        )
        atomic_json(
            output / "verification.json",
            {"complete": False, "checks": checks, "objectives": replay_node["objectives"]},
        )
        if not matched:
            raise RuntimeError(f"Continuous replay diverged at segment {index}: {segment}")
    final = checks[-1]
    if final["stage"] < state.get("target_stage", 1):
        raise RuntimeError("Replay did not reach the target stage counter")
    atomic_json(
        output / "verification.json",
        {
            "complete": True,
            "checks": checks,
            "level_1_complete": final["stage"] >= 1,
            "completed_stages": final["stage"],
            "target_stage": state.get("target_stage", 1),
            "objectives": replay_node["objectives"],
        },
    )
    # Preserve the exact input stream, not just a policy that might change later.
    with (output / "winning-inputs.tsv").open("wb") as destination:
        for segment in best["path"]:
            destination.write((output / "inputs" / f"{segment}.tsv").read_bytes())
    actions = []
    for line in (output / "winning-inputs.tsv").read_text().splitlines():
        row = tuple(map(int, line.split("\t")))
        if actions and actions[-1]["inputs"] == list(row):
            actions[-1]["frames"] += 1
        else:
            actions.append({"frames": 1, "inputs": list(row)})
    atomic_json(
        output / "winning-route.json",
        {
            "format": 1,
            "exe_sha256": state["exe_sha256"],
            "origin_sha256": state["checkpoint_sha256"],
            "checkpoint_barriers": best["path"],
            "frames": best["elapsed"],
            "segments": actions,
            "verified_without_intermediate_loads": True,
            "completed_stages": final["stage"],
            "objectives": replay_node["objectives"],
        },
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--rompath", type=Path, required=True)
    parser.add_argument("--checkpoint", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--width", type=int, default=6)
    parser.add_argument("--resume", action="store_true")
    parser.add_argument(
        "--seed-search", type=Path, help="Continue a verified winning prefix in a new directory"
    )
    parser.add_argument(
        "--target-stage",
        type=stage_target,
        help="Completed stages (1..255); 8 ends the first cycle, 12 continues four more",
    )
    parser.add_argument("--workers", type=int, default=1)
    parser.add_argument(
        "--max-depth",
        type=int,
        default=10000,
        help="Absolute depth limit; partial state is retained",
    )
    args = parser.parse_args()
    for key in ("exe", "rompath", "checkpoint", "output", "seed_search"):
        value = getattr(args, key)
        if value is not None:
            setattr(args, key, value.expanduser().resolve())
    if (
        not args.resume
        and not args.seed_search
        and (not args.checkpoint or not args.checkpoint.is_file())
    ):
        parser.error("A compatible initial --checkpoint is required for a new search")
    if not 1 <= args.width <= 64:
        parser.error("--width must be 1..64")
    if os.name != "nt" and args.exe.suffix.lower() == ".exe":
        parser.error("Use native Windows Python for Windows MAME")
    state = setup(args)
    worker = None
    workers = []
    executor = None
    try:
        if not 1 <= args.workers <= 16:
            raise ValueError("--workers must be 1..16")
        for index in range(args.workers):
            workspace = args.output / "workers" / f"w{index}"
            workspace.mkdir(parents=True, exist_ok=True)
            (workspace / "cfg").mkdir(exist_ok=True)
            shutil.copy2(args.output / "cfg/commando.cfg", workspace / "cfg/commando.cfg")
            shutil.copy2(HERE / "beam.lua", workspace / "beam.lua")
            workers.append(Worker(args.exe, args.rompath, workspace, shared=args.output))
        worker = workers[0]
        shutil.copy2(worker.output / "driver-schema.json", args.output / "driver-schema.json")
        executor = concurrent.futures.ThreadPoolExecutor(max_workers=args.workers)
        if not state["beam"]:
            o = worker.job("root", "origin", 0)
            shutil.copy2(
                args.output / "state/commando/origin.sta", args.output / "state/commando/root.sta"
            )
            if o["stage"] != 0 or o["player"] != 255:
                raise ValueError("Initial checkpoint must be live P1 gameplay in level 1")
            node = {"id": "root", "obs": o, "path": [], "elapsed": 0, "air_used": False}
            state["beam"] = [node]
            state["best"] = node
            save_partial(args.output, state)
        if state["best"]["obs"]["stage"] >= state["target_stage"]:
            verify(worker, args.output, state)
            state["status"] = "complete"
            save_partial(args.output, state)
            return 0
        while state["depth"] < args.max_depth:
            if state["pending"] is None:
                jobs = []
                for parent in state["beam"]:
                    for action in candidates(parent, state["stagnant"]):
                        jobs.append({"parent": parent, "action": action})
                state["pending"] = {"jobs": jobs, "cursor": 0, "nodes": []}
                save_partial(args.output, state)
            pending = state["pending"]
            while pending["cursor"] < len(pending["jobs"]):
                batch = []
                count = min(len(workers), len(pending["jobs"]) - pending["cursor"])
                for index in range(count):
                    planned = pending["jobs"][pending["cursor"] + index]
                    identifier = f'n{state["next_id"]:07d}'
                    state["next_id"] += 1
                    batch.append((identifier, planned))
                save_partial(args.output, state)
                futures = [
                    executor.submit(
                        workers[index].job, identifier, planned["parent"]["id"], **planned["action"]
                    )
                    for index, (identifier, planned) in enumerate(batch)
                ]
                observations = [future.result() for future in futures]
                for (identifier, planned), o in zip(batch, observations):
                    parent, action = planned["parent"], planned["action"]
                    state["jobs"] += 1
                    node = extend_node(parent, o, identifier)
                    with (args.output / "journal.jsonl").open("a", encoding="utf-8") as journal:
                        journal.write(
                            json.dumps({"depth": state["depth"], "node": node, "action": action})
                            + "\n"
                        )
                    if not o["dead"] and o["lives"] >= 1:
                        pending["nodes"].append(node)
                        if rank(node) > rank(state["best"]):
                            state["best"] = node
                        key = f'{o["stage"]}:{int(o["progress"]//128)}'
                        old = state["archive"].get(key)
                        if old is None or rank(node) > rank(old):
                            state["archive"][key] = node
                    pending["cursor"] += 1
                    save_partial(args.output, state)
                    if o["stage"] >= state["target_stage"] and node["air_used"] and not o["dead"]:
                        state["best"] = node
                        state["status"] = "verifying"
                        save_partial(args.output, state)
                        print(
                            f'TARGET STAGE {state["target_stage"]} REACHED after {node["elapsed"]} frames; verifying continuous replay.',
                            flush=True,
                        )
                        verify(worker, args.output, state)
                        state["status"] = "complete"
                        save_partial(args.output, state)
                        print(f'COMPLETE: {args.output / "winning-route.json"}', flush=True)
                        return 0
                    if state["jobs"] % 20 == 0:
                        print(
                            f'jobs={state["jobs"]} depth={state["depth"]} best_scroll={state["best"]["obs"]["progress"]:.1f}',
                            flush=True,
                        )
            old_progress = max(n["obs"]["progress"] for n in state["beam"])
            nodes = pending["nodes"]
            if not nodes:
                state["restarts"] += 1
                nodes = sorted(state["archive"].values(), key=rank, reverse=True)[
                    : max(args.width, 8)
                ]
                if not nodes:
                    raise RuntimeError("No living alternatives remain")
                state["stagnant"] += 4
            state["beam"] = select(nodes, args.width, explore=state["stagnant"] >= 6)
            progress = max(n["obs"]["progress"] for n in state["beam"])
            state["stagnant"] = state["stagnant"] + 1 if progress <= old_progress + 2 else 0
            state["depth"] += 1
            state["pending"] = None
            save_partial(args.output, state)
            o = state["best"]["obs"]
            print(
                f'depth={state["depth"]} jobs={state["jobs"]} progress={o["progress"]:.1f} '
                f'fort={o["fort"]} remaining={o["remaining"]} score={o["score"]} lives={o["lives"]}',
                flush=True,
            )
            # Keep frontier, best and coarse progress checkpoints; traces/journal
            # retain every tried input sequence even when a state is discarded.
            keep = (
                {"origin", state["best"]["id"]}
                | {n["id"] for n in state["beam"]}
                | {n["id"] for n in state["archive"].values()}
            )
            for path in (args.output / "state/commando").glob("n*.sta"):
                if path.stem not in keep:
                    path.unlink()
        state["status"] = "partial"
        save_partial(args.output, state)
        print(f'PARTIAL: resume from {args.output / "search-state.json"}', flush=True)
        return 3
    except (Exception, KeyboardInterrupt) as error:
        state["status"] = "interrupted" if isinstance(error, KeyboardInterrupt) else "error"
        state["error"] = str(error)
        if state.get("best"):
            save_partial(args.output, state)
        print(f'{state["status"]}: {error}', file=sys.stderr, flush=True)
        return 2
    finally:
        if executor:
            executor.shutdown(wait=True)
        for child in workers:
            child.close()


if __name__ == "__main__":
    raise SystemExit(main())

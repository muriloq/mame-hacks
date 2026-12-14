#!/usr/bin/env python3
# license:BSD-3-Clause
# copyright-holders:Murilo Queiroz
"""Record an existing winning route continuously, verifying every endpoint."""

import argparse
import json
import hashlib
import re
import subprocess
from pathlib import Path
import shutil
import mame_worker as runtime
from search_policy import extend_node


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--rompath", type=Path, required=True)
    parser.add_argument("--search", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument(
        "--ffmpeg", type=Path, help="Optional portable encoder for a verified MP4 export"
    )
    args = parser.parse_args()
    for key in ("exe", "rompath", "search", "output"):
        setattr(args, key, getattr(args, key).resolve())
    if args.ffmpeg:
        args.ffmpeg = args.ffmpeg.resolve()
    state = json.loads((args.search / "search-state.json").read_text())
    best = state["best"]
    if state["exe_sha256"] != runtime.digest(args.exe):
        parser.error("Executable differs from the searched build")
    if args.output.exists() and any(args.output.iterdir()):
        parser.error("Output must be new or empty")
    for folder in ("cfg", "state/commando", "nvram", "results", "inputs", "snap"):
        (args.output / folder).mkdir(parents=True, exist_ok=True)
    shutil.copy2(args.search / "cfg/commando.cfg", args.output / "cfg/commando.cfg")
    shutil.copy2(
        args.search / "state/commando/origin.sta", args.output / "state/commando/origin.sta"
    )
    shutil.copy2(Path(__file__).with_name("beam.lua"), args.output / "beam.lua")
    for segment in best["path"]:
        shutil.copy2(
            args.search / "inputs" / f"{segment}.tsv", args.output / "inputs" / f"{segment}.tsv"
        )
    worker = runtime.Worker(args.exe, args.rompath, args.output, record=True)
    report = {
        "verified": False,
        "source": str(args.search),
        "checks": [],
        "exe_sha256": state["exe_sha256"],
    }
    replay_node = {"path": [], "elapsed": 0, "air_used": False}
    try:
        for index, segment in enumerate(best["path"]):
            old = json.loads(
                runtime.read_bytes(args.search / "results" / f"{segment}.json").decode()
            )
            identifier = f"record-{index:05d}"
            observed = worker.job(
                identifier, "origin" if index == 0 else "=", old["frames"], aim="file:" + segment
            )
            replay_node = extend_node(replay_node, observed, identifier)
            report["objectives"] = replay_node["objectives"]
            schema = json.loads(runtime.read_bytes(args.output / "driver-schema.json").decode())
            matched = observed["digest"] == runtime.endpoint_digest(args.search, segment, schema)
            report["checks"].append(
                {"segment": segment, "matched": matched, "stage": observed["stage"]}
            )
            runtime.atomic_json(args.output / "recording.json", report)
            if not matched:
                raise RuntimeError(f"Recording diverged at segment {index}: {segment}")
            if index % 10 == 0:
                print(
                    f'Recorded {index+1}/{len(best["path"])} segments, stage counter {observed["stage"]}',
                    flush=True,
                )
        report.update(
            verified=True,
            frames=best["elapsed"],
            score=observed["score"],
            stage=observed["stage"],
            lives=observed["lives"],
        )
    finally:
        worker.close()
        runtime.atomic_json(args.output / "recording.json", report)
    movie = args.output / "run.avi"
    if not movie.is_file() or movie.stat().st_size < 1024:
        raise RuntimeError("MAME did not produce a movie")
    if args.ffmpeg:
        mp4 = args.output / "run.mp4"
        with (args.output / "encode.log").open("wb") as log:
            subprocess.run(
                [
                    str(args.ffmpeg),
                    "-hide_banner",
                    "-y",
                    "-i",
                    str(movie),
                    "-vf",
                    "scale=576:768:flags=neighbor,setsar=1",
                    "-c:v",
                    "libx264",
                    "-preset",
                    "fast",
                    "-crf",
                    "18",
                    "-pix_fmt",
                    "yuv420p",
                    "-c:a",
                    "aac",
                    "-b:a",
                    "192k",
                    "-movflags",
                    "+faststart",
                    str(mp4),
                ],
                stdout=log,
                stderr=subprocess.STDOUT,
                check=True,
            )
        with (args.output / "video-validation.log").open("wb") as log:
            subprocess.run(
                [
                    str(args.ffmpeg),
                    "-hide_banner",
                    "-i",
                    str(mp4),
                    "-af",
                    "volumedetect",
                    "-f",
                    "null",
                    "-",
                ],
                stdout=log,
                stderr=subprocess.STDOUT,
                check=True,
            )
        text = (args.output / "video-validation.log").read_text(errors="replace")
        frames = [int(n) for n in re.findall(r"frame=\s*(\d+)", text)]
        volumes = re.findall(r"max_volume:\s*([^ ]+) dB", text)
        if not frames or abs(frames[-1] - best["elapsed"]) > 2:
            raise RuntimeError("MP4 frame count does not match the verified route")
        if not volumes or volumes[-1] == "-inf":
            raise RuntimeError("Recorded audio is silent")
        sha = hashlib.sha256()
        with mp4.open("rb") as source:
            for block in iter(lambda: source.read(1024 * 1024), b""):
                sha.update(block)
        report["mp4"] = {
            "path": str(mp4),
            "sha256": sha.hexdigest(),
            "decoded_frames": frames[-1],
            "peak_audio_db": float(volumes[-1]),
            "bytes": mp4.stat().st_size,
        }
        runtime.atomic_json(args.output / "recording.json", report)
        movie = mp4
    print(f"RECORDED AND VERIFIED: {movie}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

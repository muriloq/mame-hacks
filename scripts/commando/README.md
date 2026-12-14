# Commando search and recording tools

Standalone Python + MAME tools for finding and recording a no-death Commando
(World) run with 16-way movement, 16-way twin-stick aiming, Air Support and More
Bullets. They run in an external terminal, without an agent, model API, emulator
rebuild or third-party Python packages. FFmpeg is optional for MP4 export.

- [Algorithm and implementation](ALGORITHM.md): branching, ranking, observations,
  checkpoint protocol, replay verification and known limits.
- [Determinism experiment](DETERMINISM.md): establish repeatability and create
  the initial checkpoint before searching.
- [Verified twelve-stage and earlier eight-stage results](RESULTS.md): measured result and published movie.
- [Collision audit](COLLISIONS.md): native hitboxes, truck/soldier contact tests
  and the distinction between no lost lives and no damage.

## Files and responsibilities

| File | Responsibility |
| --- | --- |
| `determinism.py`, `determinism.lua` | Replay identical inputs and compare full per-frame saved state. |
| `beam.py` | CLI, search frontier, parallel scheduling, recovery and continuous route verification. |
| `search_policy.py` | Pure candidate generation, ranking and spatial diversity. |
| `mame_worker.py` | Persistent MAME subprocesses, command files, atomic JSON and endpoint signatures. |
| `beam.lua` | Emulator observations, normal stick/button inputs, scheduled checkpoints and AVI recording. |
| `record.py` | Replay a saved route, verify its endpoints, record AVI and optionally export/validate MP4. |
| `../../regtests/commando/support-replay.py` | Explicit local regression comparing branched and continuous inputs across repeated support calls. |
| `../../regtests/commando/test_*.py` | File-format, input-validation, policy and resume regression tests. |

## Prerequisites and first checkpoint

Use Python 3.10 or newer and this repository's Commando build, with the World
ROM set in your ROM directory. Run native Windows Python for a Windows `.exe`;
for a native Linux build use `python3` and Linux paths. The combined
`mame-hacks.exe` also works in place of `commando.exe`, but every checkpoint and
resume must use the exact same executable bytes.

The examples assume the scripts are installed under `C:\mame-muriloq`. Copy the
whole `scripts/commando` directory when installing; the Python entry points need
their sibling modules and Lua scripts. Run from PowerShell:

```powershell
cd C:\mame-muriloq
& C:\msys64\ucrt64\bin\python.exe .\scripts\commando\determinism.py --exe .\commando.exe --rompath .\roms --output .\runs\commando-det-001
```

Or from MSYS2:

```bash
cd /c/mame-muriloq
/ucrt64/bin/python.exe scripts/commando/determinism.py --exe ./commando.exe --rompath ./roms --output ./runs/commando-det-001
```

Check `result.json` for `status: "pass"` before using its checkpoint. The
[experiment guide](DETERMINISM.md) explains coverage, custom inputs and failures.
Keep large traces, checkpoints and videos in a separate `runs` directory outside
the source checkout; no ROMs, binaries or movies are needed in Git.

## Resumable beam search for level 1

`beam.py` runs a persistent headless MAME worker and branches through normal
16-way twin-stick inputs. It uses scheduled file checkpoints; it never edits RAM,
adds protection or replenishes supplies. The policy favors collecting grenades,
killing green officers and using grenades against destructible buildings and
emplacements. It requests Air Support at fort encounters and when stock exceeds
16, provided support is inactive and stock is available. The level-1 goal is the actual `EDA9` stage
counter advancing from zero to one, not a scrolling threshold.

Start from a checkpoint produced by a passing determinism experiment:

```powershell
& C:\msys64\ucrt64\bin\python.exe .\scripts\commando\beam.py --exe .\commando.exe --rompath .\roms --checkpoint .\runs\commando-det-001\state\commando\origin.sta --output .\runs\commando-beam-level1 --width 6
```

The default depth limit is 10,000 expansions. Each expansion keeps several spatially
different living routes. The controller saves after every evaluated candidate,
not only when a level is completed. Interrupt with Ctrl+C, then resume with:

```powershell
& C:\msys64\ucrt64\bin\python.exe .\scripts\commando\beam.py --exe .\commando.exe --rompath .\roms --output .\runs\commando-beam-level1 --width 6 --resume
```

The executable must remain identical across resumes. For a bounded test, use
`--max-depth N`; this is an absolute depth limit, not an additional depth count.

Partial artifacts:

- `search-state.json`: resumable frontier, pending expansion, progress archive and job counter.
- `best-partial.json` and `best-partial.sta`: best route and its current checkpoint.
- `progress.json`: compact status suitable for polling from another terminal.
- `journal.jsonl`: append-only record of every evaluated candidate.
- `inputs/*.tsv`: exact per-frame stick/button values, including automatic aiming choices.
- `results/*`: candidate observations, endpoint work RAM and driver-state signatures.
- `driver-schema.json`: field sizes used to compare binary driver state independently of serialization order.
- `state/commando/*.sta`: retained frontier and coarse progress checkpoints.
- `snap/*.png`: candidate endpoint screenshots; `worker.log`: emulator diagnostics.

After finding a level transition, the runner replays the selected route from the
original checkpoint **without intermediate loads**, comparing every segment's
endpoint RAM and driver state. Save/pause barriers are retained to preserve the
input handoff timing, while emulation remains continuous. It updates `verification.json` during replay, then writes
`winning-route.json` and `winning-inputs.tsv` only after all checks pass. Pauses stop emulated time; the checkpoint worker does not simulate
gameplay while waiting for the controller.

## Continue through the first eight-stage cycle

Keep the completed level-1 experiment intact and seed a separate search:

```powershell
& C:\msys64\ucrt64\bin\python.exe .\scripts\commando\beam.py --exe .\commando.exe --rompath .\roms --seed-search .\runs\commando-beam-level1 --output .\runs\commando-beam-all-stages --target-stage 8 --workers 4 --width 6
```

The target is the raw stage counter reaching eight, just as the first repeated
area begins. Here a perfect run means **no deaths**; this is not a maximum-score
optimization. The verified level-1 inputs remain part of the full route, and the
new search uses the same original checkpoint. It does not splice independently
started games together.

`--workers` starts separate emulator processes, each with its own command files
and settings directory. They share uniquely named checkpoints and result files.
Resume with the same `--output`, `--resume --workers 4`; the saved target is retained.
Use one worker to reduce CPU usage. Every completed candidate is committed to the
resumable state, including results from concurrent batches.

To continue through twelve stages, use `--target-stage 12`. The counter keeps
increasing when areas repeat: eight completes the first unique cycle, and twelve
includes another four stages. Targets from 1 to 255 are accepted; stopping before
the byte counter wraps keeps completion unambiguous. A verified protocol-2
level-1 route can seed this longer search without splicing independently started
games together.

## Twelve-stage tactical run

With a fresh, verified protocol-2 level-1 search, use a separate output directory:

```powershell
& C:\msys64\ucrt64\bin\python.exe .\scripts\commando\beam.py --exe .\commando.exe --rompath .\roms --seed-search .\runs\commando-tactical-handoff --output .\runs\commando-tactical-12 --target-stage 12 --workers 8 --width 6
```

Replace `commando-tactical-handoff` with your verified level-1 directory. For an
interrupted run, use the same output with `--resume --workers 8 --width 6` instead
of `--seed-search`. The saved target remains twelve. The [measured result](RESULTS.md)
includes objective totals, replay checks, video and artifact hashes.

## Record a route

The recorder starts after loading the original gameplay checkpoint, records the
continuous route with sound, and compares every segment with its search result.
There are no intermediate state loads during the recording.

```powershell
& C:\msys64\ucrt64\bin\python.exe .\scripts\commando\record.py --exe .\commando.exe --rompath .\roms --search .\runs\commando-beam-level1 --output .\runs\commando-level1-video
```

It creates `run.avi` and `recording.json`. The source AVI uses the native game
resolution and includes uncompressed audio; it can be large. If FFmpeg is available,
add `--ffmpeg path\to\ffmpeg.exe` to export `run.mp4`. The export uses a 576×768
portrait image at the arcade display aspect ratio, H.264 video and AAC audio. It
is decoded again to verify its frame count and non-silent audio. Encoding and
validation logs are retained beside the video. Use a fresh output directory for
each recording; the source search artifacts remain unchanged.

For the full eight-stage route and MP4 export:

```powershell
& C:\msys64\ucrt64\bin\python.exe .\scripts\commando\record.py --exe .\commando.exe --rompath .\roms --search .\runs\commando-beam-all-stages --output .\runs\commando-all-stages-video --ffmpeg .\build-windows\video-tools\ffmpeg.exe
```

For the twelve-stage run, omitting boot and including audio:

```powershell
& C:\msys64\ucrt64\bin\python.exe .\scripts\commando\record.py --exe .\commando.exe --rompath .\roms --search .\runs\commando-tactical-12 --output .\runs\commando-tactical-12-video --ffmpeg .\build-windows\video-tools\ffmpeg.exe
```

The recorder uses the saved best route, so it can also record partial searches.
Confirm `search-state.json` has `status: "complete"` and `verification.json` has
`complete: true` when you want the completed target rather than a partial run.
`recording.json` must have `verified: true`; if MP4 export was requested it also
contains the decoded frame count, audio peak, byte size and SHA-256 hash.

## Monitor and resume

Both search and recording print progress to stdout with flushing enabled. Search
errors go to stderr. In another PowerShell terminal:

```powershell
Get-Content .\runs\commando-beam-all-stages\progress.json
Get-Content .\runs\commando-beam-all-stages\workers\w0\worker.log -Tail 20
```

`stage` is a **zero-based completed-stage counter**: `0` means playing stage 1,
`7` means playing stage 8, and `8` is the stop condition. `depth` counts beam
expansions, `jobs` counts evaluated candidates and `elapsed_frames` is the best
route's emulated length. Seeded searches inherit their prefix's depth/job counts.
`progress.json` reports the highest-ranked route ever found; a transition bonus
can keep it on a stage-entry checkpoint while the current frontier advances.
Inspect `search-state.json`'s `beam` to see those current alternatives.
The `objectives` object reports confirmed grenade units/pickups, officers killed,
structure hits/destruction, support calls and `air_end_stages` (zero-based).
The same counters are reconstructed in replay and recording reports.

The multi-call policy uses worker protocol 2 to synchronize the first digital
input after loading or continuing a checkpoint. It runs on the existing game
executable. Old worker-protocol searches cannot be resumed or seeded silently;
keep their original tools and executable, and start a fresh search for the new
priorities. Objective counters are absent from old saved routes.

Only one controller may write a given output directory. Worker count can change
on resume; executable bytes must match. Preserve the whole search directory,
not just `best-partial.sta`, to retain inputs, signatures and pending work.

| Tool | Exit codes |
| --- | --- |
| `determinism.py` | `0` pass; `1` divergence; `2` error; `3` insufficient coverage. |
| `beam.py` | `0` target verified; `2` error/interruption (CLI argument errors also use `2`); `3` depth limit reached with partial state. |
| `record.py` | `0` route/movie verified; nonzero on failure. Read the exception and retained report/logs. |

Ctrl+C retains completed search artifacts. After a worker error, inspect
`workers/wN/worker-error.txt` and `worker.log`, correct the cause, then use
`--resume`. Never delete or reuse candidate IDs to repair a search. Windows
sharing violations are retried briefly; a persistent permission error remains a
failure. If MP4 encoding fails after replay, the verified AVI and encoding log
remain available; recording into a nonempty directory is rejected.

## Development checks

```bash
python3 -m unittest discover -s regtests/commando -p 'test_*.py' -v
python3 scripts/commando/beam.py --help
python3 scripts/commando/record.py --help
luac -p scripts/commando/beam.lua
luac -p scripts/commando/determinism.lua
```

The unit tests do not launch MAME. End-to-end validation requires a compatible
local executable and ROMs: resume a copy of a completed search to verify its
entire route, then record to a new directory. This also exercises worker startup,
checkpoint barriers, binary endpoint comparison and audio/video export.

The repeated-support regression requires a compatible local executable, ROMs and
a saved route that calls support at least twice:

```powershell
& C:\msys64\ucrt64\bin\python.exe .\regtests\commando\support-replay.py --exe .\commando.exe --rompath .\roms --search .\runs\commando-tactical-handoff --output .\runs\commando-support-replay
```

It reloads each parent checkpoint while branching, then replays the same inputs
continuously from origin and compares endpoints. It never changes the source
search. `--max-segments 40` selects a short prefix; it must still include at least
two support calls unless `--min-support-calls` is explicitly changed. This is an
explicit compatibility experiment, not permission to resume an old search with
changed executable bytes or a different input-handoff protocol.

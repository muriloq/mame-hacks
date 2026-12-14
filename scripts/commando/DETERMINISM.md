# Commando determinism experiment

This is a standalone Python runner for the current **Commando (World)** build.
It needs no agent, model API, Python packages or emulator rebuild. Run it from
your own terminal. It does not implement beam search or reinforcement learning;
it verifies the repeatability needed before searching for a movie input sequence.

## Run on Windows

From the installed package directory in PowerShell:

```powershell
cd C:\mame-muriloq
& C:\msys64\ucrt64\bin\python.exe .\scripts\commando\determinism.py --exe .\commando.exe --rompath .\roms --output .\runs\commando-det-001
```

Or from MSYS2:

```bash
cd /c/mame-muriloq
/ucrt64/bin/python.exe scripts/commando/determinism.py --exe ./commando.exe --rompath ./roms --output ./runs/commando-det-001
```

The combined executable works too: replace `commando.exe` with `mame-hacks.exe`.
Use native Windows Python for Windows executables. For a native Linux MAME build,
use `python3` and Linux paths. Every output directory must be new or empty.

By default, the runner:

1. Creates isolated configuration, state and output directories. Your normal
   machine settings, control bindings and audio routing stay untouched.
2. Enables 16-way movement, 16-way aiming, Dual Stick, Air Support and More Bullets.
3. Boots, inserts a coin, starts P1 and saves a normal gameplay checkpoint after
   the opening helicopter has been captured. It does not grant protection,
   replenish stock, edit RAM or change collision/damage rules.
4. Reloads that **same checkpoint before every trial**, including the reference.
   It applies the same 600-frame input sequence three times, using both sticks
   and an Air Support button pulse. Each sequence lasts roughly ten emulated seconds.
5. Compares the checkpoint observation and every subsequent frame byte for byte.
   Reads come directly from registered save buffers, bypassing memory read taps.

The default sequence is a coverage probe, not a successful gameplay strategy.
The player may die; the coverage reports include the number of alive samples.

## Results

The script prints progress independently and writes `result.json`:

| Status / exit code | Meaning |
| --- | --- |
| `pass` / `0` | All observed state matched; Air Support activated, dropped grenades and vertical scrolling occurred in every trial. |
| `divergent` / `1` | A replay differed. The report identifies the earliest frame, save item, byte offset and mapped RAM address when available. |
| `error` / `2` | Configuration, emulator, script, timeout or trace-file failure. This is not evidence of determinism. |
| `insufficient_coverage` / `3` | State matched, but the route did not exercise Air Support activation/drop and vertical scrolling. Try a better/longer sequence or another checkpoint. |

The trace contains **every allocated MAME save item**, including the global RNG,
CPU/device state, all work/video RAM, player and enemy records, original and extra
projectiles, score/inventory memory and custom helicopter/grenade/animation state.
Score digits are covered by RAM comparison, not separately decoded into a number.

`gameplay_match` covers mapped main-CPU RAM and selected custom driver state;
`strict_match` covers the entire trace. A strict-only difference is reported
separately from a gameplay-memory difference and does not produce a pass.

Artifacts are retained for diagnosis and future search work:

- `state/commando/origin.sta`: the common checkpoint.
- `actions.json`: source action plan; `actions.tsv`: exact expanded analog/button inputs.
- `sections.tsv`: names, sizes and RAM addresses for the recorded save buffers.
- `trial-001.bin`, etc.: checkpoint plus per-frame state records. Full traces can be large.
- `coverage-001.tsv`, etc.: Air Support, scrolling and survival observations.
- `events.tsv`, `mame.log`, `failed.txt` on error: runtime diagnostics.
- `result.json`: executable/input/checkpoint hashes, comparisons and experiment settings.

A pass establishes repeatability **for this executable, checkpoint and input
sequence**. It does not establish determinism for every stage, cold boot or
possible action sequence. Re-run on additional checkpoints and routes before
relying on it for a long search.

## Longer or custom routes

For five trials of 3,600 input frames each:

```powershell
& C:\msys64\ucrt64\bin\python.exe .\scripts\commando\determinism.py --exe .\commando.exe --rompath .\roms --output .\runs\commando-det-002 --frames 3600 --trials 5 --timeout 1800
```

`--frames` repeats/truncates the action plan. For a custom plan, save JSON such as:

```json
{
  "version": 1,
  "segments": [
    { "frames": 3, "move": 0, "aim": 2, "air_support": true },
    { "frames": 117, "move": 0, "aim": 2 },
    { "frames": 120, "move": 1, "aim": 4 },
    { "frames": 120, "move": null, "aim": 0 }
  ]
}
```

Pass `--actions route.json` to use it. Without `--frames`, the complete custom
plan runs once per trial. Directions are `0` through `15`, clockwise from up:
`0` up, `4` right, `8` down, `12` left; each step is 22.5 degrees. `null` centers
a stick. Optional `fire`, `grenade` and `air_support` fields are booleans; aiming
already fires automatically. A segment holds its inputs for its `frames` count.

`--checkpoint path/to/file.sta` copies an existing compatible checkpoint into the
isolated experiment instead of booting a new game. Use the same executable and
16-way configuration, with Air Support enabled and the opening captured. Normal
MAME save compatibility checks still apply. Use `--original-bullets` to test six
bullet slots instead of ten; the checkpoint's settings must agree.

Stop with Ctrl+C; the child emulator is terminated and completed artifacts remain.
The default whole-process timeout is 600 wall-clock seconds; increase `--timeout`
for longer experiments or slower machines.

## Development checks without running the experiment

```bash
python3 -m unittest discover -s regtests/commando -p test_determinism.py -v
```

These tests check input validation, frame alignment, truncation detection and
first-divergence reporting with synthetic files. They never launch MAME.

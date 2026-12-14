# Commando beam-search algorithm

The search builds a no-death input sequence for the modified **Commando (World)**
machine. Python chooses short input macros; a persistent MAME process executes
each candidate from a saved checkpoint. Lua observes game state and supplies
normal analog/button inputs. All simulation runs in these external processes;
there is no model call, training service or reinforcement-learning component.

The objective is to clear a requested number of stages while using Air Support.
`--target-stage 1` clears the first stage; `--target-stage 8` clears all eight
unique stages and stops when the first repeated area begins. Here “perfect” means
**no deaths**, not maximum score or minimum completion time. Neither optimality
nor eventual completion is guaranteed.

## Architecture

```mermaid
flowchart LR
    CLI[beam.py: frontier and scheduler] --> Policy[search_policy.py: candidate macros]
    Policy --> Jobs[mame_worker.py: isolated worker commands]
    Jobs --> MAME[Persistent MAME + beam.lua]
    MAME --> Artifacts[Checkpoints, observations, exact inputs]
    Artifacts --> CLI
    CLI --> Verify[Continuous input replay and endpoint checks]
    Verify --> Movie[record.py: AVI and optional MP4]
```

The policy is pure Python and can be tested without MAME. The transport module
owns subprocess startup, command-file exchange, Windows file-lock retries and
endpoint hashing. The controller owns the beam, archive, pending expansion and
verification. `record.py` shares the transport, not the search controller.

## Search state and expansion

Each node contains:

| Field | Meaning |
| --- | --- |
| `id` | Unique candidate/checkpoint basename. |
| `obs` | Endpoint observation, survival flags and RAM/driver digest. |
| `path` | Ordered candidate IDs from the original checkpoint to this node. |
| `elapsed` | Total input frames along that path. |
| `air_used` | Whether Air Support actually started anywhere on the path. |

The resumable state stores a beam of retained alternatives, the highest-ranked
node ever seen, a coarse progress archive, the current expansion's planned jobs,
its committed cursor/results and the next unused ID.

```text
load origin, resume state, or copy a saved prefix into a new search directory
while depth < absolute depth limit:
    if no expansion is pending:
        plan all candidate macros for every retained node; save the plan
    evaluate the next batch in separate persistent MAME workers
    for each result in planned order:
        append its exact inputs, observation and journal entry
        reject death, life loss or departure from gameplay mode
        retain living candidates; update best and coarse archive
        save pending cursor, frontier, best and next ID
        if target stage reached and Air Support was used:
            replay the full route from origin; finish only if all checks match
    select up to beam width candidates, preferring distinct cells
    if no candidates survived, retry retained archive nodes
    update stagnation, advance depth and prune disposable checkpoints
```

The default width is six; the default worker count is one. A worker evaluates
only one candidate at a time. Parallel batches are **committed in planned order**,
so completion speed does not decide the next beam. IDs are reserved and persisted
before dispatch. On interruption, uncommitted candidates can be tried again with
new IDs; completed files are never overwritten. A process crash can leave orphan
files or a journal entry ahead of the saved cursor; the saved JSON state is the
resume authority. Resuming changes neither the original checkpoint nor old inputs.

## Candidate macros

Movement uses 16 clockwise sectors, `0` up, `4` right, `8` down, `12` left, with
`-1` neutral. The normal branch menu is biased toward forward progress:

| Condition | Movement/aim choices |
| --- | --- |
| Normal | Moves `0, 1, 15, 2, 14, 4, 12, 8, -1`, each with per-frame nearest-target aim. |
| Always | Move up or remain neutral while aiming straight up. |
| Fort or stagnation | Move right, left or neutral with a five-sector aim sweep around north. |
| Stagnant for at least three expansions | Add moves `3, 13, 5, 11, 6, 10` with nearest-target aim. |
| Cutscene or exit sequence | One neutral-movement, auto-aim wait, up to 240 frames. |

Ordinary macros last 60 frames, shortened to 24 when the closest observed enemy
bullet is less than 48 game-coordinate units away. The Lua worker stops early
on death, a stage increment, or a cutscene-to-gameplay handoff. That last barrier
prevents a long wait from leaving the newly controllable player stationary.
Exact file replays keep their recorded segment lengths.

Auto aim recomputes the nearest eligible enemy every frame and quantizes the
angle to 16 sectors. The sweep changes sector every 12 frames. Analog coordinates
are centered at 32768 with radius 24000. Tilting aim triggers the driver's normal
burst fire; the generated manual-fire column stays zero. Air Support is pulsed
for the first three macro frames until the route has used it successfully, when
stock is available and support is inactive. The current policy does not request
manual grenades or deliberately schedule further support passes after the first.

## Ranking and diversity

Higher rank is better. `search_policy.rank` uses these exact contributions:

| Term | Contribution |
| --- | --- |
| Raw completed-stage counter | `stage * 1_000_000_000` |
| World scrolling coordinate | `progress * 10` |
| Game score | `score * 0.002` |
| Active fort encounter | `2000 + max(0, 16 - remaining) * 300` |
| Phase above 4 or nonzero exit flag | `100_000` |
| Player vertical position | `y * 0.3` |
| Route length | `-elapsed * 0.004` |
| Nearby enemy bullet | `-max(0, 32 - threat) * 0.5` |
| Air Support used on the route | `20` |

Stages dominate the secondary terms. Scrolling is a world-map coordinate and
can jump at transitions; it is not a percentage or a reliable completion flag.
`remaining` counts fort waves still to spawn, so zero can leave defenders alive.
The stage counter, rather than these proxies, decides success.

Selection first keeps the highest-ranked node in each cell:

```text
(stage, floor(progress / 24), floor(x / 20), floor(y / 12), remaining, phase)
```

If fewer distinct cells exist than beam slots, other ranked candidates fill the
remaining slots. This is spatial diversity, not full-state deduplication.

The archive keeps the highest-ranked living node per `(stage, floor(progress /
128))` bucket. If an expansion has no survivors, the controller retries up to
`max(width, 8)` ranked archive candidates, then applies ordinary beam selection.
Stagnation grows when the new frontier's maximum scrolling coordinate advances
by at most two units; an archive restart adds four before that update.

The transition bonus can preserve a stage-entry checkpoint as the all-time best
while the live frontier advances. Consequently stdout and `progress.json`, which
report that best node, may appear stationary. Current alternatives are in the
saved state's `beam` field. Changing this heuristic can change a newly searched
route; it cannot change the already recorded raw input sequence.

## Observations and survival

Lua reads the main CPU's registered `0/e000-fdff` save buffer directly, bypassing
memory read taps. Important fields for this ROM/build are:

| Address | Observation |
| --- | --- |
| `E000`, `E001` | Game mode and scene phase. |
| `E05B..E05D` | World progress: high byte, low byte and fractional byte. |
| `E09F`, `E0A0` | Fort active and remaining wave counter. |
| `E100`, `E103..E106`, `E11A` | Player state, fractional position and exit flag. |
| `E2C0..E3A0`, stride 32 | Enemy-projectile slots for nearest-bullet distance. |
| `E600..E6E0`, stride 32 | Soldier slots for auto aim. |
| `E800..E850`, stride 16 | Eligible object/enemy slots for auto aim. |
| `EDA0`, `EDA8`, `EDA9` | Lives, BCD grenade stock and completed-stage counter. |
| `EE91..EE93` | Packed BCD score, multiplied by ten. |

During each candidate, the worker records minimum lives and rejects a life
decrease, departure from game mode 3, or a non-live player during phase 4 with no
exit active. Extra lives are allowed. Air Support activation is observed through
the driver's pass-start field, rather than inferred from a requested button.

These addresses, slot layouts and predicates are game-specific. Generalizing to
another ROM needs new observations, controls, survival rules and target detection.
The scripts never alter health, collision, enemy state or inventory. Ordinary
game actions, including grenade consumption, still follow the modified driver.

## Worker protocol and checkpoints

Each worker has private configuration, logs, `command.tsv`, readiness/error
markers and schema. Unique candidate inputs/results/checkpoints share one root.
Python atomically renames a command file containing eight tab-separated fields:

```text
id  parent  child  frames  move  aim  air  grenade
```

`parent` is a checkpoint ID, or `=` to continue the current emulated state without
loading. `aim` is a numeric sector, `auto`, `sweep`, or `file:<input-id>`. The Lua
worker neutralizes host inputs, applies the next frame's input and executes a
frame. It pauses at the endpoint and schedules a checkpoint. A pre-save callback
pauses again, and only a later periodic callback publishes results after the save
has completed. A zero-frame root observation avoids a nested scheduled save in
the post-load callback. Python does not treat a partially written result as ready.

Each input file has seven integer columns per frame:

```text
MOVE_X  MOVE_Y  AIM_X  AIM_Y  FIRE  GRENADE  AIR_SUPPORT
```

Binary endpoint files contain the full work-RAM buffer and selected custom driver
save fields: aiming, movement, player animation, shots, pending commands, Air
Support/helicopter state, extra projectiles and scrolling. `driver-schema.json`
records each field's byte length. Python hashes RAM plus fields ordered by ASCII
name; binary payload bytes are never used as sort keys. This also reads older
captures whose fields were serialized in a different order.

## Verification and recording

A target candidate is provisional until it replays from the original checkpoint.
For the first segment, the worker loads `origin`; every subsequent segment uses
`parent = '='`. It reads the exact saved seven-column inputs, rather than
re-running auto aim, and compares RAM/driver signatures at every segment boundary.
Save/pause barriers remain, but no intermediate checkpoint is loaded and no
emulated time advances while Python is preparing another command.

`verification.json` is updated as checks complete. Any mismatch fails the run.
Only full success exports concatenated `winning-inputs.tsv` and its run-length
encoded counterpart `winning-route.json`. Executable SHA-256 must match on resume,
seed and recording; the original checkpoint hash and Lua revisions are retained.

`record.py` independently replays the saved best route using the same boundaries
and comparisons, starts AVI recording after the original gameplay checkpoint
loads, and enables sound. Optional FFmpeg export produces square-pixel 576×768
H.264/AAC MP4 at the arcade's 3:4 display aspect ratio. A full decode checks the
frame count (within two frames of the input length, allowing the initial movie
frame) and a non-silent audio peak. Logs and a hash of the final MP4 are retained.

The initial determinism experiment is stronger in a different dimension: it
compares every allocated save field on every frame for a repeated probe. Search
and movie verification compare work RAM plus selected gameplay-driver state at
segment endpoints. Neither establishes universal determinism across all devices,
builds, inputs or checkpoints. See [the experiment guide](DETERMINISM.md).

## Limits and extension points

- The beam discards alternatives and can stall or repeatedly revisit the archive.
  Increase width or change the policy in a separate search if needed.
- Branching uses a forward-biased subset of 16-way movement, not every possible
  stick/button combination or every macro duration.
- Nearest-target aim ignores occlusion, projectile travel time and tactical value;
  nearest-bullet distance is not a collision prediction.
- Reaching the depth limit returns a resumable partial result, not a winning run.
- Complete trace files, screenshots and uncompressed AVI consume substantial disk
  space. Discarded checkpoint files are pruned, but inputs/results remain.
- Keep old result directories and the matching executable. Policy or Lua changes
  can alter future search decisions; exact-input replay is the compatibility test.

To change tactics, start with `search_policy.py`. Change `beam.lua` for new
observations or per-frame controls, `mame_worker.py` for transport/signature
handling, and `beam.py` for scheduling or recovery. Keep changes independently
testable, then replay a known complete route before trusting new recordings.

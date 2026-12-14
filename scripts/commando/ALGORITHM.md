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
| `objectives` | Cumulative confirmed pickups, grenade units, officer kills, structure hits/destruction, support calls and stages supported at the fort. |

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
| Stagnant for at least six expansions | Add 120-frame left/right escape macros and reserve frontier slots for alternate lateral lanes. |
| Cutscene or exit sequence | One neutral-movement, auto-aim wait, up to 240 frames. |
| Visible grenade pickup | Three short approaches toward the pickup and its neighboring sectors. |
| Visible green officer | Up/neutral movement with officer-priority aim. |
| Visible destructible emplacement/building | A short steering approach and, at distances 28–112 with stock available, normal manual-grenade throws. |

Ordinary macros last 60 frames, shortened to 24 when the closest observed enemy
bullet is less than 48 game-coordinate units away. The Lua worker stops early
on death, a stage increment, or a cutscene-to-gameplay handoff. That last barrier
prevents a long wait from leaving the newly controllable player stationary.
Exact file replays keep their recorded segment lengths.

Auto aim recomputes the nearest eligible enemy every frame and quantizes the
angle to 16 sectors. The sweep changes sector every 12 frames. Analog coordinates
are centered at 32768 with radius 24000. Tilting aim triggers the driver's normal
burst fire; the generated manual-fire column stays zero. Air Support is pulsed
for three frames when stock exceeds **16**, or at a fort that has not received a
support call during this route. Stock and an inactive helicopter are required.
A previous call in another stage does not suppress the next stage's call. A
manual-grenade branch can defer support to try destroying a nearby structure.
These are search preferences, not a guarantee of a call when no stock remains.

The helicopter is active for 202 frames. The observation checks its elapsed time;
a historical nonzero start timestamp must not suppress later calls. The original
worker resumed immediately from either a post-load or periodic callback, causing
the first digital button to be sampled on different frames. Worker protocol 2
arms the first inputs while paused, then unpauses from the next frame-done callback
before input polling. Repeated calls then match between branching and continuous
replay. This is a worker correction; the game executable and Air Support mechanics
are unchanged.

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
| Grenade units collected | `900` each |
| Grenade pickups collected | `1000` each |
| Green officers killed | `2500` each |
| Structures destroyed | `5000` each |
| Confirmed structure hits | `400` each |
| Distinct stages supported at a fort | `2500` each |
| Support calls started with stock above 16 | `500` each |
| Current stock reserve | `min(grenades, 16) * 20` |
| Approach nearest pickup | `max(0, 160 - distance) * 12` |
| Approach nearest officer | `max(0, 160 - distance) * 3` |
| Approach nearest structure, with grenades available | `max(0, 144 - distance) * 4` |

These rewards intentionally justify short detours and expenditure of grenades.
They count events along a path, so a later stock decrease from a throw or support
pass does not erase the collection reward. Sibling candidates inherit independent
totals. The global one-time `air_used` flag remains only for goal compatibility.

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
When scrolling stalls for six expansions, selection also preserves the leftmost
and rightmost living candidates within 96 progress units of the leading stage.
This lets the route cross a trench or detour around a building even when its
intermediate proximity reward is worse than staying near the target.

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
| `E500..E5E0`, stride 32 | General entities: type byte `+13` hex identifies pickups `23`, armed buildings `05`, and emplacements `0E`/`2E`. |
| `E800..E850`, stride 16 | Eligible object/enemy slots for auto aim. |
| `EDA0`, `EDA8`, `EDA9` | Lives, BCD grenade stock and completed-stage counter. |
| `EE91..EE93` | Packed BCD score, multiplied by ten. |

During each candidate, the worker records minimum lives and rejects a life
decrease, departure from game mode 3, or a non-live player during phase 4 with no
exit active. Extra lives are allowed. Air Support activation is observed through
the driver's pass-start field, rather than inferred from a requested button.

Green officers use soldier type `0A`. Read-only memory-write taps count confirmed
native pickup awards at `EDA8` (routine `3110`) and live-to-hit transitions in
enemy records. Two-hit type-5 buildings earn a hit reward on the first hit and
destruction only once their damage byte `+18` is already nonzero. Scrolling an
entity off screen, despawning it or merely aiming at it earns no kill reward.
The taps never return replacement data. Metrics live in Python nodes, not game
RAM, and reset to zero for each candidate before being accumulated into its path.

“No deaths” means no lost lives under the survival predicate above. It does not
mean no hit-state writes during a stage exit; see the [collision audit](COLLISIONS.md).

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
loading. `aim` is a numeric sector, `auto`, `sweep`, `officer`, `structure`, or `file:<input-id>`. The Lua
worker neutralizes host inputs, arms the first input while paused, and resumes
from frame-done before the input-port poll. Each later frame applies its next
input at the same boundary. It pauses at the endpoint and schedules a checkpoint. A pre-save callback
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
Verification and recording also report objective totals reconstructed from the
actual replay. Pre-priority searches have no stored historical objective totals;
start a fresh search to optimize the entire route with the new priorities.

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

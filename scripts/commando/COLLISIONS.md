# Collision audit and tactical priorities

The published eight-stage run was audited on 2026-12-14 using its original
executable (`2c6103b5a6868bc2aa4bb30cae9f5f53341fb20c2f621436b67a459171859705`).
The audit replayed the exact recorded inputs with read-only memory probes. All
**424 endpoint signatures matched** the original search. The probes returned no
replacement memory values and applied no health, position or inventory edits.

## Findings

No collision bypass was found in the recorded run or focused contact cases.
The normal analog-aim regression harness has a stationary-player protection tap;
the beam-search worker does not load that harness. It runs with plugins disabled
and its own isolated configuration.

Visible sprite overlap is not equivalent to a native collision. In particular,
the ordinary soldier body test at World ROM `AEE5..AF22` uses the following
unsigned-byte tests while both player and soldier are live:

```text
((soldier_x - player_x + 6) & 255) < 13
((player_y - soldier_y) & 255) < 13
```

The vertical test is asymmetric, and the hitbox is smaller than the visible body.
Fifteen close soldier-overlap samples were captured in the actual native test;
none satisfied both lethal tests. For example, at emulated frame 26417, player
position `(118,156)` and soldier position `(120,159)` overlap visually, but the
vertical difference is `-3`, which becomes 253 in the unsigned comparison.

Focused normal-input tests loaded retained checkpoints, centered aiming and drove
in cardinal directions. Both original 8-way digital movement and 16-way analog
movement reproduced truck-contact deaths through native code `18C7` (observed PC
after the write: `18CA`). A 16-way soldier-contact case also triggered the ordinary
body-collision write at `AF18` (observed PC `AF1B`). Projectile and grenade damage
also triggered normally. Analog headings can follow slightly different paths
while turning, so exact death frames need not match between movement modes.

These are checks of this build and the sampled contacts, not proof about every
pixel or possible terrain arrangement. Collision and damage routines were not
changed as part of the tactical-policy update.

## No lost lives is different from no damage

The audit found two live-to-hit writes in the published run during stage exits:

| Emulated frame | Stage | Native source | Result |
| --- | --- | --- | --- |
| 10244 | 3 | Grenade blast, write at `925B`. | Exit already active; no life lost. |
| 26573 | 8 | Enemy projectile, write at `AED6`. | Exit already active; no life lost. |

The worker's survival predicate exempts a non-live player while the native exit
flag is active. Thus the movie meets the stated **no lives lost** objective; it
is not a verified no-damage movie. These writes were accepted by the ordinary
game and were not suppressed by the search.

## New search preferences

Policy version 2 rewards confirmed grenade pickup awards, green-officer kills,
structure hits and destruction. Pickup steering and officer-priority aiming are
explicit candidate branches. Normal manual-grenade branches target armed
buildings and entrenched emplacements, including stage-2/6 objects. Type-5
buildings require two grenade hits; their first damage state earns a hit reward,
not a destruction reward. A stage-2 focused probe destroyed an emplacement using
a normal grenade and reported one hit and one destruction without player death.

Air Support is requested at a stage's fort encounter if that stage has not yet
received support, and whenever stock exceeds 16. Calls require stock and an
inactive pass; availability and survival remain game rules. A previous-stage call
does not prevent another call. A confirmed call made above 16 earns a separate
reward. Manual-grenade alternatives may defer a call to attack a nearby structure.

The first tactical stage-1 route collected five pickups worth 15 grenades, killed
one green officer, and called support twice: once above 16 and once at the fort.
Its initial continuous replay correctly failed on a one-frame helicopter start
timestamp difference, despite matching game RAM. It was not accepted as a
verified run. Driver-clock experiments did not fix the discrepancy and were
reverted. Worker protocol 2 now synchronizes the first digital input at the input
poll boundary. All 40 checkpoints of a two-call regression prefix then matched
on the original executable, with four pickups worth 14 grenades, one officer kill,
one overstock call and one fort call. No driver change is required.

A fresh protocol-2 level-1 search then cleared the stage and passed continuous
verification with 27,200 points, four lives and no lost lives. Its selected route
collected five pickups worth 15 grenades, killed one green officer and called
support twice (one overstock call and one fort call). A separate 40-segment
recording passed endpoint, MP4 frame-count and non-silent-audio checks. This
validated the new policy and handoff before the longer search.

The subsequent [twelve-stage run](RESULTS.md) cleared all twelve stages without
losing a life and passed 729 endpoint checks in both continuous verification and
recording. Its objective totals and final video are documented separately; the
collision rules and original executable remain unchanged.

## Retained evidence

The original run, original executable and movie remain separate from the new
policy's experiments. Local artifacts are under `C:\mame-muriloq`:

| Directory | Evidence |
| --- | --- |
| `runs/commando-collision-audit-02` | 424 matched checks, native event log and per-frame raw RAM trace. |
| `runs/commando-contact-8`, `runs/commando-contact-16` | Truck/obstacle checkpoint contact cases and native hit logs. |
| `runs/commando-contact-soldier-8`, `runs/commando-contact-soldier-16` | Close-soldier contact cases and native hit logs. |
| `runs/commando-objective-probes` | Normal grenade/fort-call probes and objective observations. |
| `runs/commando-tactical-level1` | First tactical search, including the deliberately retained failed verification. |
| `build-windows/commando-collision-audit` | External read-only replay and contact probe scripts. |
| `runs/commando-support-input-prefix` | 40 matched protocol-2 branch/continuous checks across two support calls. |
| `runs/commando-tactical-handoff` | Fresh tactical search using the corrected handoff. |
| `runs/commando-tactical-12`, `runs/commando-tactical-12-video` | Verified twelve-stage route, objective totals and full movie. |
| `build-windows/commando-objectives` | External tactical revalidation scripts and retained failed timing experiments. |

These generated artifacts are local and are not included in Git. See the
[algorithm reference](ALGORITHM.md) for exact reward weights and event addresses,
and [the workflow guide](README.md) for starting a fresh search with the updated
worker. Old searches require their original tools and executable bytes.
The installed pre-priority tools are retained at
`build-windows/commando-before-objective-policy` for that purpose.

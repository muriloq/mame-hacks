# Verified Commando runs

## Twelve-stage tactical run

On 2026-12-14 the updated external beam search completed twelve stages with
16-way movement/aiming, Air Support and More Bullets. The first eight stages
are unique; the following four repeat earlier areas.

[Watch the twelve-stage run on YouTube](https://youtu.be/cwlbgrwp1s0) (unlisted).
The movie starts in gameplay, omits the boot sequence and includes game audio.

| Measurement | Result |
| --- | --- |
| Completed stages | 12 |
| Lives lost | 0 |
| Final score / lives remaining | 383,900 / 11 |
| Grenade pickups / grenade units collected | 59 / 167 |
| Green officers killed | 18 |
| Emplacements destroyed / structure hits | 7 / 7 |
| Air Support calls | 16: one at each stage fort, plus four above 16 grenades |
| Input frames / emulated duration | 43,928 / 736.585 seconds (12:17 rounded) |
| Evaluated candidates, including the level-1 prefix | 57,813 |
| Continuous replay checks | 729 / 729 matched |
| Recording checks | 729 / 729 matched |
| MP4 decoded frames | 43,929, including the initial movie frame |
| MP4 resolution / audio peak | 576 × 768 / -3.6 dB |
| MP4 size | 206,596,226 bytes |

Width six and eight emulator workers continued a verified protocol-2 level-1
prefix. When the frontier stalled in stage 2, the search resumed from retained
checkpoints with longer sideways escape candidates and extreme-lane exploration.
This was not an uninterrupted search under one policy revision. The full chosen
route subsequently passed continuous verification and a separate recording replay
from the original checkpoint, without intermediate state loads.

Objective totals matched in the selected route, verification and recording.
They describe this route, not a guarantee of collecting every pickup or destroying
every target. No lives lost does not establish zero damage during stage exits;
see the [collision audit](COLLISIONS.md). The game executable is unchanged.

Reproducibility identifiers:

```text
commando.exe SHA-256:
2c6103b5a6868bc2aa4bb30cae9f5f53341fb20c2f621436b67a459171859705
winning-inputs.tsv SHA-256:
297aa7aa67d4c42c7661dcad97db0f69c848ff224876a6f9811121b2cfbb081b
twelve-stages-complete.sta SHA-256:
282267f37396684f987033d099703b255772ebd21aa02f68b79db33710912ea4
run.mp4 SHA-256:
8a3ef33a4b37d0ff1877288942ea2763852f4c14aa89e59c6156ecb6a3b76ae2
```

Local artifacts are retained under `C:\mame-muriloq\runs\commando-tactical-12`
(search state, exact inputs, checkpoints, verification and summary) and
`C:\mame-muriloq\runs\commando-tactical-12-video` (AVI, MP4, recording report,
encoding/validation logs and first gameplay frame). These generated files and
ROMs are excluded from Git. See [the workflow guide](README.md) to create a new
run with a compatible executable and your own ROMs.

## Earlier eight-stage run

On 2026-12-13 the external search completed all eight unique Commando stages with
16-way movement/aiming, Air Support and More Bullets, stopping at the first repeat.

[Watch the complete run on YouTube](https://youtu.be/RQXzfFkrgN0).

| Measurement | Result |
| --- | --- |
| Deaths | 0 |
| Final score | 196,600 |
| Lives remaining | 7 |
| Input frames | 26,110 |
| Emulated duration | 437.812 seconds (7:18 rounded) |
| Evaluated candidates, including the level-1 prefix | 30,396 |
| Continuous replay checks | 424 / 424 matched |
| Recording checks | 424 / 424 matched |
| MP4 decoded frames | 26,111, including the initial movie frame |
| MP4 audio peak | -4.2 dB |

The search used width six and four MAME workers. It retained the verified level-1
prefix and resumed from saved state when correcting the cutscene-to-gameplay
handoff. It was not an uninterrupted fresh search under one worker revision.
The final exact-input route passed a continuous replay and a separate recording
replay. This demonstrates reproducibility of this route/build, not maximum score
or a guarantee that another search will find the same route.

A later [collision audit](COLLISIONS.md) confirmed that “no deaths” here means
no lives lost. Two native hit-state writes occurred during stage exits without
a lost life. This movie predates grenade/officer/structure priorities and the
multi-call search/input-handoff fix; retain its original executable for replay.

Reproducibility identifiers:

```text
commando.exe SHA-256:
2c6103b5a6868bc2aa4bb30cae9f5f53341fb20c2f621436b67a459171859705
winning-inputs.tsv SHA-256:
e92365c72f1ada67c990cb3b0aed737537dc256d80bb88ac54eff30109f5e172
final checkpoint SHA-256:
b22705efacf74c9a41e65c6154f5282c7993a902361571355f13f7d5b98951ff
run.mp4 SHA-256:
eacab7a98a38aefcf8dfd229ade8f9883597d3e94b75f4eb5cb57d42775ff597
```

The measured input/checkpoint/video artifacts are retained locally under
`C:\mame-muriloq\runs\commando-beam-all-stages` and
`C:\mame-muriloq\runs\commando-all-stages-video`. The earlier level-1 movie is in
`C:\mame-muriloq\runs\commando-level1-video`. These generated files and the ROMs
are not included in Git; this source tree alone does not contain the recorded
route's checkpoints or input files. See [the workflow guide](README.md) to create
a new run with your own compatible build and ROMs.

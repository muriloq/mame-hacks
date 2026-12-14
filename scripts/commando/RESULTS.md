# Verified eight-stage run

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

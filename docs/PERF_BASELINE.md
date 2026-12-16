# Performance baseline — corrected end-to-end measurement

Date: 2026-12-15
Machine: Windows desktop, NVIDIA GeForce RTX 4070 SUPER, Direct3D 12, Release
build (`ps2-native-recomp/build/native-bouncer/ps2run.exe`).

## Important correction

An earlier version of this document reported 600-frame numbers measured from
`work/gameplay.state` and treated them as gameplay. That was wrong: loading
that save state with the current runner returns to the **title screen**, not
the brawl where it was recorded. The state-based numbers were removed and
`tools/bench.py` was rewritten to measure from boot.

## Valid baseline: boot → title → Story Mode → opening → first brawl

Command used (headless, Direct3D 12, 1x scale, scripted pad presses):

```powershell
ps2run.exe games/bouncer/disc/SLUS_200.69 --disc games/bouncer/disc.iso `
  --game-dir games/bouncer --memcard games/bouncer/bench.ps2 `
  --frames 30000 --press 3200:start:20 --press 3900:cross:15 --press 4400:cross:15 `
  --press 5200:cross:10 ... --press 26800:cross:10
```

`tools/bench.py` drives the same sequence.

| Metric | Value |
|---|---:|
| Frames run from boot | 30,000 |
| Emulated time at 60 Hz | 500.0 s |
| Measured wall time | **135.09 s** |
| Host throughput vs 60 Hz real time | **3.70x** |
| New pictures / refreshes | **17,695 / 30,000** (one every 1.70 refreshes) |
| Picture gaps | 1 refresh: 5,529; 2 refreshes: 12,156; 3: 0; 4+: 9 |
| Approx. pictures per emulated second | 35.3 |

## What this tells us, and what it does not

- **Host throughput is ahead of real time on this desktop:** the headless run
  processes 30,000 frames (500 s of emulated 60 Hz time) in 135 s, 3.70x faster
  than real time. That is a throughput result, not a per-frame latency profile.
- **Picture cadence is not 60 distinct pictures per 60 refreshes:** over the
  whole run (logos, title, menus, 30 fps-style cutscenes, then gameplay) the
  game produced 17,695 pictures in 30,000 refreshes, roughly 35 pictures/s.
  This is dominated by cutscenes/menu cadence and must be segmented by scene;
  it does not by itself prove the brawl runs below 60 fps or at 30 fps.
- **Not yet measured:** real-time windowed frame-time distribution (p50/p95/
  p99, 1% low), GPU/CPU utilization, comparison against original hardware or
  PCSX2, later enemy-heavy combat scenes, Vulkan vs Direct3D 12 vs
  `PS2_GPU_HW=1` under the corrected boot benchmark, and scale 2x/3x/4x costs.
  A previous 300-frame "state" renderer comparison was invalidated with the
  state result above and must be re-run with `tools/bench.py` from boot.
- The windowed real-time run takes roughly 500 s + startup for 30,000 frames;
  do not run it in short iteration loops without a faster reference harness.

## Next performance work

1. Add per-scene capture markers (title, Options, cutscene, gameplay start,
   brawl steady-state) so picture cadence and frame time are reported per
   scene, not mixed across the whole boot.
2. Add in-runtime frame-time logging or PresentMon capture for real-time
   windowed runs, with p95/p99 reporting.
3. Compare against a reference capture of the same brawl on PS2/PCSX2 to know
   the intended picture cadence (30 or 60 pictures/s).
4. Re-run the boot benchmark for scales 1-4 and for Vulkan / `PS2_GPU_HW=1`.
5. Keep 60 fps a release gate only after per-scene real-time data exists.

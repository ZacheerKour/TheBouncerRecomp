# Performance baseline — first measured iteration

Date: 2026-12-15
Machine: Windows desktop, NVIDIA GeForce RTX 4070 SUPER, Direct3D 12, Release
build (`ps2-native-recomp/build/native-bouncer/ps2run.exe`, commit `a3e0a3c`
plus the PC Settings overlay patch).
Method: `python tools/bench.py --state work/gameplay.state --state-frame 28500
--frames 600 --scales 1,2,4 --headless`

`work/gameplay.state` is a save state recorded at frame 28500 during the first
Story Mode bar brawl (the state file and the test memory card are local and
git-ignored). Each run loads that state, then runs 600 more frames. The window
runs open a normal `--window` session; the headless runs use no window.

| Mode | Scale | Wall | 600 frames at 60 Hz | Wall ratio | New pictures / refreshes | Refreshes per new picture |
|---|---:|---:|---:|---:|---:|---:|
| window | 1x | 11.81 s | 10.00 s | 0.85 | 371 / 600 | 1.62 |
| window | 2x | 12.04 s | 10.00 s | 0.83 | 371 / 600 | 1.62 |
| window | 4x | 12.07 s | 10.00 s | 0.83 | 371 / 600 | 1.62 |
| headless | 1x | 2.70 s | 10.00 s | 3.70 | 371 / 600 | 1.62 |
| headless | 2x | 2.81 s | 10.00 s | 3.56 | 371 / 600 | 1.62 |
| headless | 4x | 2.87 s | 10.00 s | 3.48 | 371 / 600 | 1.62 |

Raw results: `work/bench_results.json` (local, not committed).

## What the numbers say

1. **Scale does not change wall time** at 1x, 2x or 4x, in either mode. The
   current bottleneck is not the output resolution/GPU compute path on this
   machine; it is CPU-side game/VU/IOP work or fixed pacing. Raising or
   lowering `PS2_SCALE` is not a 60 fps lever yet.
2. **Headless runs at 3.5-3.7x the 60 Hz wall target** (2.7-2.9 s for 600
   frames). The host can emulate more than 60 refreshes per second when not
   presenting to a window, so the CPU core is fast enough on this desktop.
3. **Windowed runs take ~11.8-12.1 s for 600 frames**, i.e. about 1.8-2.1 s
   more than the 10 s 60 Hz target; this includes process startup, state
   loading (45 MB) and presentation setup, so it is close to real-time pacing
   rather than a clean frame-time measurement. It does **not** prove steady
   60 fps: windowed frame-time percentiles and startup-excluded numbers are
   still missing.
4. **The game reports only 371 new pictures in 600 refreshes in this scene**
   (one every 1.62 refreshes; gaps: 145 of 1 refresh, 224 of 2 refreshes, one
   gap of 4+). That is roughly 37 distinct pictures per 60 refreshes. This
   could be the game's own 30/60 field cadence, an uncapped/undrawn frame
   pattern, or a current rendering shortfall; it has not been compared yet
   against a reference run on original hardware/PCSX2. **60 fps gameplay is
   therefore not established.**
5. Audio, cutscene/FMV pacing, combat-heavy scenes and later chapters have no
   timing data yet. This baseline covers only the first bar-brawl scene from
   a save state.

## Immediate next performance steps

- Add an uncapped windowed mode or in-runtime frame-time logger that excludes
  startup/state-load so windowed numbers are directly comparable to the 10 s
  target.
- Compare the 371/600 picture cadence against a reference capture of the same
  scene to learn whether the game itself intends 30 or 60 pictures per second,
  then separate "host misses real-time" from "game outputs 30 fps by design".
- Re-run the same benchmark at the title/Options, opening cutscenes and
  gameplay; then test Vulkan (`PS2_GPU_BACKEND=vulkan`) and the experimental
  hardware draw path (`PS2_GPU_HW=1`) for comparison.
- Use the baseline as a gate: any future renderer or settings change must not
  regress wall time, picture cadence or frame-time percentiles in this scene.


## Second pass: startup subtraction and renderer comparison

`tools/bench.py` gained `--subtract-startup` (runs a 1-frame probe in the same
configuration and subtracts its wall time) and `--extra-env KEY=VALUE`.
300-frame window runs at 1x from the same gameplay state:

| Configuration | Total wall | 1-frame probe | Steady wall | 300 frames at 60 Hz | Steady ratio | Pictures / refreshes |
|---|---:|---:|---:|---:|---:|---:|
| Direct3D 12 default | 8.30 s | 3.40 s | 4.90 s | 5.00 s | 1.02 | 221 / 300 |
| Vulkan (`PS2_GPU_BACKEND=vulkan`) | 7.04 s | 3.56 s | 3.49 s | 5.00 s | 1.43 | 221 / 300 |
| Hardware draw (`PS2_GPU_HW=1`) | 7.50 s | 2.17 s | 5.33 s | 5.00 s | 0.94 | 221 / 300 |

Startup subtraction removes the 45 MB state load plus process/presentation
startup. On Direct3D 12 the steady wall time is essentially the 60 Hz target
(4.90 s vs 5.00 s). Vulkan's measured steady wall was shorter than 5 s (not
vsync-paced the same way in this run); hardware draw was slightly slower than
the 60 Hz target once startup-pacing noise is considered. All three still
report **221 new pictures in 300 refreshes** in this scene, so the game-side
picture cadence remains the open question, not renderer scale. The 1-frame
probe is a rough constant estimate, not a frame-time distribution.

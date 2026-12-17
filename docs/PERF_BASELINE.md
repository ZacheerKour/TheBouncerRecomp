# Performance baseline

Date: 2026-12-15
Machine: Windows 11 desktop, AMD Ryzen 7 7800X3D (8 cores / 16 threads, 31 GB
RAM), NVIDIA GeForce RTX 4070 SUPER, Direct3D 12, Release
`ps2-native-recomp/build/native-bouncer/ps2run.exe`.
Audio device in the real-time run: SteelSeries Sonar - Gaming (SteelSeries
Sonar Virtual Audio Device), 96000 Hz, 8 channels; game mix 48000 Hz stereo.

## Why the earlier state-loaded numbers were removed

An earlier version measured 300/600 frames from `work/gameplay.state`. Loading
that save state with the current runner returns to the **title screen**, not
the brawl where it was recorded. Those numbers were invalid and were removed.
Headless throughput is not frame pacing and is not reported as fps.

## Scripted route and scene boundaries

All runs use the same scripted pad route from `tools/bench.py`: START at frame
3200, STORY MODE/Cross at 3900, NEW GAME/Cross at 4400, then Cross every 600
frames from 5200 through 26800. Scene boundaries were identified from the
runtime frame captures in `work/cadence/` (every 60th frame plus frames
28801-28879, ignored by git):

| Segment | Guest frames | What is on screen |
|---|---|---|
| boot | 1-3000 | Square/DreamFactory logos, opening montage, title transition |
| title | 3001-3390 | `Press START button` title screen |
| menu | 3391-4400 | Main menu and Story Mode sub-menu (fades) |
| cutscene | 4401-27000 | DFBC news, briefings, bar character scenes |
| transition | 27001-27300 | Load/fade into the first brawl |
| gameplay | 27301-30000 | First brawl with Sion/Volt/Kou HUD |
| brawl steady | 27601-30000 | First brawl after the opening transition |

## Real-time windowed 1x run (D3D12, default look, pace off)

Environment: `PS2_SCALE=1`, `PS2_WAIT_STATS=1`, `PS2_PRESENT_LOG=1`,
`PS2_FRAME_LOG=work/g1_1x_frames.csv`, `PS2_HITCH_LOG=50`,
`PS2_WINDOW_TITLE=The Bouncer`. Command path: `ps2run.exe
games/bouncer/disc/SLUS_200.69 --disc games/bouncer/disc.iso --game-dir
games/bouncer --memcard games/bouncer/g1_1x.ps2 --window --no-record
--frames 30000` plus the scripted `--press` arguments. The run took 501 s of
audio-device time for 30,000 frames (500.5 s at 59.94 Hz).

Summarised with `python tools/realtime_report.py` from the runner's frame log
and `[wait-stats]`/`[present]` lines (`work/g1_1x_report.json`, local):

| Segment | Frames | fps | p50 ms | p95 ms | p99 ms | worst ms | >25 ms | >33 ms | game pictures/s | flips/refresh | presented/s | skipped unchanged |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| boot | 2999 | 59.45 | 16.68 | 16.75 | 17.45 | 50.49 | 19 | 14 | 34.72 | 0.58 | 35.03 | 1205 |
| title | 390 | 59.93 | 16.69 | 16.74 | 17.73 | 19.22 | 0 | 0 | 39.50 | 0.65 | 44.02 | 96 |
| menu | 1010 | 59.93 | 16.69 | 16.73 | 16.74 | 19.45 | 0 | 0 | 58.53 | 0.98 | 59.98 | 0 |
| cutscene | 22600 | 59.91 | 16.68 | 16.74 | 16.81 | 84.82 | 8 | 4 | 31.07 | 0.52 | 31.07 | 10872 |
| transition | 300 | 59.96 | 16.68 | 16.72 | 16.73 | 18.31 | 0 | 0 | 57.60 | 0.96 | 58.60 | 7 |
| **gameplay** | 2700 | **59.94** | 16.68 | 16.73 | **16.74** | **16.91** | **0** | **0** | **60.16** | **1.00** | **60.00** | **0** |
| **brawl steady** | 2400 | **59.94** | 16.68 | 16.73 | **16.74** | **16.91** | **0** | **0** | **60.15** | **1.00** | **59.99** | **0** |

Interpretation:

- **First brawl at 1x is natively 60 pictures/s and holds 59.94 presented
  frames/s in a real-time window**, with zero intervals over 25 ms in both the
  2700-frame gameplay window and the 2400-frame steady brawl window. The
  emulation thread used ~12.7 ms/frame CPU on average and the drawing thread
  was busy ~20% of the second; there is substantial headroom at 1x.
- The long cutscene/movie section is natively **~30 pictures/s** (the runtime
  still clocks 59.94 refreshes/s and skips unchanged repeats: ~10,872 skipped
  over 376 s). Menus are ~60 pictures/s. Boot/title picture cadence is lower
  during loading/fades; boot has 14 intervals over 33 ms in 2999 frames
  (0.47%, worst 50.49 ms) around startup/shader work.
- Game-speed evidence over this 45 s gameplay slice: frame pacing averages
  59.94 fps (99.99% of the NTSC 59.94 field rate), the runtime reports fixed
  NTSC frame cycles, and the audio device received 500.50 s of sound in 501.04
  s with **0 queue-dry events and 0 dropped samples**. A full 2-minute
  gameplay slice and an in-game clock/save Play Time readout are still needed
  before calling G1 passed.
- Audio caveat (not a G1 pass/fail input): the end-of-run stretcher line says
  8.23 s of the 500.43 s of game sound was stretched (slowest tempo x5.00;
  0.06 s at the limit), despite no queue-dry events. Investigate for G4.
- This run did not capture live screenshots: `CopyFromScreen` grabbed the
  user's desktop instead of the game window and was discarded. Visual proof
  should use the runtime frame capture route from the same scripted frames
  (see `docs/PLAYTEST.md`), not desktop grabs.

## Real-time windowed 4x run and scale curve (D3D12, same scripted route)

The same real-time route at `PS2_SCALE=4` (`work/g1_4x.log`, 34,500 frames,
120 s of brawl) failed the 60 fps target:

| Segment | Frames | fps | p50 ms | p95 ms | p99 ms | worst ms | >25 ms | >33 ms | game pictures/s | flips/refresh | presented/s |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| boot | 2999 | 59.65 | 16.68 | 16.75 | 16.81 | 53.29 | 13 | 8 | 34.78 | 0.58 | 35.13 |
| title | 390 | 59.92 | 16.69 | 16.73 | 16.74 | 16.75 | 0 | 0 | 39.00 | 0.65 | 44.52 |
| menu | 1010 | 59.94 | 16.68 | 16.73 | 16.74 | 16.93 | 0 | 0 | 58.65 | 0.98 | 59.99 |
| cutscene | 22600 | 59.26 | 16.68 | 16.73 | 16.76 | 58.38 | 132 | 131 | 30.80 | 0.52 | 30.74 |
| transition | 300 | 20.38 | 50.52 | 53.46 | 57.45 | 58.26 | 286 | 285 | 20.21 | 0.96 | ~20.2 |
| **gameplay** | 7200 | **20.28** | **49.44** | **53.07** | **57.21** | **63.03** | **7189** | **7167** | **20.77** | **1.00** | **20.3** |
| **brawl steady** | 6900 | **20.28** | 49.45 | 53.08 | 57.21 | 63.03 | 6889 | 6867 | 20.77 | 1.00 | ~20.3 |

The run took 828.3 s for 34,500 frames (game time 575.5 s), and the
`[wait-stats]` lines show the window/drawing thread busy 100%, the emulation
thread waiting for the present **42.64 ms/frame**, `pictures in flight 3.00`,
and CPU per frame only ~14 ms. **4x is GPU/render-bound, not guest-CPU-bound.**
Audio log during the slow run: 575.58 s of sound in 824.66 s, 0 queue-dry, 0
dropped, 377.26 s stretched (expected when the game itself runs below real
time).

### Fast brawl state route and renderer comparisons

A new headless capture saved `work/g1_brawl.state` at guest frame 28600 from
the real Story Mode route. Loading it and capturing guest frame 28700 shows
the Sion/Volt/Kou brawl HUD and enemy, so state-based brawl benchmarks are
valid again (the old `work/gameplay.state` at frame 28500 remains a bad
capture that loads to the title screen; do not use it). Use
`tools/rtbench.py --load-state work/g1_brawl.state --state-frame 28600
--frames <state+frames>` for quick windowed comparisons (299 frames each,
real-time windowed, RTX 4070 SUPER):

| Variant (brawl, 299 frames) | fps | p50 ms | p99 ms | notes |
|---|---:|---:|---:|---|
| painter, 1x D3D12 | 60.15 | 16.63 | 16.69 | holds 60 |
| painter, 2x D3D12 | 60.28 | 16.59 | 16.67 | holds 60 |
| painter, 3x D3D12 | 41.90 | 24.15 | 28.84 | below 60 |
| painter, 4x D3D12 | 20.38 | 50.01 | 57.39 | GPU-bound |
| painter, 4x Vulkan | 18.98 | 53.05 | 60.89 | slower |
| `PS2_GPU_HW=1` wide routing + 4x Vulkan | 21.76 | 44.02 | 60.41 | write-backs: 208M px / 299 frames |
| 4x D3D12 + `PS2_GPU_STRIPS=1` / `=2` | 10.56 / 10.78 | 95.5 / 93.5 | 111 / 104 | much worse |
| 4x D3D12 + `PS2_GPU_SUBMIT_THREAD=1` | 20.24 | 49.75 | 57.10 | no change |
| 4x D3D12 diagnostic `PS2_GPU_SKIP=raster` (wrong picture) | 60.35 | 16.57 | 16.65 | confirms raster is the cost |

So 1x and 2x hold 60 fps; 3x (~42 fps) and forced 4x (~20 fps) do not. The
hardware card path is slower at 4x because it falls back/writes back large
pictures (208M pixels in 299 frames). No existing toolkit knob fixes 4x.

### Game clock against a wall clock (2026-12-16)

Survival, Auto scale, real window on the hidden desktop: the game's timer went
from 0'03"23 to 1'33"39 (90.16 s) while the wall clock advanced 90.28 s, +/- 0.1 s
for taking the pictures. So the game runs at its real speed.

### Where fixed 4x spends its time (2026-12-16, `PS2_GPU_PROFILE`, `bouncer-boq`)

Brawl state, guest frames 28700-28720, full screen 3440x1440 on the hidden
desktop: raster 40.7 ms a frame at 4x, 11.4 ms at 2x (times vary with the
card's clock). In one frame of 49 ms, 39.6 ms were 158 full-screen sprites
whose texture is a picture the game drew before: its blur and glow chain. The
first three of them (6 sprites each, 17,920 tiles) took 12 ms. All triangles
together took 5 ms. So the tile lists and the 3D are not the problem; a fix
has to draw those passes at 2x, or read and write them faster, in the
toolkit's rasteriser.

### Auto scale (2026-12-16, same 299-frame brawl state)

`keys.ini` and the launcher now default to **Auto**. Auto starts at 2x,
precompiles the 2x and 1x pipeline sets before the first frame
(`PS2_GPU_PRECOMPILE=2,1`, pipelines are cached per scale in `gpu.cpp`), and
steps down 2x -> 1x only when 20 of the last 30 frames were slower than
106 % of the 59.94 Hz period (sustained below ~56.5 fps; a gap over 250 ms
starts the window over). The first counter (3 consecutive slow frames) was
too eager: a background run hit one transient 80 ms stall and needlessly
dropped to 1x for the rest of the session. The F1 overlay and launcher still
expose fixed 1x-4x; fixed 4x is not hidden and still fails. (Starting Auto
at 4x with live `set_scale` was tried and rejected: each new scale compiled
shaders for ~1.3 s, giving 1.6 s + 0.1 s hitches and 55 fps over 299 frames.)

| Variant (brawl, 299 frames, windowed D3D12) | fps | p50 ms | p95 ms | p99 ms | worst ms | late >25 | missed >33 | pictures/s | ratio |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Auto (`PS2_SCALE=auto`), settles at 2x | **60.16** | 16.63 | 16.68 | 16.70 | 16.77 | 0 | 0 | 61.00 | 1.00 |
| Default keys.ini Auto (no `PS2_SCALE`) | **60.23** | 16.61 | 16.66 | 16.67 | 16.68 | 0 | 0 | 61.00 | 1.00 |
| Fixed 4x (re-run, still fails) | 19.03 | 53.60 | 57.51 | 61.54 | 62.22 | 297 | 294 | 19.60 | 1.00 |

Commands: `python tools/rtbench.py --scale auto --load-state work/g1_brawl.state
--state-frame 28600 --frames 28900 --label g1_auto_state300` and the same
`rtbench.py --scale 4 ... --label g1_4x_state300`; logs/reports are under
`work/g1_auto_state300*`, `work/g1_auto_default*`, `work/g1_4x_state300*`.
Auto log lines: `[auto] resolution auto: starting at 2x, stepping down to 1x
to hold 60 fps`, `[gpu] 10 shaders compiled for 2x`, `10 shaders compiled for
1x`, `resolution scale 2x: shaders reused from memory`, no `[auto] ... -> 1x`
step on this GPU.

### Auto 2-minute brawl slice and audio (2026-12-16)

`python tools/rtbench.py --scale auto --load-state work/g1_brawl.state
--state-frame 28600 --frames 35800 --label g1_auto_2min_state --extra-env
PS2_AUDIO_DUMP=C:/.../work/g1_auto_2min.wav` (windowed real-time, threads
normal, no frame capture in the pacing route):

| Segment | Frames | wall s | fps | p50 ms | p95 ms | p99 ms | worst ms | >25 | >33 | pictures/s | ratio | presented/s |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| gameplay (28601-35800) | 7199 | 120.075 | **59.95** | 16.68 | 16.74 | 16.78 | 16.95 | **0** | **0** | 60.02 | 0.9983 | 59.95 |

Auto stayed at 2x (no `[auto]` step-down). CPU averaged 10.16 ms/frame; window
thread busy 18.1 %; 7,142 game pictures in 7,154 refreshes. Audio device log:
**120.12 s of sound in 120.02 s, 0 queue-dry, 0 samples dropped, 0.00 s
stretched** (slowest tempo x1.00). The in-engine 48 kHz stereo WAV dump
(`work/g1_auto_2min.wav`) checked with `audio_gaps.py`: 120.0 s, **1 gap** of
1.0 ms at 92.936 s (0.01/s), no run of silence.

A full boot-to-brawl Auto run with `--frames-dir` was also attempted in the
background; `--frames-dir` switches the window to the single-thread capture
route, and that run picked up external 2-3 s `SDL_PollEvent` stalls (sound
device events 0x1100, audio dry 8 times) and an early wrong Auto step-down
since fixed. Its pacing numbers are not used; capture screenshots separately
from the real-time pacing route.

### Later scenes on Auto (2026-12-17, `bouncer-4kj`): measured on a busy card, see the next section

`tools/play_on.py` plays the story on from the first fight to the first boss; the
states were cut from such a run. `tools/rtbench.py --hidden --scale auto
--load-state <state> --state-frame <n> --frames <n + 1800>`, 1920x1080 window,
no pad input, start and end pictures looked at (`work/h_*_start.png`, `_end.png`).
Frames 120 to 1620 of each run:

| Scene (state in `work/`) | Window | fps | p50 ms | p99 ms | worst ms | >25 ms | >33 ms | Auto |
|---|---|---:|---:|---:|---:|---:|---:|---|
| First brawl (`g1_brawl`, 28600) | 1080p | 59.83 | 16.70 | 16.85 | 16.88 | 0 | 0 | 2x -> 1x |
| Versus, four fighters (`g1_versus`, 5700) | 1080p | 59.34 | 16.77 | 16.85 | 93.78 | 2 | 2 | 2x -> 1x |
| Station platform (`g1_story_73600`) | 1080p | 59.62 | 16.72 | 17.69 | 63.26 | 1 | 1 | 2x -> 1x |
| **Train roof (`g1_story_89400`)** | 1080p | **50.49** | 20.42 | 23.30 | 45.44 | 5 | 1 | 2x -> 1x |
| **Train roof** | 4K | **48.52** | 21.65 | 26.12 | 168.43 | 33 | 4 | 2x -> 1x |

The station fight ends during the run (then Points Exchange), and the train
fight near its end, so the averages flatter both. On the train the game waits 12
to 16 ms of every 20 ms for the picture, so the GPU is the limit, even at 1x; in
the first second, at 2x, a frame took 37 ms. The runner's memory did not grow in
the 18 s between two looks (0.60 to 0.96 GB by scene).

What this does not prove: the hidden desktop shows no pictures and has no sound
device, so how a player's screen takes the frames is open. Auto fell to 1x early
in every scene, also in the first brawl, which held 2x in a visible window the day
before: not explained yet (`bouncer-f1m`).

### Later scenes again (2026-12-17, `bouncer-f1m`): 60 fps is held, the runs above had a busy card

The same program, states and hidden desktop, a few hours later. Fixed 2x first: the brawl 60.27 fps (301 frames) and the whole train fight
**59.98 fps** (1501 frames, p99 16.73 ms, worst 17.05 ms, none over 25 ms), with the card 46 to 57 % busy at 2835 MHz. So neither the hidden desktop, the
window size nor the toolkit slows it. With another game at 4x running beside it (`work/gpu_load.py`), the brawl gives the pattern of
the table above: 22.7 ms a frame at 2x, then 1x and 16.9 ms. So something else was using the card during those runs; what it was is not proven
(no run of ours overlaps them; another project's load test was seen on the card at 09:45 the same day), and a low clock would look the same. `rtbench.py` now writes how busy the card is before a run, and warns over 20 %.

With the new Auto (below), 1080p, 1501 frames each, `work/n_*`:

| Scene | fps | p99 ms | worst ms | >25 ms | Auto |
|---|---:|---:|---:|---:|---|
| First brawl | 60.30 | 16.66 | 16.83 | 0 | 2x |
| Versus, four fighters | 60.34 | 16.62 | 19.42 | 0 | 2x |
| Station platform | 60.13 | 16.85 | 33.36 | 1 | one change |
| Train roof | 60.16 | 16.81 | 16.85 | 0 | 2x -> 1x in the first half second |
| Train roof, 4K window | 60.05 | 16.85 | 16.85 | 0 | 2x -> 1x in the first half second |

The first half second after loading the train state is slow at 1x too (16 to 24 ms); not explained. Rates a little over 59.94 come from the test's silent sound device.

GPU time a frame on the train (`PS2_GPU_PROFILE`, frames 89601 to 89620): 6.1 ms at 1x, 8.3 ms at 2x, 25.3 ms at 4x. At 4x the
longest passes are again full-screen sprites of the blur and glow chain, so the train is no case of its own: 4x is `bouncer-boq`.

**Auto comes back (2026-12-17).** It used to stay at 1x for the rest of the session after one busy moment. Now it tries 2x again after 30
seconds on time; a try that fails within 10 seconds doubles the wait, and three in a row end the tries (`host/auto_scale.hpp`, tested by
`tests/auto_scale_test.cpp`). In the game, with the card busy for the start of the run: 2x -> 1x at once, back to 2x later, and the change up cost no frame over 18.8 ms (the one down, under load, 102 ms).

## Output upscaler matrix (2026-12-16, `PS2_WINDOW_SIZE` + `PS2_UPSCALER`)

Windowed real-time state tests from `work/g1_brawl.state`, 299 frames each,
internal Auto held at 2x, `PS2_LOOK=sharp_edges`, D3D12, sequential runs (not
parallel, to avoid GPU contention). `auto` uses the new spatial Lanczos2 +
RCAS-style present pass when enlarging with the sharp look; `off` keeps the
previous look path; `spatial` forces it. All rows were 0 late / 0 missed with
ratio 1.00:

| Output window | Upscaler | fps | p50 ms | p99 ms | worst ms | log/report |
|---|---|---:|---:|---:|---:|---|
| 1920x1080 | auto | **60.29** | 16.59 | 16.67 | 16.69 | `work/g6_1080p_auto300*` |
| 1920x1080 | spatial | **60.23** | 16.61 | 16.69 | 16.72 | `work/g6_1080p_spatial300*` |
| 2560x1440 | auto | **60.20** | 16.61 | 16.69 | 16.71 | `work/g6_1440p_auto300*` |
| 3440x1440 | auto | **60.25** | 16.60 | 16.68 | 16.69 | `work/g6_uw1440_auto300*` |
| 3840x2160 | auto | **60.27** | 16.59 | 16.68 | 16.69 | `work/g6_4k_auto300*` |

The default 960x720 window at 2x internal still uses the existing reducing
path (`reduced_scene`), so the spatial pass only activates when the output is
larger than the internal picture (1080p and above here, or 1x internal in a
720p+ window). Visual present-output screenshots are still open: `--frames-dir`
captures the internal GS picture, not the window blit.

## Headless throughput baseline (still valid as a throughput number only)

Earlier corrected headless run from boot: 30,000 frames in 135.09 s (3.70x
the 500 s 60 Hz target), 17,695 new pictures / 30,000 refreshes (mixed
scenes). This is useful for relative translate/draw throughput, not for frame
pacing or G1.

## Next performance work

1. Fixed 4x painter is ~3x too slow (19-20 fps; raster dispatch is the cost).
   Auto/default now starts at 2x and holds 60 (2x holds 60 on this GPU) with
   fixed 1x-4x still offered. Do not hide the fixed-4x failing row; G1 stays
   open until the highest offered scale passes or the owner decides a
   different max/default policy. Routes for 4x: profile/optimise the compute
   raster shader (shader cost, overdraw, tile lists).
2. Capture runtime screenshots at title (3300), menu (3600), brawl (28800,
   30000) with the same route so the measured scenes have visual evidence.
3. Measure a later, heavier scene. (The game clock was compared with a wall
   clock on 2026-12-16, see above.)
4. Check the audio stretcher's stretched windows and test with
   `scripts/audio_gaps.py` on an in-engine WAV dump.
5. Only after 4x/Auto pass, measure the weakest-GPU target. Auto was also
   checked in a fresh-process default-keys run (no `PS2_SCALE`) at 60.23 fps;
   a full boot-to-brawl real-time Auto run is still worth capturing with
   audio/screenshot proof.

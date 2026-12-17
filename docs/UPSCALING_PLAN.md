# Native upscaling plan

Date added: 2026-12-16. Related: `docs/REVIEW.md` sections 2-3, `docs/PORT_GOALS.md`
G6, `docs/PERF_BASELINE.md`.

## Goal

Separate the **internal PS2 render scale** from the **output resolution** so the
window/desktop sees a native-resolution, cleanly upscaled picture at 720p,
1080p, 1440p, 4K and ultrawide resolutions, while keeping 60 fps on the
reference PC and preserving the game's 4:3/16:9 framing, HUD and text.

Today `PS2_SCALE` renders the PS2 framebuffer at 1x-4x (or Auto 2x -> 1x) and
the present pass stretches that picture to the window with one of the existing
`look` filters (`crisp`, `crisp_edges`, `soft`, `soft_edges`, `sharp`,
`sharp_edges`) plus 2D sharpness `sharp_2d`. That is a picture filter, not a
complete native-upscaling feature: there is no explicit output-resolution /
upscaler setting in the launcher or F1 overlay, no FSR/NIS-style spatial
upscaler, no output test matrix and no acceptance gate for modern resolutions.

## Definitions

- **Internal render scale (`scale` / `PS2_SCALE`)**: the resolution at which
  the recompiled GS model draws (`640x448` native framebuffer multiplied by
  scale 1x-4x, or Auto).
- **Output upscaling**: the final resize of the internal picture to the
  window/desktop pixel grid. This is where native upscaling lives.
- **2D/text sharpness (`sharp_2d`) and `look`**: filters inside the scaled GS
  draw/present path; they stay and become quality inputs to the new plan.
- **Widescreen**: aspect/geometry handling (`--widescreen`); separate from
  upscaling but part of the same visual test matrix.

## Options to evaluate

| Option | What it is | Pros | Costs / risks | Decision |
|---|---|---|---|---|
| Existing `look` filters | Cubic sharp / soft / crisp edge-smoothing in the present blit | Already works, zero dependencies, holds 60 at 2x | Softens text at high output resolutions; no RCAS-style detail recovery; not user-visible as an output setting | Keep as baseline / fallback |
| Spatial FSR1 / NIS-style pass | Single-frame EWA/sharpening + RCAS-style contrast-adaptive pass in `blit.wgsl` | GPU-agnostic, no motion vectors/depth, deterministic, works with PS2 frames, permissive licences (verify FidelityFX FSR1 / NVIDIA NIS SDK terms before vendoring) | New WGSL pass cost at 4K; ringing if sharpness too high; must respect aspect/pillarbox; cannot invent detail | **Recommended first implementation** |
| Sharp bilinear / integer / nearest | Preserve crisp 2D pixels and edges | Great for menus/pixel art, cheap | Poor for 3D and non-integer window sizes | Keep as existing `crisp`/`sharp` choices; add test coverage |
| Temporal upscalers (FSR2/3, XeSS, TSR) | Multi-frame reconstruction | Best quality at very low internal resolution | PS2 GS gives no depth/motion/jitter buffers; ghosting on 30 fps movies/2D; large integration; licence/config burden | Out of scope for first pass |
| DLSS / vendor AI | Driver/ML upscaling | High quality on RTX | RTX-only, requires depth/motion/engine integration | Not for baseline; revisit only if temporal inputs exist |

## Phased plan

### Phase 1 - Settings and ownership

- Add explicit output settings shared by launcher and F1 overlay / `keys.ini`
  (or one unified store): `output_upscaler` (`auto`, `off`, `sharp`, `fsr1`,
  `nis`), optional sharpness, and output resolution/window size policy.
- Decouple these from internal `scale`; keep `PS2_SCALE`/`scale` behaviour
  intact. Show the active internal scale and output upscaler in the F1 overlay
  and launcher, persist them, and log both at startup.
- Default policy: `upscaler = auto` picks the best available spatial mode for
  the output size; `Auto` internal scale remains default and still falls back
  2x -> 1x to hold 60.

### Phase 2 - Present-pass spatial upscaler

- Implement the selected spatial upscaler in the WebGPU present pass
  (`runtime/src/gs/gpu/blit.wgsl` / `gpu.cpp`) after the internal picture is
  resolved, before the menu overlay so HUD/overlay stay crisp.
- Support aspect-correct 4:3 and 16:9 pillarbox/letterbox and resizable
  windows; no seams/bleed at picture edges; keep 2D font/menu behaviour under
  `sharp_2d` / `look`.
- Start with sharp/FSR1-style EWA + RCAS pass and keep the existing `look`
  modes as explicit choices. No temporal/ML dependency in phase 2.

### Phase 3 - Measurement and visual gate

- Extend the perf harness to set output resolution/window size and save
  screenshots at the same scripted scenes (title 3300, menu 3600, brawl 28800
  and 30000) at 1280x720, 1920x1080, 2560x1440, 3840x2160 and 3440x1440.
- Report real-time frame pacing at internal Auto/2x/1x and fixed 4x with each
  upscaler, plus GPU/CPU busy time where available. Target: 60 fps at 1080p on
  the reference RTX 4070 SUPER with Auto internal scale; document the weaker
  GPU target only after Auto/fixed-4x policy is settled.
- Add image checks (compare screenshots against 1x/2x native references for
  text/HUD/menu legibility, seam/edge artifacts, pillarboxing and movie
  framing). No hidden change to game speed or picture cadence.

### Phase 4 - Player-facing polish

- Launcher settings rows/description and F1 overlay rows for upscaler,
  output resolution and sharpness, with defaults and reset; update
  `README.md` and `docs/PLAYTEST.md`.
- Verify saves/memory-card hash are unaffected by upscaling settings; test
  fullscreen toggle, window resize, DPI scaling and ultrawide.

## Acceptance criteria for G6

1. Launcher and F1 overlay expose an output upscaler choice (including a
   spatial FSR1/NIS-style mode and Off) separately from internal render scale,
   persist it and log it at startup.
2. 1080p output holds 60 fps on the reference machine with Auto internal
   scale (and fixed 1x/2x still hold 60); no regression to existing fixed-4x
   failure reporting.
3. Runtime screenshot proof exists for 720p, 1080p, 1440p, 4K and 3440x1440
   on title/menu/brawl with no seams, bad pillarboxing or unreadable text.
4. Licences of any vendored upscaler shader are recorded in `THIRD_PARTY.md`
   and no game data is added.
5. `playtest` docs and tests cover switching upscaler/resolution at runtime or
   restart, and saving settings does not touch the memory card.

## Risks / open questions

- PS2 2D art and glyphs are not resolution-independent; the upscaler must not
  undo the 2D sharpening path or create halos around text.
- Movies are natively ~30 pictures/s and may show different artifacts from
  real-time 3D; judge them separately.
- Spatial upscaling cannot recover detail below 1x; Auto internal scale policy
  interacts with output resolution and should be tuned after the perf matrix.
- Owner decision needed on whether vendor names (FSR/NIS) are exposed in the
  UI or only internal mode names, and on the public release licence text.

## Evidence / implementation log

- 2026-12-16: plan added, gate G6 opened. Current (`Auto scale + G4
  save-resume`) still has only the existing `look` filters; no FSR/NIS pass,
  no output upscaler setting and no output-resolution test matrix yet.
- 2026-12-16 (phase 1-2 first slice, `patches/0003-output-upscaler.patch`):
  - `keys.ini` setting `upscaler = off|auto|spatial|sharp` (default `auto`),
    overridden for a run by `PS2_UPSCALER`; parsed/written by host/keymap,
    logged at startup as `[video] output upscaler: ...`.
  - Launcher SETTINGS includes `Output upscaler` (Off/Auto/Spatial
    (FSR-style)/Sharp (cubic)) and writes both `launcher.ini` and `keys.ini`;
    F1 overlay has `Display / Output upscaler: < ... >` cycling and writing
    `keys.ini`.
  - `blit.wgsl`: `sharp_scene` now takes a Lanczos2 weight path plus the
    existing contrast-adaptive sharpening (RCAS-style); video-options bits
    3..4 choose off/auto/spatial/sharp. `auto` uses spatial when enlarging
    with the sharp look; `off` keeps the previous `look` path unchanged.
  - Test hook `PS2_WINDOW_SIZE=WxH` sets the initial window size (useful for
    the output-resolution matrix; not yet a launcher setting).
  - Windowed real-time tests, 299 brawl-state frames, internal Auto 2x,
    sequential runs: 1080p auto **60.29 fps** (p50/p99 16.59/16.67 ms,
    0 late/0 missed), 1080p spatial **60.23 fps** (16.61/16.69 ms, 0/0),
    1440p auto **60.20 fps**, 3440x1440 auto **60.25 fps**, 4K auto
    **60.27 fps**, all ratio 1.00; local logs/reports `work/g6_*`.
  - Limitation found: `--frames-dir` captures the internal GS picture
    (`1280x896` at 2x), not the present-pass window output, so the visual
    comparison screenshots still need a present-output capture route.
- 2026-12-16 (`bouncer-b8r`): the Lanczos2 weights are replaced by the
  edge-directed kernel of FSR 1 (EASU; licence in `THIRD_PARTY.md`), since
  Lanczos2 is nearly the cubic of the Sharp look: with the default look, Off
  and Auto were at most 2/255 apart in a fight at 3440x1440. Now up to 34/255
  at 2x (1,031 pixels of a 1900x160 strip over 8/255) and 31/255 at 1x (3,871
  pixels), where slanted floor lines and outlines lose their steps. Off and
  Sharp stay the same picture with a Sharp look: Off leaves it to the look,
  Sharp is that look whatever the look is. `devtest.py check` compares
  Spatial with Sharp. EASU does not add anti-aliasing: hard stairs of the 3D
  picture itself stay.

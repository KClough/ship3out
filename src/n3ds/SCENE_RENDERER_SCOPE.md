# Scope: a ship3out scene renderer for the New 3DS

Written 2026-12-21, before the scene renderer was built; kept as the record of that plan. For what the port does now, see `README.md`.

## Where the port stands

The 3DS port runs ship3out's reconstructed game (G) and draws the game's **original PS1 GPU commands** on the 3DS GPU. This is ship3out's "Legacy" view, plus stereo from per-vertex GTE depth. So it looks like the PS1 game:

- a 4:3 picture;
- 25 new pictures per second (PAL);
- PS1-precision vertices (wobble), PS1 draw distance;
- no real depth buffer: stereo shifts each vertex by its own SZ.

Measured on the console (race, previous build): 120 of 121 seconds held 25 pictures/s. The game core (core 2) was about 48% busy in the median second and about 67% in the worst. The GPU-replay core (core 0) was about 17% busy (median).

## What ship3out's own renderers add, and why they don't run as they are

| Renderer | What it gives | 3DS |
|---|---|---|
| **Remastered** (`src/r`, ~4,300 lines of C plus ~650 lines of shaders, SDL_GPU) | High resolution, real widescreen, extended draw distance, smoother motion (interpolated presentation), exact vertices, a depth buffer, soft particles, depth-tested flares, a box-filter resolve | Built on SDL_GPU with Vulkan-class shaders and a compute pass. The 3DS's PICA200 has fixed-function fragment combiners (6 TEV stages), no compute, no fragment depth reads, a 1024-texel texture limit and 6 MB of VRAM. It needs a rewrite, not a port. |
| **Classic** (`src/classic`) | The PS1 look rebuilt from the scene stream on the CPU | A CPU rasterizer. Far too slow on the 3DS's 268 MHz ARM11s. |

Both draw from the same input: G's **scene stream** (`include/wipe/scene.h`). It's a per-field section of records: FIELD, VIEW (camera rotation, position, projection), TEXTURE updates, MESH / TRACK strips, MODEL plus INSTANCE poses, SKY, EFFECT (particles, billboards), OVERLAY / HUD records, SHADOW, CONTACT planes, and RACE_MOTION for interpolated substeps. `src/scene/scene.c` (~1,050 lines, plain C) decodes it into a `DecodedScene`.

## Measurements (2026-12-21)

- **Scene stream size** (Azahar, race, `SCENE_DRAW_ORIGINAL`): about **3.4 MB/s**, about **136 KB per field**, up to 176 KB.
- **G's cost to record it** (Azahar at 300%; the console is about 2-3x slower on this kind of work):
  - "scene" +45 ms/s, "gfx" +40 ms/s (the recording hooks), "reply" +80 ms/s (packing, plus a software picture copy that a real scene renderer would not ask for);
  - G's total went from about 400 to 800 ms/s with both paths on;
  - a scene renderer would turn off the PS1 path's recording and rasterizing (`skip_scene_draw`), which saves about 50-110 ms/s of "raster".
- **Decode cost on the 3DS** (`scene_read` on the replay core): **not measured**. The Azahar probe run saturated the emulated CPU and logged nothing. It must be measured on the console (see Phase 0).
- `scene.c` compiles for the 3DS unchanged. The host build now includes it.

## What a citro3d scene renderer would look like

- **Input:** the decoded scene, on core 0, after each field (the same hand-over as today's GP0 frames).
- **World:** track strips, models and sky as real 3D geometry. Use the VIEW record's camera matrix and a 24-bit depth buffer instead of painter's order.
- **Textures:** the scene's TEXTURE records mirror VRAM. Reuse today's block cache and shared atlases (CLUT decode, STP alpha codes, two-pass semi-transparency).
- **Stereo:** two real cameras (an eye offset in view space) instead of today's per-vertex x-shift. This gives correct parallax everywhere, with the HUD and overlays on the screen plane.
- **Widescreen:** a projection built for 400x240 (or 16:9 at 2x supersampling), with the HUD laid out by the OVERLAY layout anchors (`SCENE_LAYOUT_*`), as Remastered does.
- **Draw distance:** `SCENE_DRAW_ALL` / radius modes are already in G; the cost is more geometry.
- **Smoother motion:** RACE_MOTION and the previous-pose tables (`scene_previous_pose`) let ship3out interpolate between PAL updates. On the 3DS that means 50 pictures/s presentation from 25 game pictures/s, if the CPU allows.
- **Effects the PICA200 can't do as Remastered does:** soft particles (they need the depth buffer as a texture), depth-tested flares (approximate with a CPU visibility test, or drop), contact-plane conservative depth (use a polygon offset or drop), the glyph-footprint filter (use the 2:1 present). Fog/haze maps to PICA fixed-function fog.

## Risks

1. **CPU budget (the deciding unknown).** Core 2 already carries G (with sound emulation about 25%). Scene recording adds roughly as much as it removes. Core 0 must decode about 136 KB/field and build geometry; Remastered's CPU side (`r_world.c`) does per-vertex work for interpolation, contacts and effects that was written for desktop CPUs.
2. **Fidelity.** Remastered's look depends on per-pixel shader effects. Without them, the 3DS result would be "Remastered geometry with PS1-style shading" — still a big step (widescreen, precision, real depth, draw distance), but not the PC Remastered look.
3. **Size.** `r_world.c` alone is about 2,000 lines of SDL_GPU-specific code. A citro3d version is a new renderer: estimated **2-4 weeks** of focused work for parity on the race view, more for every menu and effect path.
4. **Two renderers to maintain**, unless the GP0 path is kept only for menus and movies (likely the right split).

## Suggested plan, with a go/no-go first

- **Phase 0 — measure on the console (1 day).** Run with `scene_probe = 1` in `tune.txt` on hardware: one race, then read the log. If decode plus G recording doesn't leave headroom at 25 pictures/s, stop here and keep the GP0 path (adding the game's own 16:9 race view).
- **Phase 1 — a geometry spike (3-5 days).** Draw track, models and sky from the decoded scene with a depth buffer, widescreen projection, the existing texture cache, flat semi-transparency, and two-camera stereo. Keep GP0 for menus, HUD and movies. Measure a full race on the console.
- **Phase 2 — parity (1-2 weeks).** Effects, shadows, overlays/HUD from scene records, weather, director/replay cameras, split screen.
- **Phase 3 — extras.** Interpolated 50 pictures/s, extended draw distance, bilinear/perspective texturing.

The cheaper alternative stays open: the game's own 16:9 race aspect (`link_race_widescreen`, `settings->aspect == ASPECT_16_9`) works on today's GP0 path and can be stretched to the full 400 pixels in about an evening, with no new renderer.

## How to run the probe

1. Set `scene_probe = 1` (and `profile = 1`) in `sdmc:/3ds/ship3out/tune.txt`.
2. Race, exit, and read `log.txt`. The `scene stream` lines give KB/s, the largest field, decodes per second and decode ms per second. In the `prof` lines, "scene" and "reply" are G's recording cost.
3. Set `scene_probe = 0` again afterwards. It costs speed and is for measuring only.

Note: with core 2 saturated, the log writer (priority 0x3F) can fall behind. Lines are queued, never blocking, and may arrive late or be dropped when the 32 KB ring is full.

## Phase 0 result (console, 2026-12-22): no-go

One race with `scene_probe = 1` (build c28bd5f2; the first probe build crashed on a 32 KB main-thread stack, now 1 MB):

- Pictures/s median **18** (min 15), against 25 without the probe.
- G median **926 ms/s**, saturated: scene 58, reply 123 (packing plus the software picture copy), gfx 154, raster 135, audio 199.
- Decode on core 0: about 39 ms/s, about **1.1 ms per field**. Cheap.

A scene renderer would drop raster (~135) and part of reply (~60), which leaves G at about 730 ms/s at 18 pictures/s, or about 1000 ms/s scaled to 25. That's over budget before any renderer work. G's scene recording would need a major rewrite before this is worth starting. The port stays on the GP0 path; widescreen comes from the game's own 16:9 race aspect.

## Fair probe (console, 2026-12-22): go on the game core

The first probe ran both the PS1 path and scene recording, plus a software picture copy. `scene_probe = 2` instead asks for `LINK_PICTURE_NONE` in races, so G skips its PS1 drawing (`skip_scene_draw`) as it does for ship3out's own renderer. Console race, build 0858d8d4, 63 race seconds:

- Fields/s median **50** (min 19, one-off).
- G median **643 ms/s** (64%), max 857 (86%): gfx 234, scene 85, audio 264, physics 16, raster 0, reply 3. Today's GP0 build: median ~477, max ~665.
- Decode on core 0: **1.2 ms/field**.

So a scene renderer fits on the game core, with about a third of it spare in a median second. Still unmeasured: core 0 drawing 30 interpolated pictures/s. Next: the Phase 1 geometry spike.

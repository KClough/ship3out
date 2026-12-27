# Nintendo DS port

The native game code (src/game) and the Classic engine, built for the DS
ARM9 and run in melonDS. Pressing B (PS1 Cross) goes from boot through the
menus into race 1 and the race runs, with sound. Hold B for thrust.
Tap X to cycle between chase, forward (no ship visible) and cockpit views.
On Android, turn off melonDS's JIT if ships or the starting signal disappear.
Russian is the sixth entry on the language screen. When storage is available,
the last selected language is highlighted on the next boot.
Options includes Game Setup, Records, Load/Save and Exit. Controller remapping,
sound and video setup, link play and loading saved time trials are unavailable.

The lower screen shows loading progress, controls, circuit previews and team
ratings. During a race it shows the track, position, speed, lap times, energy
and weapon. Cyan marks the player, amber the opponents and red player two.
Pause to review lap times.

## Saves

Enable a **writable homebrew SD card** (DLDI) in melonDS before booting.
Use the same SD image on subsequent boots. Saves are on the SD card, not in
a retail `.sav` file. The game remains playable without storage; look for
`SD unavailable` on the bottom screen.

Preferences, records and progress save automatically on menu changes,
leaving pause and exiting a race. Back up both `SHIP3OUT.SV0` and
`SHIP3OUT.SV1` from the card root. If one write is interrupted the previous
copy can still load. If both copies are damaged, autosave will not overwrite
them. Back them up before using the manual save option.

## Reference timings (melonDS, JIT off, FreeBIOS, direct boot)

These figures describe the original prototype, not a benchmark of the current build.

- Menus: 60 fps.
- Race 1: a steady 25 fps with sound (the game updates every 2 PAL fields,
  so 25 is its cap). One update takes 33 ms of the 40 ms it has on average;
  the busiest stretch, the start with every ship in view, about 37-38 ms.
  Per update: game logic 4 ms, scene build 13 ms, model jobs 6-11 ms,
  2D and ordering-table walk about 6 ms, sound 1.2 ms.
- Real-time pacing: in the menus and the race each PAL field takes at least
  20 ms, as on the PS1; a late field is made up by the next ones (up to two
  fields). `-DDS_NO_PACING` turns it off, for measuring.
- Another track (reached with `-DDS_SCRIPT_RIGHT=400`, a different venue
  and ship): about 27 ms per update, the busiest stretch about 30 ms.
- The first milestone, with the PS1 software rasterizer, ran the race at
  0.9 fps.

## What the DS hardware does

- 3D: the geometry engine draws the models from display lists that are
  built once, kept in an LRU pool, colour-patched and sent by DMA (ds3d.c).
  2D primitives go straight to the geometry engine too.
- Hot code in ITCM; the hardware divider does the 64-bit divisions
  (hwdiv.s). The 32-bit ones gained nothing and stay in software.
- Sound: PS1 ADPCM samples are transcoded at upload to DS IMA-ADPCM and
  played on the 16 DS channels through the ARM7 (ds_sound.c and the
  SHIP_DS part of src/spu.c). The 24 PS1 voices keep only what the game
  reads back (envelope level, end flags); the quietest channel is taken
  when all 16 are busy. Samples over 256 blocks are kept at half rate.
  Cost: about 0.3 ms per update, plus 1.1 ms in the game's own sound driver.

## Speed-ups (same game state; the picture at field 3500 is unchanged)

- Visibility box tests: the eight corners walked incrementally, in ITCM,
  edge tests skipped once they cannot matter (hw_cull_small).
- Sky: its 260 vertices projected by gte_rtps_sxy, which gives RTPS's
  screen position without the full GTE step; the last four still run
  through the GTE so it ends in the same state.
- 2D: polygons and ordering-table slots run straight from the packet
  (gpu_gp0_packet); the depth for each slot is remembered.
- Display lists: a list built again reuses its old place in the pool, so
  the pool no longer fills and rebuilds every list in one frame; the
  change check sums four words a step.

## Scene stream or a direct draw path? (measured, not switched)

Race 1 to field 3500, no pacing; today's build is 33.3 ms per update.

- **Drawing switched off** (`DRV_NO_DRAW`: world, ships, effects, shadows and
  trails skipped, HUD kept): 16.2 ms per update. Every ship's position, speed
  and velocity checksum at update 1500 is the same as with drawing on
  (`DRV_STATE_SUM`), so drawing never feeds the race. Drawing costs 17 ms.
- **Recording the scene stream** (`DRV_SCENE_RECORD` with
  `tools/scene-record-measure.patch`, Original distance, no texture mirror):
  during the start the scene build goes from 10.5 to 67.6 ms per update, about
  57 ms more, mostly copying models into records (memcpy, model_face, memcmp).
  One update's scene is about 175 KiB, and the resident world is 326 KiB
  with its index cut to 8 KiB for the test (217 KiB of track templates,
  models growing past 99 KiB), 446 KiB with the full index. The original
  measurement borrowed space from the game heaps and stopped after about
  40 updates.
- **Direct draw-call path** (estimate from a 4,900-sample profile): the track
  and models already go to the 3D hardware as display lists. What a direct
  path would still drop: the CPU GTE projection (3 ms, half of it the sky
  grid), the PS1 packet walk (4.8 ms), the record hashing that finds models
  again (1.5 ms) and some packet writing in effects (about 1 ms). About
  8 to 10 ms per update, so 23 to 25 ms on average and about 27 ms in the
  heaviest windows instead of 37. Racing stays at 25 fps (50 fps needs under
  20 ms, below the 16.2 ms floor plus culling and the hardware sends), but every
  window gets about 5 ms per field of headroom. The two frame pages still
  reserve 120 KiB of packets each plus ordering tables. DS3D puts track
  jobs in those packets and needs no separate software track polygon pools.
- **PS1 VRAM backing**: indexed texture pages and unused texture slots hold
  the original PS1 words. A write or eviction restores affected 64 × 16
  halfword tiles to main RAM. Direct-colour conversion still needs a source
  copy. `DS_MEMORY_STATS` reports the main-RAM backing separately.
- The display-list cache defaults to 256 KiB (`DS3D_LIST_POOL_KIB`).
  Bank I holds the sound engine's ADPCM end and repeat flags.

## Direct draw path (being built)

Each step keeps the race checksum at update 1500 (`DRV_STATE_SUM`, 03e86e6c).

- **Sky** (scene_submit.c, `ds3d_sky_begin`, `ds3d_sky_grid`): the sky grid and
  skyline strip go to the geometry engine as world-space quads under the
  camera's turn, as one job in the grid's ordering-table place, kept behind
  everything. The GTE still projects the last four sky vertices so it ends in
  the same state. `DS_PACKET_SKY` brings back the packet sky. 33.2 to 30.3 ms
  per update.
- **Effects**: exhaust, wing trails, weapon effects and fades use DS
  transparency to approximate the original additive and subtractive blends.
- **Model transforms**: a model now loads only its pose (4x3) and the
  geometry engine multiplies it by the perspective, which stays in the
  projection matrix while models are drawn (`DS3D_CPU_PROJ` brings back the
  CPU product). ds3d_hw_begin 0.9 to 0.5 ms per update; 29.3 to 29.0 ms in
  the profile run; same picture.
- **Jobs straight from the packet**: a model, track or sky job in the
  ordering table runs from its packet without the GPU command copy. Race 1
  profile run: 28.7 ms per update (30.6 after the sky).
- **HUD**: drawing the whole HUD costs 0.5 ms per update (`DS_NO_HUD` turns
  it off for measuring), so it stays on its packets; a direct HUD could save
  only part of that.

### Race logic with drawing off (race 1)

The 16.4 ms per update measured with drawing off (`DRV_NO_DRAW`) was not all
work: about 5.3 ms of it is spent waiting for the 3D buffer swap. The `WORK`
line of `DS_STATS` prints the time less that wait; between race updates 550
and 2050 the logic took 11.1 ms per update. The profile's shares (AI the
largest, then the GTE, collision, physics and division) are of busy time, so
scale them to that figure, not to 16.4 ms.

GTE fast paths, each with the same race checksum and picture:

- **Inline register access** (wipe/gte.h): plain data registers (IR, MAC,
  vectors, OTZ, SZ, SXY, LZCS/LZCR) are loaded and stored in place; RGBC and
  RGB0..2 (the undefined-CODE guard), the SXYP push and IRGB/ORGB still go
  through gte.c. `GTE_NO_INLINE_REGS` turns it off. 11.1 to 10.6 ms.
- **SQR in fast memory**: about 100 a frame; IR squared cannot overflow the
  accumulator, so only the IR upper bound is checked. 10.6 to 10.4 ms.
- With drawing on, fields 1500 to 2500 of race 1 went from 28.5 to 27.5 ms
  per update.
- `GTE_HIST` (game and DS flags) prints the commands, their time and the
  register traffic per update; the race issues about 100 SQR, 12 RTPS,
  8 DPCS and 8 MVMVA a frame.

Tried and left off by default:

- **32-bit division on the hardware divider** (`DS_HW_DIV32=1`, hwdiv.c):
  same results, same race checksum, but no faster in melonDS: the wrapped
  division takes 1.39 ms per update with interrupts held off and 1.20 ms with
  a check of the result instead, against 1.27 ms for the library's routine.
  The divider's register round trip costs about what the library's
  CLZ-based loop does.
- **libgcc's division in ITCM** (`DS_DIV_ITCM=1`, the library's own objects
  with their code section renamed): 0.07 ms per update, not worth 0.6 KB of
  ITCM.

## Left out

Exact PS1 glow and blending (menu and HUD sprites approximate additive and
subtractive ink with alpha), brightening, texture windows,
reverb, CD music, movies, noise and pitch-modulated voices (the game uses
none in race 1).

## Memory

The normal build targets the 4 MiB DS and DS Lite. No debugger RAM is needed.
For larger profiling builds use `DS_DEBUG_RAM=1` and run the headless
emulator with `MELONDS_DEBUG_RAM=1` (8 MiB).
Use `DS_DSI=1` for the 16 MiB DSi layout; launch that ROM in DSi mode.

The course heap holds the logo, sample sources and startup banks until upload.
The normal DS build reuses it for menu code, then for the race. Course banks
use the PSX port's packed scenery, points and triangle records. Archives stay
on NitroFS: skipped entries are not read, and compressed entries decode
directly into their destination in 16 KiB input chunks.

## Build

From the repository root, install [BlocksDS](https://blocksds.skylyrac.net/docs/setup/)
and load its environment (`source /opt/wonderful/bin/wf-env` on Linux).
Use an existing ship3out import, or import your disc with the desktop game first.

```sh
make nds -j8
```

The ROM is `build/nds/wip3ds.nds`. `ASSETS=/path/to/assets` overrides
the default `$XDG_DATA_HOME/ship3out/assets` (`~/.local/share/ship3out/assets`
if unset). NitroFS includes the menu overlay and game data, not movies or music.
Set `BLOCKSDS` to the SDK core and `WONDERFUL_TOOLCHAIN` to the toolchain root
for a nonstandard installation. No changes to the SDK linker files are needed.
Use `make nds-clean` for a fresh ROM build, `make nds-dump` for disassembly,
and `make nds-sdimage` or `make nds-dldipatch` for flashcart testing.

For a desktop smoke test without the SDK, run:

```sh
make nds-host -j8 EXTRA_DEFS=-DDRV_STATE_SUM
mkdir -p build/nds/shots
build/nds/g2 "${ASSETS:-${XDG_DATA_HOME:-$HOME/.local/share}/ship3out/assets}" build/nds/shots 1050 20
```

This exercises the game driver with the desktop renderer, not DS graphics or audio.
For an emulated run with the DS renderer, build the headless emulator with
`src/nds/tools/build-headless.sh`, then run `src/nds/tools/run.sh build/nds/shots 3000`.
The runner needs Python 3 and Pillow. `HEADLESS` and `ROM` override its inputs.
`MELONDS_SD=PATH` attaches a writable test image to headless (use a dedicated
path: melonDS can format the image and copies the ROM into it). Build with
`ENABLE_JIT=ON` and run with `MELONDS_JIT=1` to compare the JIT. For precise
button input set `MELONDS_KEYS=PATH` to a text file with one `frame mask`
pair per line in increasing order. Masks are decimal, held until the next
entry, e.g. `100 2` presses B at frame 100 and `120 0` releases it at 120.

Measurement switches (all off by default):

- `make nds EXTRA_DS_DEFS=-DDS_STATS`: fps and where the time goes, every 25
  race updates and 50 menu frames, on the no$gba debug port.
- `-DDS_MEMORY_STATS`: report allocator live bytes, peak live bytes and arena
  high-water mark by stage, then every 250 fields during racing. Includes
  VRAM copies, CPU reads, texture evictions and peak pinned texture space.
  Each hexadecimal mask covers 32 PS1 pages (64 words by 256 rows, row-major),
  accessed during that interval. Use separately from timing measurements.
  The `arenas` lines give peak game heap occupancy between reports, including
  allocation headers and buffers reserved but never written. The game reserves
  328 KiB for main and 832 KiB for temporary data.
- Add `-DDS_SCRIPTED_INPUT -DDS_NO_PACING -DDRV_HEAP_SWEEP=1` to
  `-DDS_MEMORY_STATS` for three race updates per course, followed by unload
  and a final reload of course 1. Use `-DDRV_HEAP_SWEEP=2` for split screen.
  Look for `heap sweep complete` after 23 loads and the first menu redraw.
- `-DDS3D_TIMING` (game and DS side): finer timing of jobs and packets.
- `-DDS_SCRIPTED_INPUT`, `-DDS_STOP_FIELD=N`: the same presses at the same
  fields, and a held picture at field N, for comparing builds
  (tools/stopat.sh).
- `-DDS_NULL_AUDIO`: no sound.
- headless.cpp runs melonDS without a window; WAV=path records the sound.
  PROFILE=path samples the ARM9 PC once a frame (from PROFILE_FROM); with
  PROFILE_WORD=address (ds_phase's) it also records the frame phase, which
  tools/prof2.py turns into time per phase and function
  (tools/profrun.sh does build, run and report). tools/hotlines.py gives
  the source lines of one function's samples (needs a -g build).
- `-DDS_SCRIPT_RIGHT=N`: with scripted input, also press Right before field
  N, which ends in another track.

## Race logic without a renderer (race 1)

Since the detach-render merge, the race runs without any drawing in a
build with `SHIP_NO_DISPLAY` and `SHIP_NO_SPU`, as `ship3out-sim` does on a
desktop. The DS has no menus in that build, so race 1 is recorded first:

1. Build the normal ROM with `-DDRV_RECORD_RACE` for both the game and the
   driver, and run it to field 3500. It prints race 1's start (`SIMSTART`,
   `SIMSETTINGS`) and every update's race input and clock samples (`SIMIN`).
2. From the repository root run `python3 src/nds/tools/sim_record.py LOG build/nds/sim_record.c`,
   then `make nds SIM=1 -j8` builds `build/nds/wip3ds-sim.nds` to replay them.
   Older logs without the reduced-lag input setting replay with it off.
3. Run `ROM=build/nds/wip3ds-sim.nds src/nds/tools/run.sh build/nds/replay 1500`
   and check `build/nds/replay/log.txt` for `sim done` and matching state sums.

The replay prints the same state sums as `DRV_STATE_SUM` in the normal ROM
(they match at updates 0 to 1500) and the logic time per update: 5.44 ms
per update on the DS (67 MHz, melonDS), against 27.9 ms per update for the
whole update with drawing.

# Ship3out: Recovered Edition

Ship3out is an unofficial reconstruction of **WipEout 3: Special Edition** for modern platforms. It runs game with a choice of Classic PlayStation graphics or high-resolution Remastered visuals.

You must supply your own legally obtained copy of the game. Ship3out includes no original disc data, game assets or game executables.

## Download

Download the [latest Ship3out release](https://codeberg.org/hueponik/ship3out/releases/latest) for your platform.

## Screenshots

### Desktop

<img src="docs/screenshots/comparison-1316.png" width="640" alt="Starting grid in Classic and Remastered, switching every three seconds">

### Android

<img src="docs/screenshots/android.png" width="270" alt="Ship3out on Android in portrait mode with touch controls">

## Features

- **Faithful recreation of the original gameplay** at the PAL simulation rate, verified by comparison with the original game running in an emulator.
- **Classic and Remastered graphics** with instant switching mid-race (F7) and side-by-side comparison on desktop.
- High-resolution widescreen and ultrawide support in Remastered, plus optional extended draw distance in both renderers.
- **Smoother motion and reduced input lag** at the original PAL simulation rate with the Improved preset.
- Adjustable simulation rate up to **8×** for more responsive controls at the cost of original gameplay accuracy.
- **Two-player split-screen** and customizable keyboard and gamepad controls.
- **Race recordings and replays** with a director camera and optional HUD.
- Original CD soundtrack and custom music from your own collection.
- Memory card compatibility with PlayStation, MiSTer and emulators.
- Direct play from CUE/BIN and CHD disc images, optional local extraction and ZIP import.
- Updated native game menu
- Builds for Linux, Windows, macOS, Switch, Android and web browsers.

## Game requirements

Ship3out requires the **European (PAL) PlayStation release of WipEout 3: Special Edition** (`SCES-02845`). The original 1999 release and other regional versions are not supported at the moment.

The disc image can be a CHD or a CUE with one or more BIN files. All BIN files must be in the same folder as the CUE, with filenames that match the CUE sheet.

## Getting started

Run the game by launching its executable.
Select a CUE or CHD file. You can use one of two modes: "Extract and play" and "Play from image". You can switch the modes later in options.
You can also select a ZIP containing one CHD or one CUE alongside all its BIN files. ZIPs are unpacked for import only; the game keeps the extracted assets, not a link to the ZIP. On Android, selecting a ZIP needs no folder permission. Add Music also accepts a ZIP and copies its supported tracks with their folder structure.

## Renderers

**Classic** reproduces the original PlayStation look. **Remastered** supports widescreen and ultrawide displays. Both renderers offer higher internal resolutions, extended draw distance and unlocked FPS.

Choose a renderer in **Video Options** or press **F7** to switch without leaving the race.

## Controls

The table shows Player 1's defaults. Player 2 uses the numeric keypad. Controls and hotkeys can be remapped in **Options → Control Setup**.

| Action | Keyboard | Gamepad |
|---|---|---|
| Steer | Left / Right | D-pad or left stick |
| Pitch | Up / Down | D-pad or left stick |
| Accelerate | Z | A / Cross |
| Fire | X | B / Circle |
| Change view | S | Y / Triangle |
| Drop | A | X / Square |
| Left / right airbrake | Left / Right Shift | Left / right trigger |
| Hyperthrust | W | Right shoulder |
| Rear view | Q | Left shoulder |
| Start (pauses the race) | Enter | Start |

## Two-player Mode

Choose **Two Player Game** on the main menu, or press R1 (W on keyboard by default).
Choose **Single Player** or press L1 (Q) to switch back.

## Hotkeys

These are defaults that can be remapped:

- **P**: pause (toggle). **N**: advance one frame while paused; hold to repeat.
- **Space**: turbo, as fast as the host allows (toggle). **Tab**: fast-forward while held.
- **F4**: cycle the Remastered renderer's Downsample To setting.
- **F5 / F6**: decrease / increase the current renderer's internal resolution.
- **F7**: switch between Classic and Remastered with their last settings. The arrow shows the pending renderer. Press again to cancel. If paused, resume to finish the switch.
- **F8**: toggle the director camera.
- **F9**: toggle the race HUD.
- **F1**: cycle the frame overlay (off, FPS, graph, detailed). FPS includes interpolated pictures but not repeated frames.
- **F11**: fullscreen.
- **F12**: save a screenshot to `screenshots/`.

### Race practice

Enable **Misc Setup → Rewind** (or `--rewind on`) to use these controls.
The default is off. Watching and seeking recordings works either way.
Turning it on or saving a slot does not invalidate a race. Going back,
loading a slot or changing the simulation rate mid-race makes it practice.

- **F2** saves the current race. **F3** loads it here or from the front end.
  **F10** cycles three slots. Saves in `states/` are playable native race
  recordings. Loading uses a recent checkpoint when possible. Otherwise
  it replays inputs from the grid without displaying intermediate frames.
- **R** rewinds up to 30 seconds. Hold **Left Shift** with it to rewind faster.
  Release to drive again. When paused with **P**, use `[` / `]` to step
  back or advance one simulation sample. Hold either to repeat. The arrow
  keys still steer. Saved custom bindings take precedence over defaults.
- **Backslash** cycles Stock PAL, 2×, 4× and 8× for this race.
  The current PAL update finishes at its original rate.

These controls apply to live, single-view native races, not comparison
panes or verified playback. Rewinding discards the abandoned part of the
recording. Practice runs cannot save progress or records to the memory card.
During `--record` session capture, slots are temporary bookmarks within
recent history. Set `SHIP3OUT_NO_REWIND=1` to disable the history buffer
and practice controls without changing automatic recording preferences.

### Watching a race recording

Choose **Replay** in the race results or open a race in **Play Recording**.
Move the mouse to show the player. **Esc** or **Start** returns to the
results or recording list. Replay works even with recording saves off.
Click play/pause, step either way, or hold rewind or fast-forward. Drag
the progress bar and release to seek. The counter shows recorded inputs,
not video frames. A jump outside recent history runs the missing inputs
without presenting intermediate frames. Seeking never edits the recording.

On Android and web, tap the picture to reveal the controls. Tap a button,
hold a step or shuttle button to repeat, or drag the timeline and lift to
seek. Tap **Exit** to return to the recording list or race results.

On a gamepad, use **D-pad Left/Right** to select a control and **Cross/A**
to activate it. Hold for rewind, fast-forward or repeated steps. **Up**
previews the timeline: move left or right, then press **Cross/A** to seek
or **Down** to cancel. **Cross/A** starts on play/pause.
The keyboard uses your menu bindings: **arrow keys** navigate, **Z** or
**Enter** confirms, **S** switches camera and **A** or **Delete** toggles the HUD.

The camera and HUD buttons also work with **F8** and **F9**. **P**, `[` / `]`,
**R** and **Tab** work during playback. The player is also available for
single-view `--replay` of a race file without picture checks (use `--no-verify`
for checked files), not session or legacy tapes.

## Command line

Run `ship3out --help` for common options, `ship3out --help graphics` for
one topic or `ship3out --help-all` for the full list.

```sh
ship3out --disc-image game.chd --preset improved -f
ship3out --renderer classic --c-resolution 4x --draw-distance full
ship3out --renderer remastered --resolution 4x --downsample 2x --draw-distance full
ship3out --preset classic --fps 120 --sim-rate stock -w --window-scale 2
ship3out --sim-rate 4x --record session.dmo
ship3out --replay session.dmo --list-races
ship3out --replay session.dmo --replay-race 1 --replay-settings --director-camera on --hud off
```

Launch options are temporary. In-game edits are saved, including every setting in a preset you select from Video Options.

`--record FILE` saves a native solo session on normal exit. Each completed
race is also indexed inside the file, starting at 1. Use `--replay-race N`
to open it directly with the player, skipping menus and earlier races.
Older sessions without an index still play from the beginning. Full-session
capture keeps the original in-game replay controls for exact playback.
Choose the simulation rate before recording: the rate and preset lock during recording,
and playback uses the recorded simulation rate. With `--view c --fps pal`,
Classic shows the original PAL pictures even for an 8× recording. For Stock PAL input that works in any
view, use `--record-legacy FILE`. For individual races, `--recording ask|auto|off`
controls saving and `--recordings-dir DIR` chooses the folder.

`--replay FILE` uses your configured video, simulation rate and input lag,
including command-line overrides. It checks recorded pictures and exits after playback.
Native recordings count input requests, not elapsed time: changing the rate
can change the driving line and race duration. Use `--replay-settings` with
`--replay FILE` to restore recorded game timing and the initial video profile.
You can still override the viewer separately. Both modes keep recorded controls,
seeds and starting state. Legacy field recordings stay on Stock PAL.
Explicit recording and replay hide the song-title popup so a different
playlist won't change picture checks. Music still plays. Automatic race
recording leaves the popup visible during live play.

`--director-camera on|off` and `--hud on|off` set the starting camera and
HUD (defaults: off and on) for all views. During a race, F8 switches the
camera and F9 toggles the HUD across all panes. Emulator comparisons use
the original trackside camera for the PAL pictures; only Remastered
adjusts the shot to avoid walls. If changing the picture,
use `--no-verify` to skip picture checks, not input completion.

See [comparisons and captures](BUILDING.md#comparisons-and-captures).

## Settings and files

Left-click a menu item to select it or advance its value. Right-click a value to step back. Use the mouse wheel to scroll long lists. Keyboard or gamepad input hides the cursor until you use the mouse again.

### Language

Choose **Русский** on the startup screen for Russian. In the native game, open **Options → Game Setup → Language** from the main menu or while paused. Left and right cycle through the languages; confirm or tap to advance. Changes take effect immediately and are saved for future launches.

On PSX, use **Options → Game Setup → Language**. Left and right change the language immediately. Use **Options → Load / Save → Save** to keep it on the memory card in slot 1. The next launch skips language selection. Older saves still load and let you choose at startup.

Use `--language ru` to start in Russian or `--language ask` to choose again. In the config file, the equivalent values are `language = 6` and `language = ask`.

### Video

In **Video Options**, use **Preset** to change the picture and race timing together. **Classic** uses the original PAL timing and input lag. **Improved** keeps Stock PAL simulation but smooths the picture and reduces input lag. **Modern** adds high-resolution widescreen graphics while keeping the original draw distance. **Remastered** extends the draw distance to full. Both use Stock PAL and reduced input lag. **Ridiculous** requests maximum resolution, uncapped FPS and 8× simulation.

In Classic, **Resolution** ranges from **1×** (native) to **16×** the game's original width and height. Higher settings sharpen edges but keep the original vertex jitter and texture warping. Classic renders on the CPU, so high multipliers can be slow.

**Simulation Rate** controls how often the game updates the race, independently of how often it draws a frame. For smoother graphics with the original physics, we recommend keeping **Stock PAL** and raising **FPS Limit**.

<details>
<summary>Simulation rates explained: Stock PAL (1×) and 2×–8×</summary>

The original PlayStation game updates the race every 40 ms. Higher rates divide that interval into smaller physics steps **without speeding up the game**.

| Simulation rate | Physics updates per second | Time per step |
|---|---:|---:|
| Stock PAL (1×) | 25 | 40 ms |
| 2× | 50 | 20 ms |
| 4× | 100 | 10 ms |
| 8× | 200 | 5 ms |

**Stock PAL is the only 1× setting.** Older 1× settings now select Stock PAL. **Original** input lag keeps the original controller polling and stick filtering. **Reduced** uses the latest controller sample at each race update, so steering can respond sooner without changing the physics rate. Existing recordings retain their original input timing.

**What changes at 2×–8×?** With Reduced input lag, the ship can respond to steering, throttle and airbrakes between PAL updates. The game also checks for wall and ship collisions more often, updates AI steering more frequently and measures lap crossings more precisely. At 8×, a steering correction can take effect just 5 ms after the previous physics step.

**Does it still handle like the original?** Ship3out adjusts acceleration, drag, turning, airbrakes and hover forces to preserve the original handling over each 40 ms interval. Boost pads grant thrust according to time spent on the pad. Collision cooldowns prevent a single sustained impact from delivering a fresh hit every 5 ms.

The aim is to preserve how the game responds to a hit, not to guarantee that the same hit happens. You may steer clear of a wall you would have clipped at PAL, or a missile may catch you between PAL updates. AI racers can take different lines, too. These differences can change the outcome of a race.

Rates above 1× are experimental. If something feels wrong, please [report it](https://codeberg.org/hueponik/ship3out/issues) and include the simulation rate and input lag setting.

</details>

Each renderer remembers its own settings. Adjusting a preset switches the label to **Custom**; select Custom again to recall your last tweaks for that renderer. The display adapter, window mode, window scale and split-screen layout are shared and don't affect the preset.

### Other settings

- **Audio Setup**: music and sound effects volume, sound output, track selection and [custom music](#custom-music).
- **Control Setup**: keyboard and gamepad bindings for each player, hotkeys, menu controls and, on supported devices, touch steering, trigger feedback and rumble.
- **Game Setup**: default camera view, opponents, weapons, checkpoints, flipped tracks and player names.
- **Misc Setup**: race records, loading and saving, the performance overlay, automatic race recordings and skipping the intro.

### Files and memory cards

- Config: Linux `$XDG_CONFIG_HOME/ship3out` or `~/.config/ship3out`; macOS `~/Library/Application Support/ship3out`; Windows `%APPDATA%\ship3out`.
- Data: Linux `$XDG_DATA_HOME/ship3out` or `~/.local/share/ship3out`; macOS `~/Library/Application Support/ship3out`; Windows `%LOCALAPPDATA%\ship3out`; Switch `sdmc:/switch/ship3out/`; Android app internal storage.
- Under the data folder: `assets/`, `memcard/` (`card1.mcd`, `card2.mcd`), `timetrials/`, `screenshots/`, `recordings/`, `states/`.

Memory cards use one raw 128 KiB Playstation image per slot. DuckStation `.mcd` and RetroArch Beetle PSX/Beetle PSX HW `.srm` (Libretro) and `.mcr` (Mednafen) use the same card data.
Copy them to the corresponding `memcard/card1.mcd` or `memcard/card2.mcd` path on desktop with the game closed.
To use a Ship3out card in an emulator/MiSTer/real hardware, copy or export it and rename it to the filename the emulator expects. Back up existing cards before replacing them.

## Custom music

Open **Options → Audio Setup → Add Music** and choose a folder.

**Copy** puts
the folder and its supported tracks under `music/`, keeping subfolders.
**Play from location** remembers the folder and reads tracks there without
copying them. You can add multiple folders; the game remembers your last choice.
To discover new tracks or update a copy, add the same source folder
again. Extracted soundtracks live in `music/original/`.

The music selectors list tracks alphabetically by folder path, then by filename,
including nested folders. Left/right moves one track; L1/R1 (Q/W or Page Up/Page Down on keyboard)
jumps to the previous or next folder, shown by its last folder name.
The music selectors use title and artist tags when available. If a track has no title tag, its filename without the extension serves as the title.

Default desktop builds support FLAC and WAV, plus MP3, Ogg Vorbis, Opus and AIFF when built with libsndfile.
Browser builds also support AAC/M4A, ALAC, WMA and WebM audio. Builds without optional codecs support WAV only. See [build options](BUILDING.md#targets).

## Building

Build instructions are in [BUILDING.md](BUILDING.md).

## Legal

Ship3out is an independent, unofficial project. It is not affiliated with or endorsed by the original game's developers, publishers or rights holders.

The [ship3out License](LICENSE) permits noncommercial use and prohibits fundraising. It grants no rights to third-party game code or assets.

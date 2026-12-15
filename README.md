# Ship3out: Recovered Edition

Ship3out runs a racing game from a disc you own. It uses reconstructed game code and lets you choose between Classic and Remastered graphics.

You must supply your own legally obtained copy of the game. Ship3out distributes no disc data, assets, or game executables.

## Features

 - Cross-platform - Linux, Windows, macOS, Android, Switch versions are compiled (although only Linux is thoroughly tested)
 - Classic and Remastered renderers
 - Parity with the original - at original PAL rate, the behavior is very close to the original (verified against GooseStation core)
 - Configurable simulation rate - simulate the world at a higher rate. Better latency and precision, at the cost of no longer matching the original
 - Support for various controllers, with flexible mapping of game actions and hotkeys
 - Portable saves (memcard images)
 - Race recordings and replays
 - Ability to add your own music

## Getting started

Run the game by launching its executable.
Select a CUE or CHD file. You can use one of two modes: "Extract and play" and "Play from image". You can switch the modes later in options.
You can also select a ZIP containing one CHD or one CUE alongside all its BIN files. ZIPs are unpacked for import only; the game keeps the extracted assets, not a link to the ZIP. On Android, selecting a ZIP needs no folder permission. Add Music also accepts a ZIP and copies its supported tracks with their folder structure.

## Renderers

**Classic** reproduces the original PlayStation look. **Remastered** supports higher resolutions and ultrawide displays. Both renderers offer extended draw distance.

Choose a renderer in **Video Options** or press **F7** to switch without leaving the race.

## Controls

Player 1 defaults. Remap controls and hotkeys in options->control setup.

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
- **F5 / F6**: decrease / increase Remastered rendering resolution.
- **F7**: switch between Classic and Remastered with their last settings.
- **F8**: toggle the director camera.
- **F9**: toggle the race HUD.
- **F1**: cycle the frame overlay (off, FPS, graph, detailed). FPS includes interpolated pictures but not repeated frames.
- **F11**: fullscreen.
- **F12**: save a screenshot to `screenshots/`.

## Command line

Run `ship3out --help` for common options, `ship3out --help graphics` for
one topic or `ship3out --help-all` for the full list.

```sh
ship3out --disc-image game.chd --preset improved -f
ship3out --renderer classic --draw-distance full
ship3out --renderer remastered --resolution 4x --downsample 2x --draw-distance full
ship3out --preset classic --fps 120 --sim-rate stock -w --window-scale 2
ship3out --sim-rate 4x --record race.dmo
ship3out --replay race.dmo --director-camera on --hud off --no-verify
```

Launch options are temporary. In-game edits are saved, including every setting
in a preset you select from Video Options. Warnings and errors go to stderr.

`--renderer classic|remastered` recalls that renderer's settings. `--preset`
applies a Video Options preset first, then individual overrides. Use `-f`
(`--fullscreen`) or `-w` (`--windowed`) to choose the window mode.

`--record FILE` saves a native solo session on normal exit. Choose the
simulation rate before recording: the rate and preset lock during recording,
and playback uses the recorded simulation rate. With `--view c --fps pal`,
Classic shows the original PAL pictures even for an 8× recording. For Stock PAL input that works in any
view, use `--record-legacy FILE`. For individual races, `--recording ask|auto|off`
controls saving and `--recordings-dir DIR` chooses the folder.

`--replay FILE` checks recorded pictures and exits after playback. In a single
game view, `--director-camera on|off` and `--hud on|off` set the starting
camera and HUD (defaults: off and on). F8 and F9 still work. If changing the
picture, use `--no-verify` to skip picture checks, not input completion.

See [comparisons and captures](BUILDING.md#comparisons-and-captures).

## Settings and files

The config file is `ship3out.cfg`; its `assets` key sets the default assets folder.
Use `--print-config` to inspect settings and paths without launching the game.
`--no-save` prevents settings writes, `--no-config` starts from defaults without
saving, and `--config FILE` requires an existing file and reads it without saving.

Desktop sessions can run side by side, with one instance per data directory.
Opening the same directory again focuses its window. Headless runs and imports
report a busy directory instead.

- `--data-dir ./lab` keeps a separate profile, including `./lab/ship3out.cfg`,
  assets, memory cards, time trials, recordings and screenshots. Import a disc
  there or pass an existing extracted game folder as `ASSETS`.
- `--isolated` uses installed assets and temporary data removed on exit.
- `--isolated --data-dir ./lab` keeps the data in `./lab` but starts from
  defaults without reading or writing its settings. If `./lab/assets` is
  absent, the installed game is used read-only.

Neither option changes your normal settings. Both skip startup update checks.

In **Video Options**, use **Preset** to change the picture and race timing together. **Classic** uses the original PAL timing and input lag. **Improved** keeps stock PAL simulation but smooths the picture and reduces input lag. **Modern** switches to high resolution with original draw distance and detached 1× timing. **Remastered** uses full draw distance and stock PAL simulation with reduced input lag. **Ridiculous** requests maximum resolution, uncapped FPS and 8× simulation.

In **Video Options → Draw Distance**, choose **Original** for the original visibility limits or **Full** to see farther without changing the simulation. In Classic and Remastered, Full also extends fountain spray, chimney smoke, wreck effects, pit-lane sparks and ship collision sparks. Switching to Full mid-race shows new emissions, not particles from before the switch. Classic and Improved default to Original. For demo playback, use `--draw-distance original` or `--draw-distance full`.

**Simulation Rate** changes how the race feels, not just how often frames are drawn. For smoother motion without changing the original simulation, keep Stock PAL and raise **FPS Limit**. Named recordings lock the simulation rate and preset.

Each renderer remembers its own settings. Adjusting a preset switches the label to **Custom**; select Custom again to recall your last tweaks for that renderer. The display adapter, window mode, window scale and split-screen layout are shared and don't affect the preset.

- Config: Linux `$XDG_CONFIG_HOME/ship3out` or `~/.config/ship3out`; macOS `~/Library/Application Support/ship3out`; Windows `%APPDATA%\ship3out`.
- Data: Linux `$XDG_DATA_HOME/ship3out` or `~/.local/share/ship3out`; macOS `~/Library/Application Support/ship3out`; Windows `%LOCALAPPDATA%\ship3out`; Switch `sdmc:/switch/ship3out/`; Android app internal storage.
- Under the data folder: `assets/`, `memcard/` (`card1.mcd`, `card2.mcd`), `timetrials/`, `screenshots/`, `recordings/`.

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

## Building

Build instructions are in [BUILDING.md](BUILDING.md).

## Legal

The [ship3out License](LICENSE) permits noncommercial use and prohibits fundraising. It grants no rights to third-party game code or assets.

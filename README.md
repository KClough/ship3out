# Ship3out: Recovered Edition

Ship3out runs a racing game from a disc you own. Its game code is a reconstruction of the original, shown in its classic look or through a remastered renderer.

You must supply your own legally obtained copy of the game. Ship3out distributes no disc data, assets, or game executables.

## Features

 - Cross-platform - Linux, Windows, macOS, Android, Switch versions are compiled (although only Linux is thoroughly tested)
 - Original and Remastered renderers - classic Playstation look vs modern hi-res with ultra-wide support and no draw distance limit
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

## Views

- **Remastered (R)**: the game code drawn by a modern renderer. Default.
- **Original (M)**: the original look, circa 1999.
- **Emulator (E)**: the original, run by a GooseStation libretro core you supply (`--core FILE`) with your BIOS (`--bios`). This has only been tested on Linux, and mainly used for development.

You can view them side by side, e.g. `--view m,r` shows M and R.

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
- **F4**: cycle remastered box rendering.
- **F5 / F6**: decrease / increase remastered rendering resolution.
- **F7**: switch between original and remastered.
- **F8**: switch replay camera.
- **F9**: toggle race HUD.
- **F1**: cycle the frame overlay (off, FPS, graph, detailed).
- **F11**: fullscreen.
- **F12**: save a screenshot to `screenshots/`.

## Settings and files

The config file is `ship3out.cfg`; its `assets` key sets the default assets folder.

Classic and Remastered remember their own simulation rate, FPS cap, and colour setting. Classic defaults to stock PAL. To keep the original draw distance and track detail at a higher frame rate, select Classic, then set the FPS cap to 80 or Uncapped. Turn VSync off to run above the display rate.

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

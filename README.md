# Ship3out: Recovered Edition

Ship3out runs a racing game from a disc you own. Its game code is a reconstruction of the original, shown in its classic look or through a remastered renderer.

You must supply your own legally obtained copy of the game. Ship3out distributes no disc data, assets, or game executables.

## Getting started

Run the game by launching its executable.
On desktop, launching it again requests focus for the existing window instead of opening another copy. On Wayland, use the desktop launcher so the compositor can authorize the focus change.
Select a CUE or CHD file. You can use one of two modes: "Extract and play" and "Play from image". You can switch the modes later in options.
Extraction writes `manifest.txt`, `files/`, and `music/original/` directly into the assets folder.

## Custom music

Open **Options → Audio Setup → Add Music** and choose a folder. Desktop and
Switch builds browse folders in the game menu; Android and browser builds use
the system folder picker.

**Copy** puts
the folder and its supported tracks under `music/`, keeping subfolders.
**Play from location** remembers the folder and reads tracks there without
copying them. You can add multiple folders; the game remembers your last choice.
To discover new tracks or update a copy, add the same source folder
again. Extracted soundtracks live in `music/original/`.

The music selectors list tracks alphabetically by folder path, then by filename,
including nested folders. Left/right moves one track; L1/R1 (Q/W or Page Up/Page Down on keyboard)
jumps to the previous or next folder, shown by its last folder name. Title and artist tags
are used when present; otherwise the title comes from the filename without its extension.

Default desktop builds support FLAC and WAV, plus MP3, Ogg Vorbis/Opus and
AIFF when built with libsndfile. Browser builds also support AAC/M4A, ALAC,
WMA, and WebM audio. See [build options](BUILDING.md#targets).
Browsers that cannot keep access to folders offer **Copy** only. If a browser
forgets access to a linked folder, use **Restore access** in Add Music.
Replacing the disc does not remove your added music. WAV-only builds accept WAV files only.

## Views

- **Remastered (R)**: the game code drawn by a modern renderer. Default.
- **Original (M)**: the original look, circa 1999.
- **Emulator (E)**: the original, run by a GooseStation libretro core you supply (`--core FILE`) with your BIOS (`--bios`). This has only been tested on Linux, and mainly used for development

You can view them side by side, i.e. `--view m,r` shows M and R.

At **4:3**, both renderers use the original race framing. In **Auto**, Original
(M) stays 4:3 while Remastered (R) follows the window. At **16:9**, M stretches
the original picture and enables the game's widescreen race camera; R widens
its field of view without using that camera. R's **Draw Distance** can use the
game's track visibility (**Original**) or draw the full track (**Full**).

## Controls

Player 1 defaults. Player 2's keys are on the keypad. Remap controls and hotkeys in options->control setup.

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

## Two player Mode
Choose **Two Player Game** on the main menu, or press R1 (W on keyboard by default).
Choose **Single Player** or press L1(Q) to switch back.

## Hotkeys

These are defaults that can be remapped

- **P**: pause (toggle). **N**: advance one frame while paused; hold to repeat.
- **Space**: turbo, as fast as the host allows (toggle). **Tab**: fast-forward while held.
- **F7**: switch between original and remastered.
- **F8**: switch replay camera. **F9**: toggle race HUD.
- **F1**: cycle the frame overlay (off, FPS, graph, detailed). 
- **F11**: fullscreen. 
- **F12**: save a screenshot to `screenshots/`.

When you watch a recording, **West** hides or shows the race HUD. **North** switches between the recorded player's view and the circuit's replay cameras. **Start** or **Esc** returns to Recordings. Recorded pauses fast-forward; **P** still pauses playback.

After a post-race replay, choose **Watch Replay Again**, **Save Replay**, or **Continue**. If auto-record already saved the race to Recordings, the menu shows **Replay Saved** instead of offering a second save.

## Settings and files

The config file is `ship3out.cfg`; its `assets` key sets the default assets folder.

- Config: Linux `$XDG_CONFIG_HOME/ship3out` or `~/.config/ship3out`; macOS `~/Library/Application Support/ship3out`; Windows `%APPDATA%\ship3out`.
- Data: Linux `$XDG_DATA_HOME/ship3out` or `~/.local/share/ship3out`; macOS `~/Library/Application Support/ship3out`; Windows `%LOCALAPPDATA%\ship3out`; Switch `sdmc:/switch/ship3out/`; Android app internal storage.
- Under the data folder: `assets/`, `memcard/` (`card1.mcd`, `card2.mcd`), `timetrials/`, `screenshots/`, `recordings/`.

Memory cards use one raw 128 KiB PlayStation image per slot. DuckStation `.mcd` and RetroArch Beetle PSX/Beetle PSX HW `.srm` (Libretro) and `.mcr` (Mednafen) use the same card data. 
Copy them to the corresponding `memcard/card1.mcd` or `memcard/card2.mcd` path on desktop with the game closed.
To use a Ship3out card in an emulator/mister/real hardware, copy or export it and rename it to the filename the emulator expects. Back up existing cards before replacing them.

## Building

Build instructions are in [BUILDING.md](BUILDING.md).

## Legal

The [ship3out License](LICENSE) permits noncommercial use and prohibits fundraising. It grants no rights to third-party game code or assets.

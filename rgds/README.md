# Ship3out on the RG DS Plus

<p>
  <img src="https://img.shields.io/badge/tested%20on-RG%20DS%20Plus%20only-ffce5f?labelColor=1f3b47" alt="Tested only on the Anbernic RG DS Plus">
  <a href="https://github.com/Bananalinux/BananaLinux"><img src="https://img.shields.io/badge/BananaOS-tested%20on%200.8-ffce5f?labelColor=1f3b47" alt="Tested on BananaOS 0.8"></a>
  <a href="https://github.com/KClough/ship3out/releases/tag/rgds-v0.2.0"><img src="https://img.shields.io/badge/download-rgds--v0.2.0-ffce5f?labelColor=1f3b47" alt="Download RG DS Plus v0.2.0"></a>
  <a href="https://github.com/KClough/ship3out/releases/tag/rgds-v0.2.0"><img src="https://img.shields.io/github/downloads/KClough/ship3out/rgds-v0.2.0/total?label=downloads&labelColor=1f3b47&color=ffce5f" alt="Downloads of the RG DS Plus release"></a>
  <img src="https://img.shields.io/badge/status-work%20in%20progress-ffce5f?labelColor=1f3b47" alt="Work in progress">
  <a href="../LICENSE"><img src="https://img.shields.io/badge/license-ship3out-ffce5f?labelColor=1f3b47" alt="License: ship3out license"></a>
</p>

A build of ship3out for the Anbernic RG DS Plus running [BananaOS](https://github.com/Bananalinux/BananaLinux), as a
Ports entry. It draws the Remastered renderer at the top screen's full 1024x768 and aims for 30 frames a second. Ship3out
is [hueponik's work](https://codeberg.org/hueponik/ship3out), and this branch is under the same [license](../LICENSE).
Other systems and handhelds are untested.

**No game data is included.** You need your own European disc of WipEout 3: Special Edition.

## Download

Get `ship3out-rgds-v0.2.0.zip` from the [RG DS Plus release](https://github.com/KClough/ship3out/releases/tag/rgds-v0.2.0) and unzip it into the top folder of the SD card that holds BananaOS (the one with the `roms` folder in it). Then put your disc image in `roms/ports/ship3out/disc/`, and restart the handheld if the game is not in Ports. To build it yourself instead, see below.

## Build and install

You need Docker. It has only been built on a Mac.

```sh
git clone -b rgds https://github.com/KClough/ship3out.git
cd ship3out
rgds/build.sh
```

It writes `rgds/out/ports/` and the release zip. Copy what is in `rgds/out/ports/` to `roms/ports/` on the card. Your disc
image (CUE and BIN, or CHD) goes in `roms/ports/ship3out/disc/`; without one the game says so on the screen. If the game
is not in Ports, restart the handheld. Your settings are in `ship3out/config/`, made from `ship3out/defaults/` the first
time; keep `config/` and `data/` when updating.

## What changed

- **Remastered runs on OpenGL ES 2.0**, a backend that is now part of ship3out, with BananaOS's own graphics
  driver. The earlier build used Vulkan and had to ship its own driver.
- **A 30 fps limit**, which shows each picture for exactly two screen refreshes.
- **Saving replays works on exFAT cards.** They have no hard links, so the file is renamed into place instead, and never
  over an existing one.
- **Classic with straighter, filtered textures** (`SHIP3OUT_CLASSIC_PLUS`): 1 corrects perspective, 2 filters, 3 does
  both. The file `original-plus` sets it.
- **A rumble setting for each player**, which has since been merged into ship3out.
- **The music on the bottom screen**, laid out like the 3DS version: track number, time, song and artist, and PREV /
  RANDOM / NEXT buttons you tap. Tapping RANDOM switches it to REPEAT. A pick or REPEAT lasts one race (a restart keeps
  it), and every race otherwise starts on a random song different from the last. The song pop-ups at the start of a race
  and in the pause menu are gone, since the bottom screen shows the song. The page is drawn by the CPU and only sent to
  the screen when it changes (`src/rgds_panel.c`, built with `-DSHIP_MUSIC_PANEL`). An empty file `single-screen` in
  `ship3out/` turns the bottom screen off.

## Speed

Measured with the game's frame log at 1024x768 with the 30 fps limit and the music page on: one race on each of the 16
tracks, slowest class, twelve ships, steered by the game's autopilot. Every track held 30 frames a second, and the worst
single second while driving was 29.1. The first picture of a race takes 0.12 to 0.2 seconds, and the last second at the
finish dropped to 28.1 on Sampa Run and 27.2 on Gare d'Europa. On P-Mar Project, Manor Top and Phenitia Park the autopilot
got stuck in its second lap, so those numbers cover about one lap. Faster classes and two players have not been measured.

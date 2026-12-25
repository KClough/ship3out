# Ship3out on the RG DS Plus

<p>
  <img src="https://img.shields.io/badge/tested%20on-RG%20DS%20Plus%20only-ffce5f?labelColor=1f3b47" alt="Tested only on the Anbernic RG DS Plus">
  <a href="https://github.com/Bananalinux/BananaLinux"><img src="https://img.shields.io/badge/BananaOS-tested%20on%200.8-ffce5f?labelColor=1f3b47" alt="Tested on BananaOS 0.8"></a>
  <a href="https://github.com/KClough/ship3out/releases/tag/rgds-v0.1.0"><img src="https://img.shields.io/badge/download-rgds--v0.1.0-ffce5f?labelColor=1f3b47" alt="Download RG DS Plus v0.1.0"></a>
  <a href="https://github.com/KClough/ship3out/releases/tag/rgds-v0.1.0"><img src="https://img.shields.io/github/downloads/KClough/ship3out/rgds-v0.1.0/total?label=downloads&labelColor=1f3b47&color=ffce5f" alt="Downloads of the RG DS Plus release"></a>
  <img src="https://img.shields.io/badge/status-work%20in%20progress-ffce5f?labelColor=1f3b47" alt="Work in progress">
  <a href="../LICENSE"><img src="https://img.shields.io/badge/license-ship3out-ffce5f?labelColor=1f3b47" alt="License: ship3out license"></a>
</p>

A build of ship3out for the Anbernic RG DS Plus running [BananaOS](https://github.com/Bananalinux/BananaLinux), as a
Ports entry. It draws the Remastered renderer at the top screen's full 1024x768 and aims for 30 frames a second. Ship3out
is [hueponik's work](https://codeberg.org/hueponik/ship3out), and this branch is under the same [license](../LICENSE).
Other systems and handhelds are untested.

**No game data is included.** You need your own European disc of WipEout 3: Special Edition.

## Download

Get `ship3out-rgds-v0.1.0.zip` from the [RG DS Plus release](https://github.com/KClough/ship3out/releases/tag/rgds-v0.1.0) and unzip it into the top folder of the SD card that holds BananaOS (the one with the `roms` folder in it). Then put your disc image in `roms/ports/ship3out/disc/`, and restart the handheld if the game is not in Ports. To build it yourself instead, see below.

## Build and install

You need Docker. It has only been built on a Mac.

```sh
git clone -b rgds https://github.com/KClough/ship3out.git
cd ship3out
rgds/build-mesa.sh    # once: the graphics driver
rgds/build.sh
```

Put your disc image (CUE and BIN, or CHD) in `rgds/out/ports/ship3out/disc/`, then copy what is in `rgds/out/ports/` to
`roms/ports/` on the card. If the game is not in Ports, restart the handheld. When updating, keep the handheld's
`ship3out/config/` and `ship3out/data/`: they hold your settings and saves.

Without the file `ship3out/vulkan` the game uses the Classic renderer.

## What changed

- **Remastered is cheaper to draw.** A lens flare's visibility is worked out once per corner, not once per pixel, and
  untextured see-through faces are skipped in the pass that draws solid ones. On the slowest frame of a demo lap that
  took the GPU from 52.5 to 35.3 ms, with an identical picture.
- **A 30 fps limit**, which shows each picture for exactly two screen refreshes.
- **A spare screen buffer** (`SHIP3OUT_SWAP_IMAGES`, in `sdl3-rgds.patch`), so a late frame doesn't hold up the next.
- **Its own graphics driver.** Remastered needs Vulkan, so the build ships Mesa's PanVK. Mesa marks it as unofficial on
  this chip.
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

Measured with the game's frame log over full demo laps on the handheld: races average 27.5 frames a second against the
30 limit. The typical picture takes just over two screen refreshes, and about one in four takes more than 40 ms; the
close-up trackside camera is where it drops furthest (23 to 28). The music screen makes no measurable difference (the
same numbers over two runs with it and two without). The GPU is the limit: the track, the 3D models and the
see-through effects take most of each frame. Not every track, mode or championship has been tried.

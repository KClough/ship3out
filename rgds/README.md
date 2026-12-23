# Ship3out on the RG DS Plus

A build of ship3out for the Anbernic RG DS Plus running [BananaOS](https://github.com/Bananalinux/BananaLinux), as a
Ports entry. It draws the Remastered renderer at the top screen's full 1024x768 and aims for 30 frames a second. Ship3out
is [hueponik's work](https://codeberg.org/hueponik/ship3out), and this branch is under the same [license](../LICENSE).
Other systems and handhelds are untested.

**No game data is included.** You need your own European disc of WipEout 3: Special Edition.

## Build and install

You need Docker. It has only been built on a Mac.

```sh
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

## Speed

A demo lap held 30 frames a second on the handheld, except in the close-up trackside camera, which dropped to between 23
and 28. Not every track, mode or championship has been tried.

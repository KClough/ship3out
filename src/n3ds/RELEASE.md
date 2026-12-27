WipEout 3: Special Edition on the New Nintendo 3DS, with stereoscopic 3D: a native port of [ship3out](https://codeberg.org/hueponik/ship3out) with a citro3d renderer. A work in progress, not played from start to finish. **No game data is included.**

You need a New 3DS, New 3DS XL or New 2DS XL with custom firmware and the Homebrew Launcher, `/3ds/dspfirm.cdc` for sound (dumped with DSP1), and your own disc image of the European Special Edition (SCES-02845) as CUE/BIN. CHD images do not open on the console; `chdman extractcd` converts one. The original 3DS / 2DS has not been tested.

There are two versions of the same game; pick one:
- `ship3out.cia` puts it on the HOME menu: install it with FBI
- `ship3out.3dsx` starts from the Homebrew Launcher: copy it to `/3ds/ship3out/`

Both need these in `/3ds/ship3out/` on the SD card:
- the CUE and its BIN file or files
- `disc.txt`, one line with the full path to the CUE, such as `sdmc:/3ds/ship3out/wipeout3se.cue`
- optional but recommended: the converted movies in `/3ds/ship3out/movies/`. The console can't decode the disc's own movies at full speed; the [README](https://github.com/KClough/ship3out/blob/n3ds/src/n3ds/README.md#the-movies) shows how to convert them once from your disc image (Python 3, ffmpeg and devkitPro's tex3ds). Without them the movies still play, but slowly.

What's in it:
- Races fill the whole top screen, with a depth buffer and the 3D slider; with the slider off, the picture is 800 pixels wide
- The game runs at its original PAL speed with in-between pictures, up to 30 a second. The longest measured race in 3D on a New 3DS XL averaged about 29; busy places dipped to about 25
- Menus and movies are the original 4:3 ones
- The bottom screen shows the music: tap for the previous or next track, or to repeat one

New in v0.1.1: the CIA. The game itself has not changed.

Controls, settings (`tune.txt`) and how it works are in the [README](https://github.com/KClough/ship3out/blob/n3ds/src/n3ds/README.md). The speed figures come from an earlier build of this code on the developer's New 3DS XL. The files here were built by GitHub Actions, and these exact files have not been run on a console yet.

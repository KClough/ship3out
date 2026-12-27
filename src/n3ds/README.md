# WipEout 3: Special Edition on the New Nintendo 3DS

A native port of [ship3out](https://codeberg.org/hueponik/ship3out) with a citro3d renderer and stereoscopic 3D. It is a
work in progress and has not been played from start to finish. No game data is included.

- Races fill the whole top screen and are drawn from ship3out's scene data with a depth buffer. The 3D slider sets the
  depth; with it off, the picture is 800 pixels wide.
- The game runs at its original PAL speed and moves are drawn in between, for up to 30 pictures a second. The longest
  measured race in 3D on a New 3DS XL averaged about 29. Busy places can dip to about 25, with the slider up or down.
- Menus and movies are the original 4:3 ones.
- The bottom screen shows the music: tap for the previous or next track, or to repeat one. A pick lasts for one race.

## Download

The [Releases page](https://github.com/KClough/ship3out/releases) has two versions of the same game, built by GitHub
Actions; pick one. You still need your own disc image, set up as below.

- `ship3out.cia` puts it on the HOME menu (from v0.1.1): install it with FBI.
- `ship3out.3dsx` starts from the Homebrew Launcher.

## What you need

- A New 3DS, New 3DS XL or New 2DS XL, with custom firmware and the Homebrew Launcher.
- `/3ds/dspfirm.cdc` on the SD card (dumped with DSP1), for sound.
- Your own disc image of the European Special Edition (SCES-02845) as CUE/BIN. CHD images do not open on the console;
  `chdman extractcd` converts one.

## Building

With devkitPro's `3ds-dev` packages (devkitARM, libctru, citro3d, picasso and the 3DS tools) and a recent GCC, plus
`make`, `pkg-config` and `git`. The first build downloads libchdr. It is built here with GCC 16 on macOS; other setups
are untested.

```sh
export DEVKITPRO=/opt/devkitpro   # where yours is
tools/n3ds/build.sh
```

This writes `build/3ds/ship3out.3dsx`. `src/n3ds/cia/build.sh` then makes `build/3ds/ship3out.cia`; it needs `makerom`
from [Project_CTR](https://github.com/3DSGuy/Project_CTR). The HOME menu banner and icon in `src/n3ds/cia/` use the game's
logo, a ship model and a menu sound; the repository's license does not cover those.

### The movies

The console did not decode the disc's movies at full speed, so convert them once from your own disc image. This needs
Python 3, `ffmpeg` and devkitPro's `tex3ds`:

```sh
python3 tools/n3ds/movie_extract.py wipeout3se.bin build/movies/str
python3 tools/n3ds/movie_convert.py build/movies/str build/movies/etc
```

Without the converted files the disc's movies still play, but slowly.

## Running it

Put these in `/3ds/ship3out/` on the SD card, then start it from the HOME menu (CIA) or the Homebrew
Launcher (`.3dsx`):

- `ship3out.3dsx`, unless you installed the CIA
- the CUE and its BIN file or files
- `disc.txt`, one line with the full path to the CUE, such as `sdmc:/3ds/ship3out/wipeout3se.cue`
- the converted `.etc` movies, in `/3ds/ship3out/movies/`

Memory cards are kept in `/3ds/ship3out/memcard/`.

## Controls

The buttons lie as on the PlayStation's pad: B is cross, A circle, Y square, X triangle, L and R are L1 and R1, ZL and ZR
are L2 and R2. The Circle Pad is the analogue stick. The 3D slider sets the depth. L + R + Start + Select leaves the game.

## Settings

The first run writes `/3ds/ship3out/tune.txt`, read at each start:

- `stereo_strength`: how strong the 3D is.
- `skip_movies = 1`: straight to the title screen.
- `aa`: leave it at 1 or 2. **4 hung the console's GPU.**
- `profile = 1`: timings in `/3ds/ship3out/log.txt` every second, useful in a problem report.

## Testing

`tools/n3ds/azahar-run.sh <script> [slot]` runs the build in the Azahar emulator (macOS) with one of the button scripts in
`tools/n3ds/scripts/` and saves screenshots. `tools/n3ds/check-build.sh` makes a build that stops at null and misaligned
accesses, which the emulator lets pass and the console does not.

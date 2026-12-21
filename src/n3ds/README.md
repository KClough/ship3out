# WipEout 3: Special Edition on the New Nintendo 3DS

A native port of [ship3out](https://codeberg.org/hueponik/ship3out) with a citro3d renderer and stereoscopic 3D. It is a
work in progress and has not been played from start to finish. No game data is included.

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

This writes `build/3ds/ship3out.3dsx`.

## Running it

Put these in `/3ds/ship3out/` on the SD card, then start it from the Homebrew Launcher:

- `ship3out.3dsx`
- the CUE and its BIN file or files
- `disc.txt`, one line with the full path to the CUE, such as `sdmc:/3ds/ship3out/wipeout3se.cue`

Memory cards are kept in `/3ds/ship3out/memcard/`.

## Controls

The buttons lie as on the PlayStation's pad: B is cross, A circle, Y square, X triangle, L and R are L1 and R1, ZL and ZR
are L2 and R2. The Circle Pad is the analogue stick. The 3D slider sets the depth. L + R + Start + Select leaves the game.

## Settings

The first run writes `/3ds/ship3out/tune.txt`. Leave `aa` at 1 or 2: **4 hangs the console's GPU.**

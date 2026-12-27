#!/bin/sh
# Builds ship3out for the RG DS Plus (aarch64, BananaOS, KMSDRM, ALSA) in an arm64 container and puts what goes on the
# handheld in rgds/out/ports/. SDL 3 is the project's pinned, patched release, linked statically.
set -e
cd "$(dirname "$0")"
docker image inspect ship3out-rgds-build >/dev/null 2>&1 || docker build --platform linux/arm64 -t ship3out-rgds-build .
mkdir -p out
docker run --rm --platform linux/arm64 -v "$PWD/..:/src" -w /src ship3out-rgds-build sh -c '
  set -e
  D=build/rgds; S=$D/deps/SDL3-3.4.22
  make RELEASE_DEPS=$D/deps $S/CMakeLists.txt
  [ -f $D/sdl/build.ninja ] || cmake -S $S -B $D/sdl -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF -DSDL_UNIX_CONSOLE_BUILD=ON \
    -DSDL_X11=OFF -DSDL_WAYLAND=OFF -DSDL_OPENGL=OFF -DSDL_OPENGLES=ON -DSDL_VULKAN=ON -DSDL_KMSDRM=ON \
    -DSDL_PIPEWIRE=OFF -DSDL_PULSEAUDIO=OFF -DSDL_JACK=OFF -DSDL_SNDIO=OFF -DSDL_ALSA=ON -DCMAKE_C_FLAGS=-mcpu=cortex-a55
  ninja -C $D/sdl
  make -j"$(nproc)" BUILD=$D/obj CFLAGS="-O2 -mcpu=cortex-a55 -DNDEBUG -DSHIP_MUSIC_PANEL" LDFLAGS=-s MUSIC_SNDFILE=0 \
    SDL_CFLAGS="-I$S/include" SDL_LIBS="$PWD/$D/sdl/libSDL3.a -ldl -lpthread" \
    FLAC_CFLAGS= FLAC_LIBS="-l:libFLAC.a -l:libogg.a" $D/obj/ship3out
  cp $D/obj/ship3out rgds/out/
  # the messages the launcher shows (no disc, a start that failed): rgds/setup/say.c with the same SDL
  gcc -O2 -mcpu=cortex-a55 -I$S/include -o rgds/out/rgds-say rgds/setup/say.c $D/sdl/libSDL3.a -lm -ldl -lpthread
  strip rgds/out/rgds-say'
V=$(cat VERSION)
rm -rf out/ports
mkdir -p out/ports/ship3out/disc
cp Ship3out.sh out/ports/
cp -R ship3out/* ../LICENSE out/ship3out out/rgds-say out/ports/ship3out/
# its picture in Ports (put there by menu-picture.sh from the Store, only when the player has none): the project's icon
cp ../src/icon/hicolor/512x512/apps/ship3out.png out/ports/ship3out/box.png
echo "$V" > out/ports/ship3out/VERSION
printf 'Put your European WipEout 3: Special Edition disc image here: a CHD, or the CUE and its BIN.\n' \
  > "out/ports/ship3out/disc/PUT YOUR DISC HERE.txt"
chmod 755 out/ports/Ship3out.sh out/ports/ship3out/launch.sh out/ports/ship3out/menu-picture.sh out/ports/ship3out/ship3out out/ports/ship3out/rgds-say
# the release zip: unzipped at the top of the card by hand, or installed by the BananaOS Store (roms/ports/ship3out)
mkdir -p out/stage/roms && rm -rf out/stage/roms/ports && cp -R out/ports out/stage/roms/
rm -f out/ship3out-rgds-v$V.zip*
(cd out/stage && find . -name .DS_Store -delete && zip -q -X -r ../ship3out-rgds-v$V.zip roms)
(cd out && shasum -a 256 ship3out-rgds-v$V.zip > ship3out-rgds-v$V.zip.sha256)
echo "rgds/out/ports/ is ready (your disc image goes in rgds/out/ports/ship3out/disc/); rgds/out/ship3out-rgds-v$V.zip"

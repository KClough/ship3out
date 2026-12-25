#!/bin/sh
# Builds ship3out for the RG DS Plus (aarch64, BananaOS, KMSDRM, ALSA) in an arm64 container and puts what goes on the
# handheld in rgds/out/ports/. SDL 3 is the project's pinned, patched release plus sdl3-rgds.patch, linked statically.
set -e
cd "$(dirname "$0")"
[ -f out/vk/libvulkan_panfrost.so ] || { echo "run rgds/build-mesa.sh first" >&2; exit 1; }
docker build --platform linux/arm64 -t ship3out-rgds-build .
mkdir -p out/ports/ship3out
docker run --rm --platform linux/arm64 -v "$PWD/..:/src" -w /src ship3out-rgds-build sh -c '
  set -e
  D=build/rgds; S=$D/deps/SDL3-3.4.22
  make RELEASE_DEPS=$D/deps $S/CMakeLists.txt
  grep -q SHIP3OUT_SWAP_IMAGES $S/src/gpu/vulkan/SDL_gpu_vulkan.c || patch -p1 -d $S < rgds/sdl3-rgds.patch
  [ -f $D/sdl/build.ninja ] || cmake -S $S -B $D/sdl -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF -DSDL_UNIX_CONSOLE_BUILD=ON \
    -DSDL_X11=OFF -DSDL_WAYLAND=OFF -DSDL_OPENGL=OFF -DSDL_OPENGLES=ON -DSDL_VULKAN=ON -DSDL_KMSDRM=ON \
    -DSDL_PIPEWIRE=OFF -DSDL_PULSEAUDIO=OFF -DSDL_JACK=OFF -DSDL_SNDIO=OFF -DSDL_ALSA=ON -DCMAKE_C_FLAGS=-mcpu=cortex-a55
  ninja -C $D/sdl
  make -j"$(nproc)" BUILD=$D/obj CFLAGS="-O2 -mcpu=cortex-a55 -DNDEBUG -DSHIP_MUSIC_PANEL" LDFLAGS=-s MUSIC_SNDFILE=0 \
    SDL_CFLAGS="-I$S/include" SDL_LIBS="$PWD/$D/sdl/libSDL3.a -ldl -lpthread" \
    FLAC_CFLAGS= FLAC_LIBS="-l:libFLAC.a -l:libogg.a" $D/obj/ship3out
  cp $D/obj/ship3out rgds/out/ports/ship3out/'
cp Ship3out.sh out/ports/
cp -R ship3out/* ../LICENSE out/ports/ship3out/
cp -R out/vk out/ports/ship3out/
mkdir -p out/ports/ship3out/disc
echo "rgds/out/ports/ is ready; your disc image goes in rgds/out/ports/ship3out/disc/"

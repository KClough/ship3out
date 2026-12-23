#!/bin/sh
# Builds Mesa's PanVK (Vulkan for the handheld's Mali-G52) in an arm64 container; the Remastered renderer needs it.
# Run it once, before build.sh. The result goes to rgds/out/vk/.
set -e
cd "$(dirname "$0")"
V=26.3.2
docker build --platform linux/arm64 -t ship3out-rgds-mesa mesa
mkdir -p out/vk
docker run --rm --platform linux/arm64 -v "$PWD/mesa:/m:ro" -v "$PWD/out/vk:/vk" ship3out-rgds-mesa sh -c "
  set -e
  curl -fsSL https://archive.mesa3d.org/mesa-$V.tar.xz | tar -xJ -C /tmp
  cd /tmp/mesa-$V
  python3 /m/panvk-display-fd.py .
  meson setup build --prefix=/usr --libdir=lib -Dbuildtype=release -Db_ndebug=true \
    -Dplatforms= -Dgallium-drivers= -Dvulkan-drivers=panfrost -Dglx=disabled -Degl=disabled -Dgbm=disabled -Dopengl=false -Dgles1=disabled -Dgles2=disabled \
    -Dllvm=enabled -Dshared-llvm=enabled -Dzstd=disabled -Dvalgrind=disabled -Dlibunwind=disabled -Dlmsensors=disabled -Dexpat=enabled \
    -Dvulkan-layers= -Dtools= -Dmesa-clc=auto -Dprecomp-compiler=enabled -Dc_args=-mcpu=cortex-a55 -Dcpp_args=-mcpu=cortex-a55
  ninja -C build
  DESTDIR=/tmp/i ninja -C build install >/dev/null
  strip -o /vk/libvulkan_panfrost.so /tmp/i/usr/lib/libvulkan_panfrost.so
  cp -L /usr/lib/aarch64-linux-gnu/libvulkan.so.1 /vk/"
cp mesa/panfrost_icd.json out/vk/

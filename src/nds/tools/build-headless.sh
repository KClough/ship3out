#!/bin/sh
# Requires Git, CMake >= 3.16, Ninja, and a C++17 compiler. No DS SDK needed.
set -eu
port=$(cd "$(dirname "$0")/.." && pwd)
build=$port/../../build/nds/headless
src=$build/melonDS
revision=068ef39083b4983819ee4ee25c748ff4be59f049

if [ ! -d "$src/.git" ]; then
    git init -q "$src"
fi
if ! git -C "$src" cat-file -e "$revision^{commit}" 2>/dev/null; then
    git -C "$src" fetch --depth=1 https://github.com/melonDS-emu/melonDS.git "$revision"
fi
git -C "$src" checkout -q --detach "$revision"
for patch in "$port/patches/melonds-8mb-debug-ram.diff" "$port/patches/melonds-headless.diff"; do
    if ! git -C "$src" apply --reverse --check "$patch" 2>/dev/null; then
        git -C "$src" apply "$patch"
    fi
done

cmake -S "$src" -B "$build/obj" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_QT_SDL=OFF -DENABLE_JIT="${ENABLE_JIT:-OFF}" -DENABLE_OGLRENDERER=OFF \
    -DENABLE_GDBSTUB=OFF -DENABLE_LTO_RELEASE=OFF -DHEADLESS_SOURCE="$port/headless.cpp"
cmake --build "$build/obj" --target headless --parallel "${CMAKE_BUILD_PARALLEL_LEVEL:-4}"

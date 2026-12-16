#!/bin/bash
# Build build/3ds/ship3out.3dsx. Run from the repo root.
set -e
cd "$(dirname "$0")/../.."
source tools/n3ds/env.sh
OPT="${OPT:--O2 -g}"
B=build/3ds
LIBS=$(make -s BUILD=$B CC=true -pn 2>/dev/null | sed -n 's/^GAME_MAIN_LIBS := //p' | head -1)
LIBS=$(eval echo "$(echo "$LIBS" | sed 's/\$(BUILD)/'"${B//\//\\/}"'/g')")
G_OBJS="$B/window-g/game/machine_main.o $B/window-g/game/game_stack.o $B/window-g/game/semantic_native.o $B/window-g/game/raster_worker.o"
OTHER="$B/demo.o $B/config.o $B/disc_import.o $B/disc_zip.o $B/deps/chdr.o $B/log.o $B/spu.o $B/semantic_registry.o"
eval $N3DS_MAKE -j8 CFLAGS=\"$OPT\" $LIBS $G_OBJS $OTHER
HOST_CFLAGS="$OPT -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Iinclude -Isrc -Isrc/n3ds -I$B/n3ds"
mkdir -p $B/n3ds
if [ ! -f $B/n3ds/gpu_shbin.h ] || [ src/n3ds/gpu.v.pica -nt $B/n3ds/gpu_shbin.h ]; then
    picasso -o $B/n3ds/gpu.shbin src/n3ds/gpu.v.pica
    (cd $B/n3ds && bin2s -H gpu_shbin.h gpu.shbin > gpu_shbin.s)
    arm-none-eabi-gcc -x assembler-with-cpp -c -o $B/n3ds/gpu_shbin.o $B/n3ds/gpu_shbin.s
fi
for f in src/n3ds/*.c; do
    o=$B/n3ds/$(basename ${f%.c}).o
    if [ ! -f $o ] || [ $f -nt $o ] || [ src/n3ds/n3ds.h -nt $o ]; then
        eval "$N3DS_CC $HOST_CFLAGS -c -o $o $f"
    fi
done
eval "$N3DS_CC -specs=3dsx.specs $OPT -Wl,--gc-sections -Wl,-Map,$B/ship3out.map -o $B/ship3out.elf \
    $B/n3ds/*.o $G_OBJS $OTHER -Wl,--start-group $LIBS -Wl,--end-group \
    -L$DEVKITPRO/libctru/lib -lcitro3d -lctru -lm"
smdhtool --create "ship3out" "WipEout 3 SE reconstruction (stereo)" "ship3out port" src/n3ds/icon.png $B/ship3out.smdh 2>/dev/null || true
3dsxtool $B/ship3out.elf $B/ship3out.3dsx $( [ -f $B/ship3out.smdh ] && echo --smdh=$B/ship3out.smdh )
ls -la $B/ship3out.3dsx

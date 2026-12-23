#!/bin/bash
# build/3ds/ship3out-check.3dsx: our own code with null and alignment traps (Azahar lets both pass; the console
# does not). A trap shows as "Undefined Instruction" in azahar_log.txt. Run after build.sh, from the repo root.
set -e
cd "$(dirname "$0")/../.."
source tools/n3ds/env.sh
B=build/3ds; C=$B/check; mkdir -p $C
G_FLAGS="-std=gnu11 -fwrapv -fno-strict-aliasing -D__psyz -DPSYZ_RAW_GPU -DPSYZ_RETAIL_LAYOUT -Ithird_party/psyz/psyz/include -Isrc/game/types -Isrc/game -Iinclude -Isrc/psyz -Ithird_party"
TRAP="-O2 -g -fsanitize=null,alignment -fsanitize-undefined-trap-on-error"
for f in src/n3ds/*.c src/scene/scene.c; do
    eval "$N3DS_CC $TRAP -std=gnu11 -Iinclude -Isrc -Isrc/n3ds -I$B/n3ds -c -o $C/$(basename ${f%.c}).o $f"
done
for f in game_music cdda; do eval "$N3DS_CC $TRAP $G_FLAGS -c -o $C/$f.o src/game/$f.c"; done
LIBS=$(eval echo "$(make -s BUILD=$B CC=true -pn 2>/dev/null | sed -n 's/^GAME_MAIN_LIBS := //p' | head -1 | sed 's/\$(BUILD)/'"${B//\//\\/}"'/g')")
G_OBJS="$B/window-g/game/machine_main.o $B/window-g/game/game_stack.o $B/window-g/game/semantic_native.o $B/window-g/game/raster_worker.o"
OTHER="$B/demo.o $B/config.o $B/disc_import.o $B/disc_zip.o $B/deps/chdr.o $B/log.o $B/spu.o $B/semantic_registry.o"
eval "$N3DS_CC -specs=3dsx.specs -O2 -g -Wl,--gc-sections -o $B/ship3out-check.elf $C/*.o $B/n3ds/*_shbin.o $G_OBJS $OTHER \
    -Wl,--start-group $LIBS -Wl,--end-group -L$DEVKITPRO/libctru/lib -lcitro3d -lctru -lm"
3dsxtool $B/ship3out-check.elf $B/ship3out-check.3dsx
ls -la $B/ship3out-check.3dsx

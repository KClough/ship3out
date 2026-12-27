#!/bin/sh
# profrun.sh OUTDIR "GAMEFLAGS" "DSFLAGS" [top]: scripted build with stats, 9000 frames, phase profile
set -eu
tools=$(cd "$(dirname "$0")" && pwd)
out=${1:?usage: profrun.sh OUTDIR GAMEFLAGS DSFLAGS [top]}
"$tools/rebuild.sh" "-DDS_SCRIPTED_INPUT ${2:-}" "-DDS_SCRIPTED_INPUT -DDS_STATS ${3:-}"
export PATH="${ARM_NONE_EABI_PATH:-${WONDERFUL_TOOLCHAIN:-/opt/wonderful}/toolchain/gcc-arm-none-eabi/bin}:$PATH"
elf="$tools/../../../build/nds/wip3ds.elf"
phase=$(arm-none-eabi-nm "$elf" | awk '$3=="ds_phase"{print $1}')
test -n "$phase" || { echo 'Missing ds_phase in ARM9 ELF' >&2; exit 1; }
PRESS_EVERY=0 PROFILE_WORD="$phase" "$tools/run.sh" "$out" 9000 profile
test -s "$out/prof.txt"
python3 -I "$tools/prof2.py" "$elf" "$out/prof.txt" 0.2 "${4:-12}" > "$out/phases.txt"

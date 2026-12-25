#!/bin/sh
# run.sh OUTDIR [frames] [profile]
set -eu
tools=$(cd "$(dirname "$0")" && pwd)
out=${1:?usage: run.sh OUTDIR [frames] [profile]}
mkdir -p "$out"
if [ -n "${3:-}" ]; then
    export PROFILE="$out/prof.txt" PROFILE_FROM="${PROFILE_FROM:-3000}"
fi
build="$tools/../../../build/nds"
timeout 2400 "${HEADLESS:-$build/headless/headless}" \
    "${ROM:-$build/wip3ds.nds}" "${2:-7000}" "$out" "${PRESS_EVERY:-40}" \
    > "$out/log.txt" 2>&1 || { tail -20 "$out/log.txt" >&2; exit 1; }
python3 -I -c 'from PIL import Image; import sys
image = Image.open(sys.argv[1] + "/last.ppm")
if sys.argv[2] == "top":
    image = image.crop((0, 0, 256, 192))
image.save(sys.argv[1] + "/last.png")' "$out" "${SCREEN:-both}"
grep -E "RACE|lists|rebuilt|per update|2D polys|abort" "$out/log.txt" | tail -5
if grep -E 'abort|nitroFS failed|cannot start the game thread|drv_run returned [^0]' "$out/log.txt"; then
    exit 1
fi

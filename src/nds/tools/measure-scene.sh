#!/bin/sh
# How the scene-stream and drawing-off numbers in README.md were taken.
# Apply src/nds/tools/scene-record-measure.patch at the repository root first.
set -eu
tools=$(cd "$(dirname "$0")" && pwd)
if ! grep -q 'scenery faces %u' "$tools/../../game/scene_record.c"; then
    echo "Apply src/nds/tools/scene-record-measure.patch before measuring." >&2
    exit 1
fi
mkdir -p "$tools/../../../build/nds"
cd "$tools/../../../build/nds"
export DS_DEBUG_RAM=1 MELONDS_DEBUG_RAM=1
flags="-DDS_STATS -DDS_NO_PACING -DDRV_STATE_SUM"
# 1. Floor: race 1 with the 3D drawing calls skipped (HUD kept), race checksum printed.
XDEFS="$flags -DDRV_NO_DRAW" AUD= "$tools/stopat.sh" out/noDraw 3500
# 2. Lend memory to the recorder from the display-list pool.
flags="$flags -DDS3D_LIST_POOL_KIB=160 -DSCENE_MEM_LOG"
XDEFS="$flags" AUD= "$tools/stopat.sh" out/h_base 3500
# Capture the first 25-update report, at two fields per update.
start=$(awk '/RACE START at field / { sub(/,.*/, ""); print $NF; exit }' out/h_base/log.txt)
test -n "$start" || { echo "No race in baseline run" >&2; exit 1; }
XDEFS="$flags -DDRV_SCENE_RECORD=SCENE_DRAW_ORIGINAL" AUD= "$tools/stopat.sh" out/h_scene "$((start + 55))"
grep -F "RACE 25 updates" out/h_base/log.txt
grep -F "RACE 25 updates" out/h_scene/log.txt
# A timing without any complete scenes or decoded scenery is not a measurement.
grep -E 'scene memory: scenery faces [1-9][0-9]*; scenes so far: [1-9]' out/h_scene/log.txt

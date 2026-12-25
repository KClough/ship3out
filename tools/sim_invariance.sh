#!/bin/sh
# sim_invariance.sh DEMO [ASSETS]: replay one recording in every presentation
# and check that G's simulation is the same in each. ASSETS defaults to the
# assets directory in ship3out.cfg; settings are read but never saved.
#
# G writes a hash of its semantic sample (wipe/semantic.h: lifecycle, RNG,
# racers, ships, cameras, weapons, effect pools, sound) at every race session,
# start and update (SHIP3OUT_SIM_HASH). Presentation must not change any of
# them: Legacy scanout records no scene, so it is the reference for Classic and
# Remastered at Original and Full draw distance.
#
# On a difference, rerun the two modes with SHIP3OUT_SIM_HASH_DETAIL=1 to get
# one line per observation, and diff those.
#
# SHIP3OUT (default build/ship3out) picks the window binary, SIM_OUT the
# directory for hashes and logs, and SIM_MODES a subset of: legacy classic
# classic-full remastered remastered-full. `make check-sim-invariance` runs it
# for every recording in tests/demos.
set -u
if [ $# -lt 1 ] || [ $# -gt 2 ]; then
    echo "usage: $0 DEMO [ASSETS]" >&2
    exit 2
fi
demo=$1
if [ $# -eq 2 ]; then set -- "$2"; else set --; fi
out=${SIM_OUT:-$(mktemp -d "${TMPDIR:-/tmp}/sim-invariance.XXXXXX")}
ship3out=${SHIP3OUT:-$(dirname "$0")/../build/ship3out}
modes=${SIM_MODES:-legacy classic classic-full remastered remastered-full}
mkdir -p "$out" || exit 2

args_for() {
    case $1 in
        legacy) echo "--view l" ;;
        classic) echo "--view c --draw-distance original" ;;
        classic-full) echo "--view c --draw-distance full" ;;
        remastered) echo "--view r --draw-distance original" ;;
        remastered-full) echo "--view r --draw-distance full" ;;
        *) echo "unknown mode $1" >&2; return 1 ;;
    esac
}

status=0
reference=
for mode in $modes; do
    view=$(args_for "$mode") || exit 2
    hashes=$out/$mode.txt
    rm -f "$hashes" || exit 2
    # shellcheck disable=SC2086 # $view is a list of options
    if ! SHIP3OUT_SIM_HASH=$hashes "$ship3out" "$@" --no-save --headless --turbo --no-verify \
            --replay "$demo" $view >"$out/$mode.log" 2>&1; then
        echo "$mode: replay failed, see $out/$mode.log" >&2
        status=1
        continue
    fi
    if ! samples=$(grep -c '[^[:space:]]' "$hashes" 2>/dev/null); then
        echo "$mode: no samples, see $out/$mode.log" >&2
        status=1
        continue
    fi
    if grep -q ' overflow$' "$hashes"; then
        echo "$mode: semantic sample overflow, see $hashes" >&2
        status=1
        continue
    fi
    if [ -z "$reference" ]; then
        reference=$mode
        echo "$mode: $samples samples (reference)"
        continue
    fi
    if cmp -s "$out/$reference.txt" "$hashes"; then
        echo "$mode: $samples samples, same as $reference"
    else
        status=1
        echo "$mode: differs from $reference; first difference (boundary session start update hash):" >&2
        diff "$out/$reference.txt" "$hashes" | grep '^[<>]' | head -n 2 >&2
    fi
done
if [ -z "$reference" ]; then
    echo "no usable reference samples" >&2
    status=1
fi
echo "hashes and logs: $out"
exit $status

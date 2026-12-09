#!/bin/sh
# Run from the repository root with an owned PAL SCES-02845 image.
set -eu
if [ "$#" -ne 2 ] || [ -z "$1" ]; then
    echo 'usage: make check-disc-image IMAGE=/path/to/disc.cue-or-chd' >&2
    exit 2
fi
image=$1
build=$2
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
assets=$work/assets
"$build/ship3out" "$assets" --import "$image"
[ -f "$assets/manifest.txt" ]
[ -d "$assets/files" ]
[ ! -e "$assets/active-disc" ]
for stage in boot startup assets framepresent movies music; do
    "$build/modern/check-game-boot" "$stage" "$work/extracted" --assets "$assets"
    "$build/modern/check-game-boot" "$stage" "$work/direct" --image "$image"
    if ! cmp "$work/extracted" "$work/direct"; then
        echo "disc image parity failed: $stage ($image)" >&2
        exit 1
    fi
    printf 'disc image parity: %s\n' "$stage"
done

#!/usr/bin/env bash
# Install to the 3DS: tools/n3ds/install.sh [card|ftp <ip>] [--with-disc]
#   card: the SD card mounted at /Volumes/3DS-256GB; ftp: ftpd on the console (port 5000).
# Copies build/3ds/ship3out.3dsx to /3ds/ship3out/ and, with --with-disc, the CUE/BIN from Azahar's SD folder,
# then checks each copy against the source (sha256).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
AZ="$HOME/Library/Application Support/Azahar/sdmc/3ds/ship3out"
MODE="${1:-card}"; IP=""; [ "$MODE" = ftp ] && { IP="${2:?ip}"; shift; }; shift || true
FILES=("$ROOT/build/3ds/ship3out.3dsx")
[ "${1:-}" = "--with-disc" ] && FILES+=("$AZ/wipeout3se.cue" "$AZ/wipeout3se.bin" "$AZ/disc.txt")
if [ "$MODE" = card ]; then
    DST=/Volumes/3DS-256GB/3ds/ship3out; mkdir -p "$DST"
    for f in "${FILES[@]}"; do
        cp "$f" "$DST/"; a=$(shasum -a 256 "$f" | cut -d' ' -f1); b=$(shasum -a 256 "$DST/$(basename "$f")" | cut -d' ' -f1)
        [ "$a" = "$b" ] && echo "ok  $a  $(basename "$f")" || { echo "MISMATCH $(basename "$f")"; exit 1; }
    done
    dot_clean /Volumes/3DS-256GB/3ds/ship3out 2>/dev/null || true
else
    TMP=$(mktemp -d)
    for f in "${FILES[@]}"; do
        n=$(basename "$f")
        curl --noproxy '*' -s --ftp-create-dirs -T "$f" "ftp://$IP:5000/3ds/ship3out/$n"
        curl --noproxy '*' -s -o "$TMP/$n" "ftp://$IP:5000/3ds/ship3out/$n"
        a=$(shasum -a 256 "$f" | cut -d' ' -f1); b=$(shasum -a 256 "$TMP/$n" | cut -d' ' -f1)
        [ "$a" = "$b" ] && echo "ok  $a  $n" || { echo "MISMATCH $n"; exit 1; }
    done
    rm -r "${TMP:?}"
fi

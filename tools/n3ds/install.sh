#!/usr/bin/env bash
# Install to the 3DS: tools/n3ds/install.sh [card|ftp <ip>] [--with-disc] [--with-movies]
#   card: the SD card mounted at /Volumes/3DS-256GB; ftp: ftpd on the console (port 5000).
# Copies build/3ds/ship3out.3dsx to /3ds/ship3out/ and, with --with-disc, the CUE/BIN from Azahar's SD folder,
# then checks each copy against the source (sha256). --with-movies: the converted movies (movie_extract.py, then
# movie_convert.py) to /3ds/ship3out/movies/, checked by size.
set -euo pipefail
trap 'echo "NOT installed (stopped at line $LINENO; is ftpd running?)" >&2' ERR
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
AZ="$HOME/Library/Application Support/Azahar/sdmc/3ds/ship3out"
MODE="${1:-card}"; IP=""; [ "$MODE" = ftp ] && { IP="${2:?ip}"; shift; }; shift || true
FILES=("$ROOT/build/3ds/ship3out.3dsx")
MOVIES=0
for o in "$@"; do case "$o" in
    --with-disc) FILES+=("$AZ/wipeout3se.cue" "$AZ/wipeout3se.bin" "$AZ/disc.txt");;
    --with-movies) MOVIES=1;;
    *) echo "unknown option $o"; exit 1;;
esac; done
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
if [ "$MOVIES" = 1 ]; then
    for f in "$ROOT"/build/movies/etc/*.etc; do
        n=$(basename "$f"); a=$(wc -c < "$f" | tr -d ' ')
        if [ "$MODE" = card ]; then
            mkdir -p "$DST/movies"; cp "$f" "$DST/movies/"; b=$(wc -c < "$DST/movies/$n" | tr -d ' ')
        else
            curl --noproxy '*' -sS --ftp-create-dirs -T "$f" "ftp://$IP:5000/3ds/ship3out/movies/$n"
            b=$(curl --noproxy '*' -sS "ftp://$IP:5000/3ds/ship3out/movies/" | awk -v n="$n" '$NF == n {print $5}')
        fi
        [ "$a" = "$b" ] && echo "ok  $a bytes  movies/$n" || { echo "MISMATCH movies/$n"; exit 1; }
    done
fi

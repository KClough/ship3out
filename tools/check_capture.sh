#!/bin/sh
# check_capture.sh FILE NAME: FILE must hash to the retail reference capture
# NAME recorded in tests/captures.sha256.
set -eu
file=$1 name=$2
manifest=$(dirname "$0")/../tests/captures.sha256
want=$(awk -v n="$name" '$1 !~ /^#/ && $2 == n { print $1; exit }' "$manifest")
if [ -z "$want" ]; then
    echo "$name: no recorded reference capture" >&2
    exit 1
fi
if command -v sha256sum >/dev/null 2>&1; then
    got=$(sha256sum "$file" | cut -d' ' -f1)
else
    got=$(shasum -a 256 "$file" | cut -d' ' -f1)
fi
if [ "$got" != "$want" ]; then
    echo "$file differs from the retail reference capture $name" >&2
    exit 1
fi

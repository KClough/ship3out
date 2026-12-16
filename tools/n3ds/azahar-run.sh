#!/usr/bin/env bash
# Run the build in Azahar with a test script: tools/n3ds/azahar-run.sh <script name in tools/n3ds/scripts>
# Clears sdmc:/3ds/ship3out/test, copies the script there, starts Azahar in the background.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SD="$HOME/Library/Application Support/Azahar/sdmc"
SCRIPT="${1:?script name}"
BIN="${2:-$ROOT/build/3ds/ship3out.3dsx}"
PIDF="$ROOT/tools/n3ds/.azahar.pid"
if [ -f "$PIDF" ] && kill -0 "$(cat "$PIDF")" 2>/dev/null; then kill -9 "$(cat "$PIDF")"; sleep 1; fi
rm -rf "$SD/3ds/ship3out/test"; mkdir -p "$SD/3ds/ship3out/test"
cp "$ROOT/tools/n3ds/scripts/$SCRIPT.txt" "$SD/3ds/ship3out/test/script.txt"
cp "$BIN" "$SD/3ds/ship3out/ship3out-test.3dsx"
/Applications/Azahar.app/Contents/MacOS/azahar "$SD/3ds/ship3out/ship3out-test.3dsx" > "$ROOT/tools/n3ds/azahar-stdout.log" 2>&1 &
echo $! > "$PIDF"
echo "azahar pid $(cat "$PIDF")"

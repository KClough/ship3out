#!/usr/bin/env bash
# Run the build in Azahar with a test script: tools/n3ds/azahar-run.sh <script name in tools/n3ds/scripts> [slot]
#   SETTINGS="renderer = 1;steps = 2"  added to tune.txt     CLOCK=300  the emulated CPU's clock (default 100)
#   BUILD=old.3dsx  another build than the current one
#   FRESH=1  no ship3out.cfg, and only SETTINGS in tune.txt (no file without them): what a new user gets
#   WAIT=60  wait up to so many seconds for the script's QUIT, then close the emulator (without it: closed in the background, LIMIT=300 s at most)
# Each slot has a home folder of its own (build/az/<slot>: settings, card, log), so runs can go side by side and
# the user's own Azahar is left alone; the disc image and movies there are links. Through `open`: run directly,
# Azahar stops at a warning until someone clicks OK.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SCRIPT="${1:?script name}"; SLOT="${2:-main}"
case "$SLOT" in *[!a-z0-9]*|"") echo "slot: a-z0-9 only"; exit 1;; esac
SRC="$HOME/Library/Application Support/Azahar"
H="$ROOT/build/az/$SLOT"; AZ="$H/Library/Application Support/Azahar"; D="$AZ/sdmc/3ds/ship3out"; APP="$D/ship3out-test.3dsx"
# This slot's emulators, matched on the whole path (other projects run Azahar too).
ours() { ps -Ao pid=,command= | awk -v app="MacOS/azahar $APP" 'index($0, app) && !/awk/ {print $1}'; }
stop() { local p; for p in $(ours); do kill -9 "$p" 2>/dev/null || true; done; } # (it ignores a plain kill)
stop; sleep 0.5
mkdir -p "$D" "$AZ/config" "$H/Library/Preferences"
[ -d "$AZ/nand" ] || cp -R "$SRC/nand" "$SRC/sysdata" "$SRC/shaders" "$AZ/"
sed "s/^cpu_clock_percentage=.*/cpu_clock_percentage=${CLOCK:-100}/; s/^cpu_clock_percentage\\\\default=.*/cpu_clock_percentage\\\\default=false/" "$SRC/config/qt-config.ini" > "$AZ/config/qt-config.ini"
for f in wipeout3se.bin wipeout3se.cue disc.txt movies; do [ -e "$SRC/sdmc/3ds/ship3out/$f" ] && ln -sfn "$SRC/sdmc/3ds/ship3out/$f" "$D/$f"; done
ln -sfn "$SRC/sdmc/3ds/dspfirm.cdc" "$AZ/sdmc/3ds/dspfirm.cdc" # (or there is no sound output)
[ -f "$D/ship3out.cfg" ] || cp "$SRC/sdmc/3ds/ship3out/ship3out.cfg" "$D/"
{ cat "$SRC/sdmc/3ds/ship3out/tune.txt"; echo "profile = 1"; echo "${SETTINGS:-}" | tr ';' '\n'; } > "$D/tune.txt"
if [ -n "${FRESH:-}" ]; then
    rm -f "$D/ship3out.cfg" "$D/tune.txt"
    [ -z "${SETTINGS:-}" ] || echo "$SETTINGS" | tr ';' '\n' > "$D/tune.txt"
fi
rm -f "$D/log.txt"; rm -rf "${D:?}/test"; mkdir -p "$D/test"
cp "$ROOT/tools/n3ds/scripts/$SCRIPT.txt" "$D/test/script.txt"
cp "${BUILD:-$ROOT/build/3ds/ship3out.3dsx}" "$APP"
HOME="$H" CFFIXED_USER_HOME="$H" defaults write org.azahar-emu.azahar ApplePersistenceIgnoreState -bool YES
open -n -g -a /Applications/Azahar.app --env HOME="$H" --env CFFIXED_USER_HOME="$H" --args "$APP"
echo "log: $D/log.txt"
if [ -z "${WAIT:-}" ]; then
    # Not waited for: closed in the background after the script's QUIT, or after LIMIT s (300).
    for _ in $(seq 20); do PID=$(ours | tail -1); [ -n "$PID" ] && break; sleep 0.5; done
    [ -n "$PID" ] || { echo "Azahar did not start"; exit 1; }
    ( for _ in $(seq "${LIMIT:-300}"); do
          sleep 1; kill -0 "$PID" 2>/dev/null || exit 0
          grep -q "quit at field" "$D/log.txt" 2>/dev/null && break
      done; sleep 2; ours | grep -qx "$PID" && kill -9 "$PID" ) </dev/null >/dev/null 2>&1 &
    exit 0
fi
for _ in $(seq "$WAIT"); do sleep 1; grep -q "quit at field" "$D/log.txt" 2>/dev/null && { echo finished; stop; exit 0; }; done
echo "NOT finished after $WAIT s"; stop; exit 2

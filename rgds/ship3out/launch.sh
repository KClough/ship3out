#!/bin/sh
# Ship3out (WipEout 3 SE reconstruction) for BananaOS on the RG DS Plus: the game on the top screen, the music on
# the bottom one. Plays from your own disc image in disc/; says so on the screen when there is none.
DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$DIR" || exit 1
SAY="$DIR/rgds-say"
export RGDS_SAY_PADS="$DIR/gamecontrollerdb.txt"
DISC=$(ls "$DIR"/disc/*.chd "$DIR"/disc/*.CHD "$DIR"/disc/*.cue "$DIR"/disc/*.CUE 2>/dev/null | head -n 1)
if [ -z "$DISC" ]; then
  "$SAY" --wait --yes "Back" --no "" "Ship3out needs your disc" \
    "Put your European WipEout 3: Special Edition disc image (CHD, or CUE and BIN) in this folder on the SD card:" "" \
    "   roms/ports/ship3out/disc/" "" "Then start the game again." 2>>"$DIR/log.txt"
  exit 0
fi
# the settings this build starts with (1024x768, 30 fps), the first time only: an update never replaces yours
[ -f "$DIR/config/ship3out/ship3out.cfg" ] || { mkdir -p "$DIR/config" && cp -R "$DIR/defaults/." "$DIR/config/"; }
# the menu's launch sound may still hold the speaker (no dmix): wait up to 3 s for it
i=0
while [ $i -lt 30 ] && ls -l /proc/[0-9]*/fd 2>/dev/null | grep -q '/dev/snd/pcmC[0-9]D[0-9]p'; do
  sleep 0.1; i=$((i+1))
done
export HOME="$DIR" XDG_CONFIG_HOME="$DIR/config" XDG_DATA_HOME="$DIR/data"
export SDL_VIDEO_DRIVER=kmsdrm SDL_AUDIO_DRIVER=alsa
export SHIP3OUT_DISPLAY="${BANANA_TOP:-DSI-2}"
[ -f "$DIR/gamecontrollerdb.txt" ] && export SDL_GAMECONTROLLERCONFIG_FILE="$DIR/gamecontrollerdb.txt"
# compiled shaders are kept, so only the first start has to build them
export MESA_SHADER_CACHE_DIR="$DIR/cache"
# the bottom screen shows the music (tap PREV / RANDOM-REPEAT / NEXT), unless a file "single-screen" is in the folder;
# then it stays dark while the game runs
BL=/sys/class/backlight/backlight0/bl_power
OLD_BL=$(cat $BL 2>/dev/null)
if [ ! -f "$DIR/single-screen" ]; then
  export SHIP3OUT_PANEL_DISPLAY=${SHIP3OUT_PANEL_DISPLAY:-DSI-1}
  echo 0 > $BL 2>/dev/null
else
  echo 4 > $BL 2>/dev/null
fi
# vibration is off while the file no-rumble is here
[ -f "$DIR/no-rumble" ] && export SHIP3OUT_RUMBLE=0
ARGS="--renderer remastered --draw-distance original"
# Original+ (local patch to the Classic renderer): 1 = perspective-correct textures, 3 = also bilinear filtering
[ -f "$DIR/original-plus" ] && export SHIP3OUT_CLASSIC_PLUS="$(cat "$DIR/original-plus")"
# local overrides: ARGS=...
[ -f "$DIR/env.sh" ] && . "$DIR/env.sh"
[ -f "$DIR/log.txt" ] && mv -f "$DIR/log.txt" "$DIR/log.old.txt"
T0=$(date +%s)
# OpenGL ES 2.0 on the system's own graphics driver
./ship3out --fullscreen --r-backend opengles2 --disc-image "$DISC" $ARGS > "$DIR/log.txt" 2>&1
S=$?
[ -n "$OLD_BL" ] && echo "$OLD_BL" > $BL 2>/dev/null
# it quit at once with an error: the disc, most likely; the log's end on the screen
if [ $S -ne 0 ] && [ $(( $(date +%s) - T0 )) -lt 15 ]; then
  "$SAY" --wait --yes "Back" --no "" "Ship3out stopped" "It quit as it started. The end of its log:" "" \
    "$(tail -n 8 "$DIR/log.txt" | cut -c1-120)" "" \
    "Is the disc in roms/ports/ship3out/disc/ a whole European WipEout 3: Special Edition image?" 2>/dev/null
fi
exit 0

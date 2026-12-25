#!/bin/sh
# Ship3out (WipEout 3 SE reconstruction) for BananaOS on the RG DS Plus: the game on the top screen, the music on
# the bottom one
DIR="$(cd "$(dirname "$0")" && pwd)/ship3out"
cd "$DIR" || exit 1
# the menu's launch sound may still hold the speaker (no dmix): wait up to 3 s for it
i=0
while [ $i -lt 30 ] && ls -l /proc/[0-9]*/fd 2>/dev/null | grep -q '/dev/snd/pcmC[0-9]D[0-9]p'; do
  sleep 0.1; i=$((i+1))
done
export HOME="$DIR" XDG_CONFIG_HOME="$DIR/config" XDG_DATA_HOME="$DIR/data"
export SDL_VIDEO_DRIVER=kmsdrm SDL_AUDIO_DRIVER=alsa
export SHIP3OUT_DISPLAY="${BANANA_TOP:-DSI-2}"
[ -f "$DIR/gamecontrollerdb.txt" ] && export SDL_GAMECONTROLLERCONFIG_FILE="$DIR/gamecontrollerdb.txt"
# Remastered graphics: Mesa 26.3 PanVK (Vulkan) shipped in vk/, used when the file vulkan is here
if [ -f "$DIR/vulkan" ] && [ -f "$DIR/vk/libvulkan_panfrost.so" ]; then
  export SHIP3OUT_SWAP_IMAGES=3   # a spare screen buffer, so a late frame does not hold up the next
  export SHIP3OUT_VULKAN=1 PAN_I_WANT_A_BROKEN_VULKAN_DRIVER=1 PANVK_REPORT_CONFORMANT=1
  export LD_LIBRARY_PATH="$DIR/vk${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
  export VK_DRIVER_FILES="$DIR/vk/panfrost_icd.json" VK_ICD_FILENAMES="$DIR/vk/panfrost_icd.json"
  export SDL_VULKAN_LIBRARY="$DIR/vk/libvulkan.so.1" MESA_SHADER_CACHE_DIR="$DIR/cache"
fi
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
DISC=$(ls "$DIR"/disc/*.chd "$DIR"/disc/*.cue 2>/dev/null | head -1)
./ship3out --fullscreen --disc-image "$DISC" $ARGS > "$DIR/log.txt" 2>&1
[ -n "$OLD_BL" ] && echo "$OLD_BL" > $BL 2>/dev/null
exit 0

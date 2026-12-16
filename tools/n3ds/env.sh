# Source from the repo root: modern devkitARM (GCC 16) without touching /opt/devkitpro/devkitARM (r55).
export DEVKITPRO=/Users/kclough/claude-retro-gaming-projects/ZPC-3DS/.dkp-modern
export DEVKITARM=$DEVKITPRO/devkitARM
export PATH=$DEVKITARM/bin:$DEVKITPRO/tools/bin:$PATH
N3DS_ARCH="-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -mword-relocations -ffunction-sections -fdata-sections"
N3DS_CC="arm-none-eabi-gcc $N3DS_ARCH -U__INT32_TYPE__ -D__INT32_TYPE__=int -U__UINT32_TYPE__ -D__UINT32_TYPE__=unsigned\\ int -D__3DS__ -isystem $PWD/src/n3ds -isystem $DEVKITPRO/libctru/include"
N3DS_MAKE="make BUILD=build/3ds CC=\"$N3DS_CC\" AR=arm-none-eabi-gcc-ar SDL_CFLAGS= SDL_LIBS= MUSIC_SNDFILE=0 MUSIC_CODECS=0 FLAC_CFLAGS= FLAC_LIBS="

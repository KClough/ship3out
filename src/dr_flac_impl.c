/* Music streams from the SD card on the game thread: read FLAC in 64 KB
 * blocks rather than dr_flac's default 4 KB, so a track costs one file read
 * per 64 KB. The decoded samples do not depend on it. music_decode.c sees the
 * same drflac struct, so it defines the same size. */
#define DR_FLAC_BUFFER_SIZE 65536
#define DR_FLAC_IMPLEMENTATION
#include "dr_flac.h"

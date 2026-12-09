#ifndef SHIP_MUSIC_DECODE_H
#define SHIP_MUSIC_DECODE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct ShipMusicDecoder ShipMusicDecoder;
typedef struct { char title[128], artist[128]; } ShipMusicTags;

bool ship_music_decode_supported(const char *name);
ShipMusicDecoder *ship_music_decode_open(const char *path, const char *name, ShipMusicTags *tags);
/* Output is interleaved signed 16-bit stereo at 44.1 kHz. Returns frames read. */
size_t ship_music_decode_read(ShipMusicDecoder *decoder, int16_t *stereo, size_t frames);
void ship_music_decode_close(ShipMusicDecoder *decoder);

#endif

#ifndef SHIP_MODERN_SOUND_MUSIC_H
#define SHIP_MODERN_SOUND_MUSIC_H
#include <stdint.h>

typedef struct {
    uint32_t remaining, cursor, random;
} ShipMusicSelection;

/* 80137af4: remaining is a 13-bit subset (zero refills it); cursor is one
 * of bits 0..12. The retail initialized cursor is 1, remaining 0. random is
 * the caller-owned original 32-bit generator state, not a host RNG/forced seed.
 * Returns tracks 2..14 without repetition until refill; cursor stays on the
 * chosen bit. This selects only: no CD command, TOC, playback or timing claim. */
int32_t ship_music_select(ShipMusicSelection *selection);
#endif

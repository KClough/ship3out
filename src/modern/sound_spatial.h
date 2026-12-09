#ifndef SHIP_MODERN_SOUND_SPATIAL_H
#define SHIP_MODERN_SOUND_SPATIAL_H
#include "sound_state.h"

typedef struct { int32_t sample, gain; } ShipSoundSource;
typedef struct {
    int16_t target[32][2], current[32][2];
    int32_t slot[32][2];
    ShipSoundSource source[32];
    int32_t samples[64];
} ShipSoundSpatial;

/* 801363f4: initializes only rows 4..31 of slot/source ownership, preserving
 * engine rows, all target/current levels and the resident sample mapping. */
void ship_sound_spatial_reset(ShipSoundSpatial *spatial);
/* 8013665c: row <32, column <2. Signed-halfword levels move by at most 16;
 * the low byte is the retail LE volume, independent of host endianness. */
ShipSoundPhase ship_sound_spatial_volume(ShipSoundState *sound, ShipSoundSpatial *spatial,
                               int16_t slot, int16_t level, unsigned row,
                               unsigned column, ShipSoundPhase phase);
/* 8013670c: row <32, column <2. Sources are -1 or indices 0..63 into samples,
 * whose live entries select samples 0..127. Countdown muting skips all work
 * except an explicit -1 stop. Normal panning positions must be 0..30.
 * Fixed-phase right is the incoming secondary volume; the retail function
 * assigns the left itself. Returns the resulting secondary right gain for
 * composed spatial callers. No native CPU register file is required. */
int32_t ship_sound_spatial_update(ShipSoundState *sound, ShipSoundSpatial *spatial,
                               unsigned row, unsigned column, int32_t pitch,
                               uint8_t pan_second, uint8_t pan, int16_t level,
                               ShipCountdown countdown, int32_t phase_right);
#endif

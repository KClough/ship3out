#ifndef SHIP_MODERN_SOUND_GEOMETRY_H
#define SHIP_MODERN_SOUND_GEOMETRY_H
#include <libgte.h>
#include "sound_spatial.h"
#include "racer.h"
#include "ship.h"

typedef struct {
    int16_t changed, camera_mode;
    void (*previous_handler)(ViewCamera *, Racer *);
    int32_t previous_position[3];
    uint32_t previous_position_tail; /* 95%: Retained fourth word; listener position uses XYZ. */
} ShipSoundTracking;
typedef struct {
    Racer *racers;
    Ship *ships;
    int32_t selected[2];
    ShipSoundTracking tracking[2];
    VECTOR positions[32];
} ShipSoundGeometry;

/* 8014b614/8014b6c0: low-32-bit squared length and the existing exact SDK
 * SquareRoot0 (including LZCS/LZCR); signed 12-bit angle with +2048 retained. */
int32_t ship_sound_distance(VECTOR vector);
int32_t ship_sound_angle(int32_t angle);
/* 80136d0c: sample is a resident mapping index 0..63. Uses a real camera/object;
 * VECTOR padding is ignored. Distance/pan/gain precede ordinary game playback. */
void ship_sound_position_play(ShipSoundState *sound, const ShipSoundSpatial *spatial,
                              int16_t sample, int16_t pitch_delta, VECTOR position,
                              const ViewCamera *camera, int16_t gain);
/* 801369bc: column <2; selected[column] indexes racers. Sources/slots follow
 * sound_spatial.h. Out-of-range positions retain the previous balance, including
 * initial_balance (retail's incoming saved scalar) until a valid row assigns it.
 * phase_right carries live secondary gain across rows, not CPU state. */
void ship_sound_listener_update(ShipSoundState *sound, ShipSoundSpatial *spatial,
                                const ShipSoundGeometry *geometry, unsigned column,
                                ShipCountdown countdown, int32_t initial_balance,
                                int32_t phase_right);
/* 80136f58: column <2, row <32; ship_index and selected[column] are existing
 * array indices. Tracking owns a real typed handler pointer, not a u32 cast.
 * Existing changed==1 skips work; handler mismatch sets it before returning. */
int32_t ship_sound_ship_update(ShipSoundState *sound, ShipSoundSpatial *spatial,
                            ShipSoundGeometry *geometry, unsigned column,
                            unsigned ship_index, int32_t voice, unsigned row,
                            int16_t scale, int32_t phase_right);
#endif

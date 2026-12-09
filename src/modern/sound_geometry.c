/* Retail 8014b614, 8014b6c0, 80136d0c, 801369bc, 80136f58.
 * Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <libgte.h>
#include "sound_geometry.h"

int32_t ship_sound_distance(VECTOR vector)
{
    uint32_t x = (uint32_t)vector.vx, y = (uint32_t)vector.vy, z = (uint32_t)vector.vz;
    return (int32_t)SquareRoot0((int32_t)(x*x + y*y + z*z));
}

int32_t ship_sound_angle(int32_t angle)
{
    angle = (uint32_t)angle & 4095u;
    return angle >= 2049 ? angle - 4096 : angle;
}

static int32_t folded_angle(const ViewCamera *camera, VECTOR position)
{
    int32_t angle = ship_sound_angle((int16_t)((uint32_t)camera->rot[0] -
                                      (uint32_t)ratan2(position.vx, position.vz)));
    if (angle > 1024) angle = 2048 - angle;
    if (angle < -1024) angle = -2048 - angle;
    return angle;
}

void ship_sound_position_play(ShipSoundState *sound, const ShipSoundSpatial *spatial,
                              int16_t sample, int16_t pitch_delta, VECTOR position,
                              const ViewCamera *camera, int16_t gain)
{
    VECTOR midpoint = {
        (int32_t)((uint32_t)position.vx + (uint32_t)camera->object->x) >> 1,
        (int32_t)((uint32_t)position.vy + (uint32_t)camera->object->y) >> 1,
        (int32_t)((uint32_t)position.vz + (uint32_t)camera->object->z) >> 1, 0};
    int32_t distance = ship_sound_distance(midpoint);
    int32_t left = (int32_t)(16384u - (uint32_t)distance), right = left;
    if (left < 0) left = 0;
    if (right < 0) right = 0;
    if ((uint32_t)left + (uint32_t)right == 0) {
        return;
    }
    int32_t angle = folded_angle(camera, midpoint);
    left = (int32_t)((uint32_t)left + (uint32_t)((int32_t)((uint32_t)left * (uint32_t)angle) >> 11));
    right = (int32_t)((uint32_t)right - (uint32_t)((int32_t)((uint32_t)right * (uint32_t)angle) >> 11));
    left = (int32_t)((uint32_t)left * (uint32_t)(int32_t)gain) >> 19;
    right = (int32_t)((uint32_t)right * (uint32_t)(int32_t)gain) >> 19;
    int32_t sum = (int32_t)((uint32_t)left + (uint32_t)right);
    int32_t level = sum >> 1;
    if (level > 230) level = 230;
    int32_t pan = 15;
    if (left > 0 && right > 0)
        pan = (((int32_t)((uint32_t)left * 0x1e0000u) / sum) >> 16) * 2 - 15;
    if (pan < 0) pan = 0;
    if (pan > 30) pan = 30;
    ship_sound_play(sound, (unsigned)spatial->samples[sample], (uint8_t)level,
                    30-pan, 15, (int32_t)pitch_delta+256, 0, 0,
                    (ShipSoundPhase){0,0}); /* Mode zero never consumes phase. */
}

void ship_sound_listener_update(ShipSoundState *sound, ShipSoundSpatial *spatial,
                                const ShipSoundGeometry *geometry, unsigned column,
                                ShipCountdown countdown, int32_t initial_balance,
                                int32_t phase_right)
{
    const ViewCamera *camera = geometry->racers[geometry->selected[column]].camera;
    int32_t balance = initial_balance;
    for (unsigned row = 12; row < 32; ++row) {
        if (spatial->source[row].sample == -1) continue;
        const VECTOR *p = &geometry->positions[row];
        VECTOR midpoint = {
            (int32_t)((uint32_t)p->vx + (uint32_t)camera->object->x) >> 1,
            (int32_t)((uint32_t)p->vy + (uint32_t)camera->object->y) >> 1,
            (int32_t)((uint32_t)p->vz + (uint32_t)camera->object->z) >> 1, 0};
        int32_t volume = 0;
        if (midpoint.vx >= -32767 && midpoint.vx <= 32767 &&
            midpoint.vy >= -32767 && midpoint.vy <= 32767 &&
            midpoint.vz >= -32767 && midpoint.vz <= 32767) {
            int32_t left = (int32_t)(12287u - (uint32_t)ship_sound_distance(midpoint));
            if (left < 0) left = 0;
            int32_t right = left, angle = folded_angle(camera, midpoint);
            left = (int32_t)((uint32_t)left + (uint32_t)((int32_t)((uint32_t)left * (uint32_t)angle) >> 11)) >> 5;
            right = (int32_t)((uint32_t)right - (uint32_t)((int32_t)((uint32_t)right * (uint32_t)angle) >> 11)) >> 5;
            volume = (left + right) >> 1;
            if (volume > 230) volume = 230;
            balance = 15;
            if (left > 0 && right > 0) {
                if (left > 230) left = 230;
                if (right > 230) right = 230;
                balance = ((((left << 8) / (left + right)) << 5) >> 6) - 49;
            }
            if (balance < 0) balance = 0;
            if (balance > 30) balance = 30;
            balance = 30 - balance;
            if (volume < 0) volume = 0;
        }
        phase_right = ship_sound_spatial_update(sound, spatial, row, column,
            255, 15, (uint8_t)balance, (int16_t)volume, countdown, phase_right);
    }
}

int32_t ship_sound_ship_update(ShipSoundState *sound, ShipSoundSpatial *spatial,
                            ShipSoundGeometry *geometry, unsigned column,
                            unsigned ship_index, int32_t voice, unsigned row,
                            int16_t scale, int32_t phase_right)
{
    const Racer *racer = &geometry->racers[geometry->selected[column]];
    const ViewCamera *camera = racer->camera;
    const Ship *ship = &geometry->ships[ship_index];
    int32_t pitch = (int32_t)((uint32_t)ship->speed + ((uint32_t)(int32_t)ship->thrust_scalar << 6)) >> 9;
    ShipSoundTracking *tracking = &geometry->tracking[column];
    if (tracking->previous_handler != racer->f39c) tracking->changed = 1;
    if (tracking->changed == 1) return phase_right;
    VECTOR midpoint = {
        (int32_t)((uint32_t)ship->pos.vx + (uint32_t)tracking->previous_position[0]) >> 2,
        (int32_t)((uint32_t)ship->pos.vy + (uint32_t)tracking->previous_position[1]) >> 2,
        (int32_t)((uint32_t)ship->pos.vz + (uint32_t)tracking->previous_position[2]) >> 2, 0};
    int32_t distance = ship_sound_distance(midpoint);
    VECTOR future = {
        (int32_t)((uint32_t)ship->pos.vx + (uint32_t)(ship->vel.vx >> 6) + (uint32_t)camera->object->x) >> 2,
        (int32_t)((uint32_t)ship->pos.vy + (uint32_t)(ship->vel.vy >> 6) + (uint32_t)camera->object->y) >> 2,
        (int32_t)((uint32_t)ship->pos.vz + (uint32_t)(ship->vel.vz >> 6) + (uint32_t)camera->object->z) >> 2, 0};
    int32_t delta = (int32_t)((uint32_t)ship_sound_distance(future) - (uint32_t)distance) >> 2;
    pitch = (int16_t)((uint32_t)pitch - (uint32_t)delta);
    int32_t left = (int32_t)(3000u - (uint32_t)distance), right = left;
    if (left < 0) left = 0;
    if (right < 0) right = 0;
    int32_t angle = folded_angle(camera, midpoint);
    left = (int32_t)((uint32_t)left + (uint32_t)((int32_t)((uint32_t)left * (uint32_t)angle) >> 11));
    right = (int32_t)((uint32_t)right - (uint32_t)((int32_t)((uint32_t)right * (uint32_t)angle) >> 11));
    left = (int32_t)((uint32_t)left * (uint32_t)(int32_t)scale) >> 19;
    right = (int32_t)((uint32_t)right * (uint32_t)(int32_t)scale) >> 19;
    int32_t balance = 15;
    if (left > 0 && right > 0) {
        if (left > 230) left = 230;
        if (right > 230) right = 230;
        balance = ((((left << 8) / (left + right)) << 5) >> 6) - 49;
    }
    if (balance < 0) balance = 0;
    if (balance > 30) balance = 30;
    int32_t average = (int32_t)((uint32_t)left + (uint32_t)right) >> 1;
    average &= 255;
    /* Pan's intermediate secondary-left write is overwritten by the final
     * volume commit before any SDK call/callback. Only secondary right stays
     * live; pitch supplies the final fixed-phase left scalar below. */
    ship_sound_pan(sound, (uint32_t)voice, 30-balance, (ShipSoundPhase){0,phase_right});
    int32_t level = average*3;
    if (level > 230) level = 230;
    level -= level >> 2;
    int16_t slot = (int16_t)voice;
    ship_sound_pitch(sound, (uint32_t)(int32_t)slot, pitch+113);
    return ship_sound_spatial_volume(sound, spatial, slot, (int16_t)level, row, column,
                              (ShipSoundPhase){(int32_t)0x801d0000u,phase_right}).right;
}

/* Retail 801363f4, 8013665c, 8013670c.
 * Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "sound_spatial.h"

void ship_sound_spatial_reset(ShipSoundSpatial *spatial)
{
    for (unsigned row = 4; row < 32; ++row) {
        spatial->source[row] = (ShipSoundSource){-1, 0x2000};
        spatial->slot[row][0] = spatial->slot[row][1] = -1;
    }
    spatial->source[4] = (ShipSoundSource){23, 8000};
    spatial->source[5] = (ShipSoundSource){11, 24000};
    spatial->source[6] = (ShipSoundSource){8, 7000};
    spatial->source[7] = (ShipSoundSource){12, 8192};
    spatial->source[8] = (ShipSoundSource){2, 12000};
    spatial->source[9] = (ShipSoundSource){13, 12000};
    spatial->source[11] = (ShipSoundSource){21, 6000};
}

ShipSoundPhase ship_sound_spatial_volume(ShipSoundState *sound, ShipSoundSpatial *spatial,
                               int16_t slot, int16_t level, unsigned row,
                               unsigned column, ShipSoundPhase phase)
{
    spatial->target[row][column] = level;
    int32_t current = spatial->current[row][column];
    if ((int32_t)level - current >= 17) current += 16;
    else if (current - (int32_t)level >= 17) current -= 16;
    else current = level;
    spatial->current[row][column] = (int16_t)current;
    return ship_sound_volume(sound, (uint32_t)(int32_t)slot, (uint8_t)current, phase);
}

int32_t ship_sound_spatial_update(ShipSoundState *sound, ShipSoundSpatial *spatial,
                               unsigned row, unsigned column, int32_t pitch,
                               uint8_t pan_second, uint8_t pan, int16_t level,
                               ShipCountdown countdown, int32_t phase_right)
{
    if (level == -1) {
        spatial->current[row][column] = spatial->target[row][column] = 0;
        int32_t slot = spatial->slot[row][column];
        if (slot != -1) {
            spatial->slot[row][column] = -1;
            /* This caller leaves its row in retail t2 on both stop paths. */
            ship_sound_stop(sound, (uint32_t)slot, row);
        }
        return phase_right;
    }
    if (countdown == SHIP_COUNTDOWN_MUTED) {
        return phase_right;
    }
    spatial->target[row][column] = level;
    int32_t current = level == 255 ? level : spatial->current[row][column];
    if ((int32_t)level - current >= 17) current += 16;
    else if (current - (int32_t)level >= 17) current -= 16;
    else current = level;
    spatial->current[row][column] = (int16_t)current;
    int32_t slot = spatial->slot[row][column];
    /* Retail path: 3/4 silent without/with a stop, 5 live slot, 6 play, 7 row
     * below 4, 8 row without a source sample. */
    uint32_t path = current == 0 ? 3 + (slot != -1) : slot != -1 ? 5 : row < 4 ? 7 :
                    spatial->source[row].sample == -1 ? 8 : 6;
    if (current == 0) {
        if (slot != -1) {
            spatial->slot[row][column] = -1;
            ship_sound_stop(sound, (uint32_t)slot, row);
        }
        return phase_right;
    }
    /* MIPS MULT retains only LO before arithmetic shift; unsigned multiply
     * makes the wrap defined without depending on signed-overflow flags. */
    uint32_t product = (uint32_t)current * (uint32_t)spatial->source[row].gain;
    int32_t volume = (int32_t)product >> 13;
    if (path == 6) {
        unsigned sample = (unsigned)spatial->samples[spatial->source[row].sample];
        spatial->slot[row][column] = ship_sound_play_protected(sound, sample,
            (uint8_t)volume, pan, pan_second, pitch, 0,
            (ShipSoundPhase){pan, phase_right});
        return phase_right;
    }
    ShipSoundPhase phase = {pan, phase_right};
    ship_sound_pan(sound, (uint32_t)slot, pan, phase);
    ship_sound_pan_second(sound, (uint32_t)slot, pan_second, phase);
    ship_sound_pitch(sound, (uint32_t)slot, pitch);
    /* On a valid enabled slot, retail pitch leaves LUI 0x801d in t5. Only
     * fixed-phase dual modes observe that scalar in the following commit;
     * it is not a host pointer and requires no mapped guest address. */
    phase.left = (int32_t)0x801d0000u;
    return ship_sound_volume(sound, (uint32_t)slot, (uint8_t)volume, phase).right;
}

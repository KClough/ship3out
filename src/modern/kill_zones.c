/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "race_rules.h"
#include "racer_effects.h"

static void kill_zone_sound(const ShipKillZones *in, int32_t index, int16_t level)
{
    if (ship_racer_type_zero_mode_one(in->racers, index))
        (void)ship_sound_spatial_update(in->sound, in->spatial, 6, index != in->viewed,
                                        0x100, 15, 15, level, in->countdown, 0);
}

void ship_kill_zones(const ShipKillZones *in)
{
    const bool pal_update = in->burst->step.phase == 0;
    for (int32_t i = 0; i < 15; ++i) {
        const Ship *ship = &in->ships[i];
        if (!(ship->flags_ec & 0x8000)) {
            const TrackFace *face = &in->circuit->faces[ship->section->face];
            while (!(face->flags & 1)) ++face;
            if (face->flags & 0x40) {
                if (pal_update) {
                    kill_zone_sound(in, i, 0xfe);
                    ship_damage(in->damage, 0x80, i, 0);
                }
                ship_effect_debris_burst(in->debris, in->random_state, in->burst, i);
                continue;
            }
        }
        if (pal_update) kill_zone_sound(in, i, -1);
    }
}

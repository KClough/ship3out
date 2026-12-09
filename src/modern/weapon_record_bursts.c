/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "race_rules.h"

void ship_weapon_record_bursts(CallbackRecord records[15], ShipParticleStorage *particles,
                               uint32_t *random_state, SceneWallPlane *scene_impacts)
{
    for (unsigned i = 0; i < 15; ++i) {
        CallbackRecord *record = &records[i];
        if (record->active != -1 && record->active != -2) continue;
        const VECTOR position = {record->x, record->y, record->z, record->pos_pad};
        const uint32_t free_slots = particles->free_count;
        ship_effect_particle_burst(particles, random_state, &position, record->section);
        if (scene_impacts) {
            for (uint32_t f = particles->free_count; f < free_slots; f++)
                particles->walls[particles->free_indices[f]] = scene_impacts[i];
            scene_impacts[i] = (SceneWallPlane){0};
        }
        record->active = 0;
    }
}

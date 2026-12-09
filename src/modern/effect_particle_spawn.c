/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"

void ship_effect_particle_spawn(ShipParticleStorage *storage, uint32_t *random_state,
                                uint8_t id, const VECTOR *position,
                                const VECTOR *velocity, const VECTOR *acceleration,
                                uint32_t color, uint32_t progress_rate, uint32_t size,
                                uint32_t size_delta, uint32_t spin, Section *section)
{
    if (storage->free_count == 0)
        return;
    uint32_t index = storage->free_indices[--storage->free_count];
    ParticleRecord *record = &storage->records[index].body;
    storage->walls[index] = (SceneWallPlane){0};
    ++storage->lifetimes[index];
    record->data0 = position->vx;
    record->data1 = position->vy;
    record->data2 = position->vz;
    record->velocity_x = (uint16_t)velocity->vx;
    record->velocity_y = (uint16_t)velocity->vy;
    record->velocity_z = (uint16_t)velocity->vz;
    record->acceleration_x = (uint16_t)acceleration->vx;
    record->acceleration_y = (uint16_t)acceleration->vy;
    record->acceleration_z = (uint16_t)acceleration->vz;
    record->progress = 0;
    record->progress_rate = progress_rate;
    record->id = id;
    record->stack_arg0 = size;
    record->src_word = color;
    record->stack_arg1 = size_delta;
    record->rotation = ship_effect_random(random_state) & 4095;
    record->spin = spin;
    record->active = 1;
    record->section = section;
}

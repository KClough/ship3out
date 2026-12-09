/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"

void ship_effect_particle_sequence(ShipParticleStorage *storage, uint8_t id,
                                   const VECTOR *position, uint32_t color,
                                   uint32_t size, uint32_t size_delta,
                                   Section *section, bool long_sequence)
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
    record->velocity_x = record->velocity_y = record->velocity_z = 0;
    record->acceleration_x = record->acceleration_y = record->acceleration_z = 0;
    record->progress = record->progress_rate = 0;
    record->id = id;
    record->stack_arg0 = size;
    record->rotation = record->spin = 0;
    record->stack_arg1 = size_delta;
    record->kind = long_sequence ? 15 : 7;
    record->src_word = color;
    record->section = section;
    record->active = 1;
}

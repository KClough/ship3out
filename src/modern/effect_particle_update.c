/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"

void ship_effect_particle_update(ShipParticleStorage *storage)
{
    for (unsigned i = 0; i < 31; ++i) {
        ParticleRecord *record = &storage->records[i].body;
        if (record->active == 0)
            continue;
        if ((uint32_t)(record->id - 3) < 2) {
            if (--record->kind == 0)
                record->active = 0;
        } else {
            record->progress += record->progress_rate;
            if (record->progress >= 4096 && record->progress <= INT32_MAX)
                record->active = 0;
        }
        if (record->active == 0)
            continue;
        uint16_t ax = record->acceleration_x, ay = record->acceleration_y, az = record->acceleration_z;
        int32_t vx = record->velocity_x + ax;
        int32_t vy = record->velocity_y + ay;
        int32_t vz = record->velocity_z + az;
        record->data0 += (int16_t)vx;
        record->data1 += (int16_t)vy;
        record->data2 += (int16_t)vz;
        record->velocity_x = (uint16_t)(vx - ((int16_t)vx >> 6));
        record->velocity_y = (uint16_t)(vy - ((int16_t)vy >> 6));
        record->velocity_z = (uint16_t)(vz - ((int16_t)vz >> 6));
        record->acceleration_x = (uint16_t)(ax - ((int16_t)ax >> 1));
        record->acceleration_y = (uint16_t)(ay - ((int16_t)ay >> 1));
        record->acceleration_z = (uint16_t)(az - ((int16_t)az >> 1));
        record->stack_arg0 += record->stack_arg1;
    }
}

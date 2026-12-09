/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "backdrop_simulation.h"
#include "effects.h"
void ship_backdrop_object_respawn(BackdropState *state, uint32_t *random_state,
                                  unsigned group, unsigned index)
{
    BackdropObject *object = &state->objects[group][index];
    unsigned variant = (unsigned)object->variant + (group & 1);
    if (group & 1) {
        object->flag_50 = variant != 1;
        object->flag_54 = variant != 2;
    } else {
        object->flag_50 = variant != 2;
        object->flag_54 = variant != 1;
    }
    const VECTOR *position = &state->groups[group].position[variant];
    const VECTOR *spread = &state->groups[group].delta[variant];
    object->start.vx = position->vx;
    object->start.vy = position->vy;
    object->start.vz = position->vz;
    object->end.vx = (int32_t)((uint32_t)position->vx + (uint32_t)spread->vx);
    object->end.vy = (int32_t)((uint32_t)position->vy + (uint32_t)spread->vy);
    object->end.vz = (int32_t)((uint32_t)position->vz + (uint32_t)spread->vz);
    object->p0.vx = object->start.vx;
    object->p0.vy = (int32_t)((uint32_t)object->start.vy + 256);
    object->p0.vz = object->start.vz;
    object->p1.vx = object->end.vx;
    object->p1.vy = (int32_t)((uint32_t)object->end.vy + 256);
    object->p1.vz = object->end.vz;
    object->vx = 0; object->vy = 16; object->vz = 0;
    object->life = (ship_effect_random(random_state) & 15) + 24;
}

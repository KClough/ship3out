/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "backdrop_simulation.h"
#include "backdrop_storage.h"
void ship_backdrop_update(BackdropState *state, uint32_t *random_state,
                          const ViewObject *camera, ShipBackdropLifetimes *lifetimes)
{
    for (int32_t group = 0; group < state->group_count; ++group) {
        const VECTOR *origin = &state->groups[group].origin;
        int32_t x = (int32_t)((uint32_t)origin->vx + (uint32_t)camera->x);
        int32_t y = (int32_t)((uint32_t)origin->vy + (uint32_t)camera->y);
        int32_t z = (int32_t)((uint32_t)origin->vz + (uint32_t)camera->z);
        state->flags[group] = x >= INT16_MIN && x <= INT16_MAX &&
                              y >= INT16_MIN && y <= INT16_MAX &&
                              z >= INT16_MIN && z <= INT16_MAX;
        if (!state->flags[group]) continue;
        for (int32_t i = 0; i < state->sprite_count; ++i) {
            BackdropSprite *sprite = &state->sprites[group][i];
            sprite->vy = (int16_t)((uint16_t)sprite->vy + 6u);
            sprite->x = (int32_t)((uint32_t)sprite->x + (uint32_t)(int32_t)sprite->vx);
            sprite->y = (int32_t)((uint32_t)sprite->y + (uint32_t)(int32_t)sprite->vy);
            sprite->z = (int32_t)((uint32_t)sprite->z + (uint32_t)(int32_t)sprite->vz);
            --sprite->life;
            if (!sprite->life) {
                if (lifetimes) ++lifetimes->sprites[group][i];
                ship_backdrop_sprite_respawn(state, random_state, group, (unsigned)i);
            }
        }
        for (int32_t i = 0; i < state->object_count; ++i) {
            BackdropObject *object = &state->objects[group][i];
            object->vy = (int32_t)((uint32_t)object->vy + 3u);
            object->p0.vx = (int32_t)((uint32_t)object->p0.vx + (uint32_t)object->vx);
            object->p0.vy = (int32_t)((uint32_t)object->p0.vy + (uint32_t)object->vy);
            object->p0.vz = (int32_t)((uint32_t)object->p0.vz + (uint32_t)object->vz);
            object->p1.vx = (int32_t)((uint32_t)object->p1.vx + (uint32_t)object->vx);
            object->p1.vy = (int32_t)((uint32_t)object->p1.vy + (uint32_t)object->vy);
            object->p1.vz = (int32_t)((uint32_t)object->p1.vz + (uint32_t)object->vz);
            object->life = (int32_t)((uint32_t)object->life - 1u);
            object->fade = object->life < 16 ? object->life : 16;
            if (!object->life) {
                if (lifetimes) ++lifetimes->objects[group][i];
                ship_backdrop_object_respawn(state, random_state, group, (unsigned)i);
            }
        }
    }
}

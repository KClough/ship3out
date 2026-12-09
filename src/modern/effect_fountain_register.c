/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "event_scene.h"
#include "model_geometry.h"
void ship_effect_fountain_register(BackdropState *state, const ObjectHeader *object)
{
    SVECTOR vertices[4], center;
    ship_model_vertices(&object->list, 2, vertices, &center);
    const TransformObject *transform = object->transform;
    const uint32_t position[3] = {(uint32_t)transform->local_tx,
                                  (uint32_t)transform->local_ty,
                                  (uint32_t)transform->local_tz};
    BackdropGroup *group = &state->groups[state->group_count];
    group->origin.vx = (int32_t)(position[0] + (uint32_t)(int32_t)center.vx);
    group->origin.vy = (int32_t)(position[1] + (uint32_t)(int32_t)center.vy);
    group->origin.vz = (int32_t)(position[2] + (uint32_t)(int32_t)center.vz);
    for (unsigned i = 0; i < 4; ++i) {
        group->position[i].vx = (int32_t)(position[0] + (uint32_t)(int32_t)vertices[i].vx);
        group->position[i].vy = (int32_t)(position[1] + (uint32_t)(int32_t)vertices[i].vy);
        group->position[i].vz = (int32_t)(position[2] + (uint32_t)(int32_t)vertices[i].vz);
    }
    static const unsigned first[4] = {1,3,0,2}, second[4] = {0,1,2,3};
    for (unsigned i = 0; i < 4; ++i) {
        group->delta[i].vx = (int32_t)vertices[first[i]].vx - vertices[second[i]].vx;
        group->delta[i].vy = (int32_t)vertices[first[i]].vy - vertices[second[i]].vy;
        group->delta[i].vz = (int32_t)vertices[first[i]].vz - vertices[second[i]].vz;
    }
    ++state->group_count;
}

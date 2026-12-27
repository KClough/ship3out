/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "rescue_droid.h"
#include "effects.h"
#include "transform_ops.h"
#include "scene_record.h"

bool ship_droid_pose(const Racer *racer, ShipModelPose *pose)
{
    const ShipDroid *droid = &racer->droid;
    if (droid->state != 2 && droid->state != 3) return false;
    ObjectHeader *model = racer->droid_model;
    TransformObject *transform = model->transform;
    ship_view_position((ViewObject *)transform, droid->pos.vx, droid->pos.vy, droid->pos.vz);
    ship_effect_rotation((MATRIX *)transform, (ViewObject *)transform, droid->yaw, droid->pitch,
                         droid->roll);
    pose->node = model;
    pose->local = *(const MATRIX *)transform;
    return true;
}

void ship_droid_model(ShipGameRenderer *game, ShipModelQueue *queue, const ShipModelPose *pose, unsigned index)
{
    const int32_t *t = pose->local.t;
    const bool record = ship_scene_on && ship_scene_in_range(t[0], t[1], t[2]);
    ship_model_queue_pose(game, queue, pose, 0, record ? SCENE_OWNER_DROID + index : 0);
}

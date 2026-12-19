/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "rescue_droid.h"
#include "effects.h"
#include "transform_ops.h"
#include "scene_record.h"

ShipEventResult ship_droid_advance(const ShipEventContext *context, EventScript *script,
                                   Racer racers[15], ShipDroidModelVisitor visit, void *user)
{
    const ShipEventResult result = ship_event_dispatch(context, script);
    if (result != SHIP_EVENT_OK) return result;
    for (unsigned i = 0; i < 15; ++i) {
        const ShipDroid *droid = &racers[i].droid;
        if (droid->state != 2 && droid->state != 3) continue;
        ObjectHeader *node = racers[i].droid_model;
        TransformObject *transform = node->transform;
        ship_view_position((ViewObject *)transform, droid->pos.vx, droid->pos.vy, droid->pos.vz);
        ship_effect_rotation((MATRIX *)transform, (ViewObject *)transform, droid->yaw, droid->pitch,
                             droid->roll);
        if (visit) visit(user, &racers[i], i);
    }
    return SHIP_EVENT_OK;
}

typedef struct {
    ShipGameRenderer *game;
    ShipModelQueue *queue;
} DroidModels;

static void droid_model(void *user, const Racer *racer, unsigned i)
{
    const DroidModels *models = user;
    const VECTOR *pos = &racer->droid.pos;
    const bool record = ship_scene_on && ship_scene_in_range(pos->vx, pos->vy, pos->vz);
    ship_model_queue_push(models->game, models->queue, racer->droid_model, 0, 0,
                          record ? SCENE_OWNER_DROID + i : 0);
}

ShipEventResult ship_droid_draw(const ShipEventContext *context, EventScript *script,
                                Racer racers[15], ShipGameRenderer *game, ShipModelQueue *queue)
{
    DroidModels models = {game, queue};
    return ship_droid_advance(context, script, racers, droid_model, &models);
}

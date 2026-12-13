/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "record_models.h"
#include "weapon_dispatch.h"
#include "effects.h"
#include "game_renderer_internal.h"
#include "transform_ops.h"
#include "ship_abort.h"
#include "model_instances.h"

void ship_record_model_draw(CallbackRecord *record, const ShipWeapons *weapons)
{
    if (record->scene_slot < 0)
        return;
    if (record->scene_slot > 91)
        abort(); /* past the 92 scene entries */
    ObjectHeader *node = weapons->entries[record->scene_slot].node;
    TransformObject *transform = node->transform;
    ship_view_position((ViewObject *)transform, record->x, record->y, record->z);
    ship_effect_rotation((MATRIX *)transform, (ViewObject *)transform, record->angle_x,
                         record->angle_y, record->angle_z);
    const uint32_t owner = ship_weapon_scene_owner(weapons, record);
    if (ship_scene_on && !ship_scene_classic && owner) {
        SceneInstance instance = { .owner = owner, .mode = SCENE_MODEL_ORIENTED,
            .translation = { record->x, record->y, record->z } };
        const MATRIX *pose = (const MATRIX *)transform;
        for (unsigned k = 0; k < 9; k++) instance.rotation[k] = pose->m[k / 3][k % 3];
        const int32_t velocity[3] = {record->vel_x, record->vel_y, record->vel_z};
        const unsigned drag = record->callback == ship_targeted_missile_update ? 2 : 6;
        for (unsigned a = 0; a < 3; a++) {
            const int32_t v = (int32_t)((uint32_t)velocity[a] + record->dir[a]);
            instance.travel[a] = (int32_t)((uint32_t)v - (v >> drag));
        }
        /* PAL 2X-8X: the missiles' shared red pulse ramps to the shade the
         * next update writes (to be validated). */
        const ShipModelLater later = {
            .records = weapons->step.count > 1 ? ship_model_shade_pulse_later(&node->list) : NULL};
        ship_game_model_detail(&node->list, &instance, NULL, later.records ? &later : NULL);
        /* The floor it rides above may not hide it. */
        if (weapons->missile) ship_scene_floor_contacts(owner, record->section, weapons->missile->circuit);
    }
    ship_model_queue_push(weapons->game, weapons->queue, node, 0, 0, ship_scene_classic ? owner : 0);
}

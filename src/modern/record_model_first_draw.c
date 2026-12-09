/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "record_models.h"
#include "weapon_dispatch.h"
#include "effects.h"
#include "transform_ops.h"
#include "game_renderer_internal.h"
#include "model_instances.h"

void ship_record_model_first_draw(CallbackRecord *record, const ShipWeapons *weapons)
{
    ObjectHeader *node = weapons->entries[0].node;
    TransformObject *transform = node->transform;
    ship_view_position((ViewObject *)transform, record->x, record->y, record->z);
    ship_effect_rotation((MATRIX *)transform, (ViewObject *)transform, record->angle_x,
                         record->angle_y, 0);
    ship_model_queue_push(weapons->game, weapons->queue, node, 0, 0, ship_weapon_scene_owner(weapons, record));
    /* PAL 2X-8X: the shared homing model's red pulse ramps to the shade the
     * next update writes (to be validated). */
    const uint8_t *next = ship_scene_on && weapons->step.count > 1 ? ship_model_shade_pulse_later(&node->list) : NULL;
    if (next) ship_model_queue_later(weapons->queue, &(ShipModelLater){ .records = next });
}

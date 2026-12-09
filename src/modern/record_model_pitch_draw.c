/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "record_models.h"
#include "weapon_dispatch.h"
#include "effects.h"
#include "transform_ops.h"
#include "ship_abort.h"
#include "game_renderer_internal.h"
#include "model_instances.h"

void ship_record_model_pitch_draw(CallbackRecord *record, const ShipWeapons *weapons)
{
    if (record->scene_slot < 0)
        return;
    if (record->scene_slot > 91)
        abort(); /* past the 92 scene entries */
    ObjectHeader *node = weapons->entries[record->scene_slot].node;
    TransformObject *transform = node->transform;
    ship_effect_rotation((MATRIX *)transform, (ViewObject *)transform, record->angle_x, 0, 0);
    ship_view_position((ViewObject *)transform, record->x, record->y, record->z);
    ship_model_queue_push(weapons->game, weapons->queue, node, 0, 0, ship_weapon_scene_owner(weapons, record));
    /* PAL 2X-8X: the mines' shared red pulse ramps to the shade the next
     * update writes (to be validated). */
    const uint8_t *next = ship_scene_on && weapons->step.count > 1 ? ship_model_shade_pulse_later(&node->list) : NULL;
    if (next) ship_model_queue_later(weapons->queue, &(ShipModelLater){ .records = next });
}

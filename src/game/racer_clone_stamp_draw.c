/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "record_models.h"
#include "weapon_dispatch.h"
#include "effects.h"
#include "model_instances.h"
#include "transform_ops.h"
#include <stdbool.h>
#include "ship_abort.h"

void ship_racer_clone_stamp_draw(CallbackRecord *record, const ShipWeapons *weapons)
{
    if (record->scene_slot < 0 || record->scene_slot > 91 || record->ship_index > 14)
        abort(); /* past the 92 scene entries or the 15 ships */
    const Ship *ship = &weapons->ships[record->ship_index];
    ObjectHeader *node = weapons->entries[record->scene_slot].node;
    TransformObject *transform = node->transform;
    ship_view_position((ViewObject *)transform, record->x, record->y, record->z);
    ship_effect_rotation((MATRIX *)transform, (ViewObject *)transform, ship->angle[0],
                         ship->angle[1], ship->angle[2]);
    const bool timed = weapons->timers5[record->ship_index] != 0;
    const int16_t flash = (int16_t)weapons->timers11[record->ship_index];
    const bool stamped =
        !(timed && (weapons->control & 4)) &&
        ship_model_texture_stamp(&node->list, flash,
                                 weapons->control, weapons->stamp_base, weapons->textures,
                                 weapons->texture_count) != 0;
    const bool own_view = (ship->flags & 4) && record->ship_index == weapons->viewed_ship;
    if (stamped && !own_view)
        *weapons->output = (ShipWeaponOutput){.kind = SHIP_WEAPON_REFLECTOR, .node = node};
}

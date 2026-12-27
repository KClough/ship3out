/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "record_models.h"
#include "weapon_dispatch.h"
#include "animation_assets.h"
#include "effects.h"
#include "transform_ops.h"
#include "ship_abort.h"

void ship_racer_clone_animate_draw(CallbackRecord *record, const ShipWeapons *weapons)
{
    if (record->scene_slot < 0 || record->scene_slot > 91 || record->ship_index > 14)
        abort(); /* past the 92 scene entries or the 15 ships */
    const Ship *ship = &weapons->ships[record->ship_index];
    ObjectHeader *node = weapons->entries[record->scene_slot].node;
    TransformObject *transform = node->transform;
    ship_view_position((ViewObject *)transform, record->x, record->y, record->z);
    ship_effect_rotation((MATRIX *)transform, (ViewObject *)transform, ship->angle[0],
                         ship->angle[1], ship->angle[2]);
    ship_material_animate(&node->list, (int16_t)weapons->timers5[record->ship_index],
                          (int32_t)weapons->control, weapons->animate_base, weapons->textures,
                          weapons->texture_count);
    *weapons->output = (ShipWeaponOutput){.kind = SHIP_WEAPON_SHIELD, .node = node};
}

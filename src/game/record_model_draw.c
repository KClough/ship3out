/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "record_models.h"
#include "weapon_dispatch.h"
#include "effects.h"
#include "transform_ops.h"
#include "ship_abort.h"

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
    *weapons->output = (ShipWeaponOutput){
        .kind = record->callback == ship_targeted_missile_update ? SHIP_WEAPON_TARGETED_MISSILE : SHIP_WEAPON_MISSILE,
        .node = node};
}

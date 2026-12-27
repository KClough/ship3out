/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "record_models.h"
#include "weapon_dispatch.h"
#include "effects.h"
#include "transform_ops.h"

void ship_record_model_first_draw(CallbackRecord *record, const ShipWeapons *weapons)
{
    ObjectHeader *node = weapons->entries[0].node;
    TransformObject *transform = node->transform;
    ship_view_position((ViewObject *)transform, record->x, record->y, record->z);
    ship_effect_rotation((MATRIX *)transform, (ViewObject *)transform, record->angle_x,
                         record->angle_y, 0);
    *weapons->output = (ShipWeaponOutput){.kind = SHIP_WEAPON_PULSE, .node = node};
}

/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "record_models.h"
#include "transform_ops.h"
#include "weapon_dispatch.h"

void ship_gate_hazard_draw(CallbackRecord *record, const ShipWeapons *weapons)
{
    (void)record;
    const Position *gate = weapons->gate_hazard->gate;
    ObjectHeader *node = weapons->entries[1].node;
    ship_view_position((ViewObject *)node->transform, gate->grid[4].vx, gate->grid[4].vy,
                       gate->grid[4].vz);
    *weapons->output = (ShipWeaponOutput){.kind = SHIP_WEAPON_GATE, .node = node};
}

/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "record_models.h"
#include "transform_ops.h"
#include "weapon_dispatch.h"

void ship_gate_hazard_draw(CallbackRecord *record, const ShipWeapons *weapons)
{
    const Position *gate = weapons->gate_hazard->gate;
    ObjectHeader *node = weapons->entries[1].node;
    ship_view_position((ViewObject *)node->transform, gate->grid[4].vx, gate->grid[4].vy,
                       gate->grid[4].vz);
    if (weapons->present) weapons->present->gate(weapons, record, node);
}

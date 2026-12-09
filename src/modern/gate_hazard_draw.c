/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "record_models.h"
#include "model_instances.h"
#include "transform_ops.h"
#include "weapon_dispatch.h"

void ship_gate_hazard_draw(CallbackRecord *record, const ShipWeapons *weapons)
{
    const Position *gate = weapons->gate_hazard->gate;
    ObjectHeader *node = weapons->entries[1].node;
    ship_view_position((ViewObject *)node->transform, gate->grid[4].vx, gate->grid[4].vy,
                       gate->grid[4].vz);
    ship_model_queue_push(weapons->game, weapons->queue, node, 0, 0, SCENE_OWNER_WEAPON + 1);
    if (ship_scene_on) {
        /* PAL 2X-8X: the wall's light ramps to the pulse the next update
         * writes at the record's current life (to be validated). */
        static ShipModelScratch scratch;
        VariableRecordList next = ship_model_records_scratch(&node->list, &scratch);
        ship_model_light_pulse(&next, record->active);
        ship_model_queue_later(weapons->queue, &(ShipModelLater){ .records = scratch.bytes });
    }
}

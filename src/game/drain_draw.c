/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "effects.h"
#include "weapon_dispatch.h"
#include "weapon_drain.h"

void ship_drain_draw(CallbackRecord *record, const ShipWeapons *weapons)
{
    const unsigned target = record->kind_data[0];
    if (target > 14) abort(); /* retail reads past the 15 ships, phases and energies */
    if (weapons->present)
        weapons->present->marker(weapons->drain->effects, weapons->drain->markers, weapons->ships, target, 1);
}

/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <stddef.h>
#include "weapon_dispatch.h"

void ship_weapon_idle_launch(CallbackRecord *record, const ShipWeapons *weapons)
{
    (void)weapons;
    record->callback = ship_weapon_idle;
    record->notify = NULL;
}

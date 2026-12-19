/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "weapon_dispatch.h"

int32_t ship_weapon_notifies(const ShipWeapons *weapons, ShipHudPackets *hud)
{
    for (unsigned i = 0; i < 30; ++i) {
        CallbackRecord *record = &weapons->records[i];
        if (record->active <= 0) continue;
        if (record->notify != NULL) record->notify(record, weapons);
    }
    return ship_hud_flash_advance(hud);
}

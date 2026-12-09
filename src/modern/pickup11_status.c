/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "sound_game.h"
#include "weapon_dispatch.h"

void ship_pickup11_status_update(CallbackRecord *record, const ShipWeapons *weapons)
{
    Ship *ships = weapons->ships;
    int32_t *timers5 = weapons->timers5, *timers11 = weapons->timers11;
    const unsigned owner = record->ship_index;
    if (owner >= 15) abort();
    if (ship_status_countdown(record, weapons->racers, weapons->speed_scale, weapons->viewed,
                              weapons->sound, weapons->spatial, 11))
        ships[owner].flags_ec &= ~0x20000u;
    if (timers11[owner] > 0) timers11[owner] -= 8;
    if (timers5[owner] > 0) timers5[owner] -= 8;
    if (timers11[owner] < 0) timers11[owner] = 0;
    if (timers5[owner] < 0) timers5[owner] = 0;
    record->x = ships[owner].pos.vx;
    record->y = ships[owner].pos.vy;
    record->z = ships[owner].pos.vz;
}

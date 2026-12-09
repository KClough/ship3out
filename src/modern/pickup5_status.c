/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "sound_game.h"
#include "weapon_dispatch.h"

void ship_pickup5_status_update(CallbackRecord *record, const ShipWeapons *weapons)
{
    Ship *ships = weapons->ships;
    int32_t *timers5 = weapons->timers5, *timers11 = weapons->timers11;
    const unsigned owner = record->ship_index;
    if (owner >= 15) abort();
    if (timers11[owner] > 0) timers11[owner] -= 4;
    if (timers5[owner] > 0) timers5[owner] -= 4;
    if (timers11[owner] < 0) timers11[owner] = 0;
    if (timers5[owner] < 0) timers5[owner] = 0;
    const Ship *ship = &ships[owner];
    const int lead = (ship->flags & 4) != 0;
    record->x = (int32_t)((uint32_t)ship->pos.vx + (uint32_t)(lead ? ship->dir[0] >> 6 : 0));
    record->y = (int32_t)((uint32_t)ship->pos.vy + (uint32_t)(lead ? ship->dir[1] >> 6 : 0));
    record->z = (int32_t)((uint32_t)ship->pos.vz + (uint32_t)(lead ? ship->dir[2] >> 6 : 0));
    if (ship_status_countdown(record, weapons->racers, weapons->speed_scale, weapons->viewed,
                              weapons->sound, weapons->spatial, 5))
        ships[owner].flags &= ~0x4000u;
}

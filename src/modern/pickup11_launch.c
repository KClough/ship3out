/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "record_models.h"
#include "racer_effects.h"
#include "sound_game.h"
#include "weapon_dispatch.h"

void ship_pickup11_launch(CallbackRecord *record, const ShipWeapons *weapons)
{
    const unsigned owner = record->ship_index;
    if (owner > 14) abort(); /* the predicate reads past the 15 racers */
    const int heard = ship_racer_type_zero_mode_one(weapons->racers, (int32_t)owner);
    if (heard)
        ship_sound_spatial_update(weapons->sound, weapons->spatial, 11, owner != (uint32_t)weapons->viewed,
                                  0x100, 15, 15, 255, weapons->countdown, 0);
    Ship *ship = &weapons->ships[owner];
    ship->flags_ec |= 0x20000;
    record->callback = ship_pickup11_status_update;
    record->notify = ship_racer_clone_stamp_draw;
    weapons->timers11[owner] = 0;
    weapons->timers5[owner] = 0;
    record->section = ship->section;
    record->scene_slot = (int16_t)(owner + 76);
    record->x = ship->pos.vx;
    record->y = ship->pos.vy;
    record->z = ship->pos.vz;
}

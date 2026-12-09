/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <stdbool.h>
#include "ship_abort.h"
#include "pickup_install.h"
#include "racer_effects.h"
#include "ship_geometry.h"
#include "sound_effects.h"
#include "sound_game.h"
#include "track_wave.h"
#include "weapon_drain.h"
#include "weapon_mine.h"
#include "weapon_missile.h"
#include "weapon_projectile.h"

typedef void (*RecordHook)(CallbackRecord *, const ShipWeapons *);

static void install(const ShipWeapons *weapons, unsigned slot, RecordHook callback,
                    int16_t life, int32_t index, uint8_t kind)
{
    CallbackRecord *record = &weapons->records[slot];
    if (weapons->scene_lifetimes) ++weapons->scene_lifetimes[slot];
    if (weapons->installed) *weapons->installed |= 1u << slot;
    record->callback = callback;
    record->notify = NULL;
    record->active = life;
    record->ship_index = (uint8_t)index;
    record->kind = kind;
}

static bool type_zero(const ShipWeapons *weapons, int32_t index)
{
    if (index > 14)
        abort();
    return ship_racer_type_zero(weapons->racers, index);
}

static bool mode_one(const ShipWeapons *weapons, int32_t index)
{
    if (index > 14)
        abort();
    return ship_racer_type_zero_mode_one(weapons->racers, index);
}

/* Every effect here is mode 2, which never reads the phase. */
static void play(const ShipWeapons *weapons, int32_t id, int16_t volume)
{
    ship_sound_effect_play(weapons->sound, weapons->spatial, id, volume, 15, 15, 256, (ShipSoundPhase){0, 0});
}

void ship_pickup_install(Ship *ship, int32_t index, uint8_t pickup, const ShipPickupInstall *in)
{
    const ShipWeapons *weapons = in->weapons;
    const int32_t *durations = weapons->durations;
    int16_t count = 0;
    for (unsigned i = 0; i < 30; ++i) {
        CallbackRecord *record = &weapons->records[i];
        if (record->active != 0)
            continue;
        switch (pickup) {
        case 1:
            ship->pickup = 0;
            ship->autopilot_time_left = (int16_t)((uint32_t)durations[0] * 5u);
            ship->handler = in->autopilot;
            if (index < 0 || index > 14)
                abort();
            ship_boost_speed(weapons->ships, index);
            if (mode_one(weapons, index))
                play(weapons, 0x1a, 255);
            return;
        case 2:
        case 5:
        case 11:
        case 12: { /* E-PAK ("EP"): no effect seen in a single race */
            static const RecordHook hooks[] = {[2] = ship_shield_launch, [5] = ship_pickup5_launch,
                                               [11] = ship_pickup11_launch, [12] = ship_weapon_idle_launch};
            static const int8_t slots[] = {[2] = 1, [5] = 5, [11] = 9, [12] = -1};
            const int16_t life = slots[pickup] < 0 ? 0 : (int16_t)((uint32_t)durations[slots[pickup]] * 5u);
            install(weapons, i, hooks[pickup], life, index, pickup);
            ship->pickup = 0;
            if (mode_one(weapons, index))
                play(weapons, 0x1a, 255);
            return;
        }
        case 3:
            install(weapons, i, ship_drain_launch, (int16_t)((uint32_t)durations[2] * 5u), index, 3);
            ship->pickup = 0;
            if (type_zero(weapons, index))
                play(weapons, 0x11, 255);
            return;
        case 4:
            install(weapons, i, ship_homing_launch, (int16_t)((uint32_t)durations[3] * 5u), index, 4);
            ship->pickup = 0;
            return;
        case 8:
            if (*in->type8_taken)
                return;
            install(weapons, i, ship_weapon_projectile_launch, 6, index, 8);
            play(weapons, 0x12, 200);
            ship->pickup = 0;
            return;
        case 9: /* "FT" (chevron icon): no effect seen in a single race */
            install(weapons, i, ship_weapon_idle, 600, index, 9);
            ship->pickup = 0;
            return;
        case 10:
            install(weapons, i, ship_track_wave_launch, 6, index, 10);
            if (type_zero(weapons, index))
                play(weapons, 0x11, 255);
            ship->pickup = 0;
            return;
        case 13:
        case 14:
        case 15: {
            static const RecordHook hooks[] = {[13] = ship_missile_launch, [14] = ship_missile_launch_minus,
                                               [15] = ship_missile_launch_plus};
            ship->pickup = 0;
            const bool zero = type_zero(weapons, index);
            install(weapons, i, hooks[pickup], zero ? 1 : 6, index, 13);
            if (zero)
                play(weapons, 10, 150);
            return;
        }
        case 6:
            count = (int16_t)(count + 12);
            install(weapons, i, ship_mine_launch, count, index, 6);
            if (count >= 60) {
                ship->pickup = 0;
                return;
            }
            break;
        case 7: /* multi-missile ("MM"): two homing missiles */
            if (count == 2) {
                ship->pickup = 0;
                return;
            }
            record->kind_data[0] = (uint8_t)count;
            install(weapons, i, ship_targeted_missile_launch, (int16_t)(count * 16 + 1), index, 7);
            ++count;
            break;
        default:
            /* Retail keeps scanning; later free records only repeat this store. */
            ship->pickup = 0;
            return;
        }
    }
}

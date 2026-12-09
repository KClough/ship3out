/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include <stdbool.h>
#include "ship_abort.h"
#include "weapon_dispatch.h"

typedef void (*ShipCallback)(CallbackRecord *, const ShipWeapons *);

static uint32_t weapon_callbacks(const ShipWeapons *weapons, uint32_t slots)
{
    /* Other hooks keep their whole PAL update. */
    ShipWeapons whole = *weapons;
    whole.step = (ShipMotionStep){0};
    const bool split = weapons->step.count > 1 && weapons->flies;
    uint32_t flying = 0;
    for (; slots; slots &= slots - 1) {
        const unsigned i = __builtin_ctz(slots);
        CallbackRecord *record = &weapons->records[i];
        if (record->active <= 0) continue;
        if (record->callback == NULL) abort(); /* retail jumps to address 0 */
        const ShipCallback callback = record->callback;
        const bool phased = split && weapons->flies(callback);
        callback(record, phased ? weapons : &whole);
        if (phased && record->callback == callback && record->active > 0) flying |= 1u << i;
    }
    return flying;
}

void ship_weapon_callbacks(const ShipWeapons *weapons)
{
    const uint32_t flying = weapon_callbacks(weapons, (1u << 30) - 1);
    if (weapons->flying) *weapons->flying = flying;
}

void ship_weapon_births(const ShipWeapons *weapons, uint32_t installed)
{
    const uint32_t flying = weapon_callbacks(weapons, installed);
    *weapons->flying = (*weapons->flying & ~installed) | flying;
}

void ship_weapon_substep(const ShipWeapons *weapons, uint32_t flying)
{
    for (; flying; flying &= flying - 1) {
        CallbackRecord *record = &weapons->records[__builtin_ctz(flying)];
        if (record->active > 0 && weapons->flies(record->callback)) record->callback(record, weapons);
    }
}

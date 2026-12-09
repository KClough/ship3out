/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_RACER_DAMAGE_H
#define SHIP_MODERN_RACER_DAMAGE_H
#include <stdint.h>
#include "race_flags.h"
#include "racer.h"
#include "ship.h"
#include "sound_spatial.h"

/* Owners of every input 801562b8 reads. Racers, ships and the six counter
 * arrays are the actual fifteen-entry race arrays. */
typedef struct {
    Racer *racers;                  /* 801910e0: destroyed, feedback, f34c, f39c */
    Ship *ships;                    /* 801d7038: thrust, flags, cls */
    uint16_t racer_count;           /* 80198628, for ship_racers_disabled */
    int32_t walk_mode;              /* 801d1b80: 1 takes no damage */
    const RaceFlags *race_flags;    /* 8018ae34: zero_gate, shield_gate */
    int32_t challenge;              /* 80173340 */
    int32_t phase, target;          /* 80194b90, 80194b28 */
    int8_t thrust_control;          /* signed setup byte 8 (801d1b7c) */
    int32_t *fractions;             /* 801ea798: energy in 1/256 units */
    int32_t *energies;              /* 801ea75c */
    int32_t *wrecks;                /* 801e9da4 */
    int32_t *timers5;               /* 801e9d68 */
    int32_t *timers11;              /* 801e9e04 */
    int32_t *previous;              /* 801ea844: energy after the last call */
    /* 800ea0c8 bound by its owner, installed (not called) on a wreck. */
    void (*chase)(ViewCamera *, Racer *);
    ShipSoundState *sound;
    const ShipSoundSpatial *spatial;
    uint8_t energy_cheat;           /* 80175cd9: clear viewed energy after damage */
    uint8_t viewed_racer;           /* 801a5840->ship_index, read only with cheat */
} ShipDamage;
/* 801562b8: applies one damage event to racer index, which must be 0..14
 * (aborts otherwise, at the destroyed read). Destroyed racers, disabled
 * racers and walk mode 1 change nothing. A zero amount selects the weapon
 * table 80178368 by id and requests the id's feedback effect; any other
 * amount is used as given. Arithmetic wraps like the retail words. A class
 * scale read (all ids except 0x80 and 0x83) aborts for cls >= 8: retail
 * would read the separate word 80176218, and ship classes are 0..7.
 * energy_cheat clears viewed_racer's energy after fraction conversion and
 * before wreck/warning checks; fractions remain unchanged. A viewed racer
 * past 14 aborts only when the cheat clear is reached. The 0x4c low-energy
 * warning plays sound ID 37 through ship_sound_effect_play. */
void ship_damage(const ShipDamage *, int32_t id, int32_t index, int32_t amount);
#endif

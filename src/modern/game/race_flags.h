#ifndef RACE_FLAGS_H
#define RACE_FLAGS_H

#include <psyz/types.h>

/* Cheat-code flags set by FUN_80100094 (code, then its debug message):
 * 01 NOFEAR invunerability, 02 MIRROR, 03 ALLTRACK circuits, 04 PROTO bonus,
 * 05 PHANTOM, 06 ALLTNT tournaments, 07 ALLCNG challenges, 08 NOPAIN
 * hyperthrust, 09 UNLIMIT weapons, 0a NOWALLS, 0b COLLIDE collision,
 * 0c CRAFTS teams, 0d AXCEL white speed-ups, 0e DROIDS ships. */
typedef struct {
    u8 unlock_all; /* Nonzero: 800ff154 unlocks everything; NFE build status shows "[Cheat]". Only ever cleared. */
    u8 shield_gate;
    u8 unlock_cheats[6]; /* 93%: Bytes 1–5 unlock content; byte 0 is set by code 9. */
    u8 zero_gate;
    u8 unlimited_pickups; /* 95%: Unlimited pickup cheat toggle. */
    u8 height_gate;
    u8 collision_cheat; /* 95%: Collision cheat toggle. */
    u8 mirror_and_craft_cheats[2]; /* 95%: Mirror unlock and craft cheat, respectively. */
    u8 boosted_handling; /* 95%: Axcelerate cheat for track assets, handling, and HUD. */
    u8 unknown_0f; /* The frontend reset (800df8a4) clears all 16 bytes. */
} RaceFlags;

extern RaceFlags race_cheat_flags; /* Retail: DAT_8018ae34. */

#endif

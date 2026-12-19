/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_EXPANDING_BURST_H
#define SHIP_GAME_EXPANDING_BURST_H
#include "effects.h"
#include "billboards.h"
#include "callback.h"
#include "rand_record.h"

/* Retail inputs of 80155e40 besides the record, reached through
 * `ShipWeapons.burst` (weapon_dispatch.h). */
typedef struct {
    ShipEffects *effects;         /* GTE, and the 800f7024 surface glow */
    const Circuit *circuit;       /* DAT_801985d4, for 800f7024 */
    ShipBillboards *billboards;   /* 80141458 */
    const Racer *racers;          /* DAT_801910e0, for 8013491c */
    const RandomEntry *entries;   /* DAT_801ea880, 32 entries */
    uint8_t *alternation;         /* particle_render_alternation 801785c4 */
    uint32_t *random_state;       /* 80104aa0 */
    int32_t start;                /* DAT_801783c4 (DAT_8017839c[10]), retail 10 */
    int32_t length;               /* DAT_801783b8 (DAT_8017839c[7]), retail 15 */
} ShipExpandingBurst;

typedef struct {
    const TrackFace *face;
    int32_t multiplier, depth, size;
} ShipBurstSample;
void ship_effect_burst_billboards(const ShipWeapons *, const CallbackRecord *, const ShipBurstSample *);

/* 80155e40: the notify hook 801549f8 installs. Nothing happens unless the
 * record's ship is a type-zero racer (8013491c). With n = active - start * 5
 * and d = (length - start) * 5 (active sign-extended, products wrapped):
 *
 * - start * 5 < active (signed): 32 particles. Each depth-cues the running
 *   colour (from (16, 96, 192, 0)) toward (48, 28, 92) by IR0 =
 *   (n << 12) / d (DPCS, RGB2 stored back as the next colour), toggles the
 *   alternation byte and inserts a billboard (80141458) of entry size at the
 *   record position plus entry x/y/z * ((n << 4) / d) >> 4, flags 1, angle
 *   active << 4, texture 1. Then i = (n << 9) / d.
 * - otherwise: (28, 60, 224, 0) depth-cued to black by r & 0x7ff (one
 *   80104aa0 draw) glows the surface (800f7024) at the record section and
 *   position, which moves the record's x/y/z onto the face; i = 0x200.
 *
 * i is capped at 0x200 and half = i >> 1. A (0x30, 0x6c, 0xf8) billboard of
 * half x half at the record position (angle active << 4), then the
 * alternation byte toggles; nonzero quarters the colour, zero sixteenths it
 * and widens the second billboard to i x i (angle -(active << 4)). Both use
 * flags 1, texture 1. Each division aborts where retail traps: d == 0, or
 * d == -1 with an INT32_MIN numerator. Retail scalars give d = 25. */
void ship_effect_expanding_burst(CallbackRecord *, const ShipWeapons *);
#endif

/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_GATE_HAZARD_H
#define SHIP_MODERN_GATE_HAZARD_H
#include "callback.h"
#include "motion_step.h"
#include "position_state.h"
#include "racer.h"
#include "track.h"
#include "variable_records.h"
#include "view.h"
#include "wipe/gte.h"
#include <stdint.h>

/* The gate hazard's inputs beyond `ShipWeapons` (weapon_dispatch.h), read by
 * 8014d964, 8014df60 and 8015b9d0. */
typedef struct {
    Position *gate;                 /* DAT_801e9818 */
    const Circuit *circuit;         /* DAT_801985d4 */
    Racer *racers;                  /* DAT_801910e0: feedback lanes (80134ce8) */
    const ViewCamera *first;        /* DAT_801910e0[DAT_8019be44].camera */
    const ViewCamera *second;       /* DAT_8018ae98's camera when DAT_8018ae94, else NULL */
    VariableRecordList *pulse;      /* scene entry 1's list (Scene.node at DAT_801d7344 + 8), 8015191c */
    Gte *gte;                       /* 800ed8ac, SquareRoot0, 8014d4b4 */
    int32_t random_a, random_b;     /* 80173a8c/80173aec: 80104a1c inputs */
    int32_t physics_shift;          /* 80173afc */
    uint8_t *type8_taken;           /* pickup_type8_flag 80176328 */
    uint8_t *four_reserved;         /* pickup_four_reservation 80178364 */
    ShipMotionStep step;           /* gate lifetime stays PAL; movement may be split */
    uint16_t moving;
} ShipGateHazard;

/* 8014d964: the gate hazard's launcher, the callback 8014cb54
 * (ship_homing_update) installs as `ShipHomingUpdate.settle`. Its face is the
 * record section's first face with flags & 1, one further when
 * kind_data[0] & 2. The edge length is SquareRoot0 of the wrapped
 * squared length of point[1] - point[2]; it becomes full_scale, and each
 * normal component is the wrapped (point[1] - point[0]) << 12 divided by it
 * (truncating, stored as a halfword; normal.pad is kept). A wrapped squared
 * length of 0 (coincident points, or differences such as 65536 whose squares
 * wrap away) gives length 0, which aborts: retail divides by it (break 7).
 * SquareRoot0's other zero input, 0xffffffff, is 7 mod 8 and no sum of three
 * squares is; every other result is positive, so break 6 cannot occur.
 * scale becomes 1, the grid is built (8014cfb8) and scene entry 1's
 * transform takes the face basis (8014d4b4, whose zero-length aborts apply).
 * The callback becomes 8014df60 and the notify 8015b9d0.
 *
 * Retail also stores the edge length to scale first, then 1 before anything
 * reads it, and builds three buffers of eight POLY_FT4 packets in
 * Position.retail_quad_scratch (SetPolyFT4, SetSemiTrans, colour 128, CLUTs and UVs
 * from the 801a4b90 textures indexed by the two halfwords in texture_indices_or_position_base). Nothing
 * reads those packets: the only game-text functions forming the gate's
 * address (8014cb54, 8014cfb8, 8014d964, 8014df60, 801577b0, 8015b9d0) read
 * other fields, no word of the executable image points into the gate, and
 * the decompiled front-end overlay never names it. The native launcher
 * therefore builds neither. Faces and points must lie in the
 * circuit and scene entry 1 must be live, as for every native consumer. */
void ship_gate_hazard_launch(CallbackRecord *record, const ShipWeapons *weapons);
/* 8014df60: the gate hazard's update, a weapon record hook reading
 * `ShipWeapons.gate_hazard`, speed_scale, sound, spatial and life_base /
 * life_limit = durations[3] / durations[4] (retail 10 / 25). The slot is
 * scene entry 0 (the dispatcher's entries argument). Its face is the record
 * section's first face with flags & 1, one further when kind_data[0] & 2. Retail takes
 * the offset query (80104a48, 0..0x7fff) modulo gate->scale for a point it
 * overwrites before use, so only the divide trap remains: scale 0 aborts
 * (retail break 7; break 6 needs an INT32_MIN query and cannot occur).
 * When life_limit * 5 - 10 < life, scale becomes (life_base * 5 - life + 1)
 * * full_scale / 10 (wrapped product, truncating division), else
 * full_scale. The grid is rebuilt (8014cfb8), flags clear
 * and a positive unknown_514 drops by one.
 *
 * Each of the 30 weapons of type 8 with positive life on the record's
 * section clears type8_taken, takes life -1 and plays sample 1 (gain 6400)
 * at its position for the first camera and, if present, the second. The
 * record then takes life -1, the slot's unknown_04 and four_reserved clear.
 *
 * The probe point v starts at the face's point[2]. For each of the 15 ships
 * without flags_ec bit 15, d = plane distance (800ed8ac) of v from the ship
 * along gate->normal, plus 1200, compared unsigned: d >= 1801 skips the
 * ship and d < 1051 is the near side. The ship must then lie between the
 * edge's ends: v becomes (point[1] - point[2]) >> 1 against
 * (ship - point[2]) >> 1, then (point[2] - point[1]) >> 1 against
 * (ship - point[1]) >> 1, and a negative dot product either time skips the
 * ship. v keeps that last value for the following ships, as in retail. The
 * record's owner sets flags 3. Any other ship requests feedback effect
 * (0x8000, 1, 0xcc) on its racer, then:
 * - near side: flags |= 2; yaw drops by ((rate[1] >> 4) * speed_scale) >>
 *   physics_shift; the position steps back by the velocity
 *   (8014b6a4 of vel * speed_scale, physics_shift + 6); velocity becomes
 *   (next section pos - section pos) * speed_scale << (physics_shift + 2);
 *   the position steps forward by the new velocity;
 * - far side: flags |= 1; yaw drops by ((rate[1] >> 3) * speed_scale) >>
 *   physics_shift; roll rate gains r % 2048 (80104a1c); velocity becomes
 *   normal << 5 and acceleration normal * 8.
 *
 * With flags set, unknown_514 gains 64 when scale >> 2 is below it. The
 * pulse list then pulses at the record's life (8015191c), life drops by
 * speed_scale (halfword), and at life <= 0 the slot's unknown_04 and
 * four_reserved clear. Arithmetic wraps; shifts take the low five bits.
 * Faces, points and section links must be live, as for every native circuit
 * consumer. Records are the dispatcher's callback records: life is
 * `active`, flags kind_data[0], kind, owner ship_index and
 * position x/y/z with pos_pad as the sound vector's pad. */
void ship_gate_hazard_update(CallbackRecord *record, const ShipWeapons *weapons);
#endif

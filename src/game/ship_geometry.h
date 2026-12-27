/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_SHIP_GEOMETRY_H
#define SHIP_GAME_SHIP_GEOMETRY_H
#include <libgte.h>
#include "racer.h"
#include "object_header.h"
#include "ship.h"
#include "ship_scan.h"
#include "lap_slot.h"
#include "callback.h"
#include "effects.h"
#include "variable_records.h"
#include "position_state.h"
#include "wipe/gte.h"
#include "motion_step.h"
#include <stdint.h>
/* 8012e534/8012e7cc: actual section links; NULL means no branch. Two
 * predecessors, six main candidates and the last discovered branch's five
 * candidates. GTE signed-halfword inputs and all command effects survive.
 * The containment variant requires every reached face/point and face+1. */
void ship_section_nearest(Ship *, Gte *);
void ship_section_containing(Ship *, const Circuit *, Gte *);
/* 800f2534: ordered, in-place orientation and actual section selection.
 * Order entries name backed ships; racer classification is independently
 * indexed by that same entry, not ship->ship_index. Retains vector pads. */
void ship_orientation(Ship *, const Racer *, const ShipListEntry *, int32_t count,
                      int32_t selected, int32_t race_mode, const Circuit *, Gte *);
/* 8014b3ec: wrapped dot/length products, quantized retail angle and both
 * SquareRoot0 effects. Fatal retail signed-division overflow aborts, not UB. */
int32_t ship_vector_angle(VECTOR, VECTOR, Gte *);
/* 8010e310: signed order indices with actual backing; configuration count
 * remains one byte. Includes the separate destroyed==1/5 rank increments. */
int32_t ship_race_place(const Ship *, const Racer *, const int16_t *order,
                       uint8_t count, int32_t self, Gte *);
enum { SHIP_WALL_DEEP_SIDE = 41 }; /* first depth that also advances the ship */
/* 800eaf60: soft wall impulse and the actual indexed racer request.
 * The selected slot controls the two signed-halfword level owners; no GTE
 * command or device output. Original unused spin/probe arguments omitted. */
void ship_wall_soft(Ship *, const TrackFace *, int32_t distance, Racer *,
                    int32_t selected, int16_t levels[2], bool substepped);
/* 80119334: in-place compaction and signed descending progress sort. All
 * signed ship/lap indices name real backing; tail entries remain untouched.
 * Equal progress executes both original LEFT-ship projections/full GTE. */
void ship_active_order(const Ship *, const LapSlot *, ShipListEntry *, int16_t *count, Gte *);
/* 8014b6a4: original NEGU/SRAV/NEGU, including INT32_MIN's wrapped result
 * and the low-five-bit variable shift count. No signed C negation overflow. */
int32_t ship_signed_shift(int32_t value, int32_t shift);
/* 8014b3d4: negation wraps, so INT32_MIN returns itself. */
int32_t ship_abs(int32_t value);
/* 800e4c74: the ship's section face, advanced to the first flag-1 face, and
 * its point[0]-point[3] edge. Lateral is the negated wrapped dot of
 * section-ship with that edge >>16; longitudinal uses section-point[3].
 * Both narrow to signed halfwords; lateral is also stored host-endian in
 * Ship.track_lateral_offset_bytes. Outputs are distinct and do not alias any ship. */
void ship_face_offsets(const Circuit *, Ship *ships, int16_t index,
                       int16_t *lateral, int16_t *longitudinal);
/* 800e4f00/800e4fc4: wrapped point[0]-point[3] (forward) or point[3]-point[0]
 * (reverse), each arithmetic >>1. All point reads precede the three writes. */
void ship_face_edge_forward(int32_t out[3], const Circuit *, const TrackFace *);
void ship_face_edge_reverse(int32_t out[3], const Circuit *, const TrackFace *);
/* Avoidance state: wander is DAT_8017bea4 (one word per ship), random_a/b are
 * the read-only RNG/tick inputs of 80104a1c/80104a48. step: the decision's
 * substep; the peeks are the PAL update's. */
typedef struct {
    const Circuit *circuit;
    const Racer *racers;
    int32_t *wander;
    int32_t random_a, random_b;
    ShipMotionStep step;
} ShipAvoidance;
/* 800e4814: for a non-type-zero racer whose peek has low bits 4, replace its
 * wander with the offset peek's low byte, negated when the old value is
 * positive. out is each reverse half edge times the wander (wrapped low
 * word) >>8; it does not alias the wander table. Substepped, the update's
 * replacement happens at one step only, the peek's bits 7+ modulo count:
 * as often and as large as PAL's, at a finer time. */
void ship_wander_edge(int32_t out[3], const ShipAvoidance *, const TrackFace *, int32_t index);
/* 800e4a04: rival then self face offsets (both store track_lateral_offset_bytes), each
 * lateral clamped to [-limit,limit] with halfword narrowing. Within 20 units
 * the clearance bits select the forward/reverse half edge; otherwise wander. */
void ship_avoidance_steer(int32_t out[3], const ShipAvoidance *, Ship *ships,
                          int16_t index, int16_t rival);
/* 800e5480: speed = min(9*update_displacement, (5*speed_cap)>>2) narrowed to a
 * halfword; boost and yaw_bias clear. */
void ship_boost_speed(Ship *ships, int32_t index);
/* Retail globals read by 8014c704. */
typedef struct {
    int32_t random_a, random_b; /* 80173a8c/80173aec: the 80104a1c/48/74 query inputs */
    int8_t speed_mode;          /* setup byte 8 (DAT_801d1b7c) */
    uint8_t triple_speed;       /* 801973a4 */
    int32_t speed_scale;        /* 80173af8 */
    int32_t physics_shift;      /* 80173afc */
} ShipHomingInputs;
/* 8014c704 on a homing record: position x/y/z, yaw angle_x, pitch angle_y,
 * direction dir[0..2] and drift vel_x/vel_y/vel_z.
 * It turns yaw/pitch halfway toward target (turn errors from PSY-Z
 * ratan2 and the GTE SquareRoot0 of the wrapped horizontal square, each
 * eighth-scaled delta taken with sra). Unless steady, the 80104a1c/80104a48
 * queries jitter the turns by (r % 128) - 64. Turns wrap past +-0x800; the
 * new halfword angles fold through 8014b6c0. Velocity is
 * (-sin(yaw) cos(pitch) >> 16, -sin(pitch) >> 4, cos(yaw) cos(pitch) >> 16)
 * times 77 * speed_scale >> ((physics_shift + 6) & 31), then times the mode
 * speed 256/351/500/600 (tripled by triple_speed) >> 8. Unless steady, each
 * velocity component loses itself >> (r % 3 + 1) for the three queries in
 * order. Drift adds velocity and keeps drift - (drift >> 2), or >> 1 unless
 * steady; position adds drift. All products and sums wrap. Retail's queries
 * do not mutate, so the same inputs repeat. A speed mode outside 0..3 (retail
 * scales by an unassigned register) aborts. STEP (count > 1) relaxes the turns
 * and the drift over a substep of PAL's curves (motion_step.h). */
void ship_homing_steer(CallbackRecord *, const VECTOR *target, int32_t steady, const ShipHomingInputs *, Gte *,
                       ShipMotionStep step);
/* Retail inputs of 8014cb54 besides the record. */
typedef struct {
    const Circuit *circuit;     /* DAT_801985d4 */
    int32_t walk_mode;          /* DAT_801d1b80, for 8012ed50 */
    VariableRecordList *pulse;  /* scene entry 0's record list (801516ec slot 0) */
    ShipHomingInputs steer;     /* 8014c704; speed_scale also drains life */
    ShipSpawnEffects *spawn;    /* 8011daa0 pool */
    uint32_t *random_state;     /* 80173a94 */
    int32_t settle_life;        /* DAT_801783ac */
    /* 8014d964 (ship_gate_hazard_launch, gate_hazard.h), installed as the
     * callback. The caller supplies it: the launcher lives in sound-game.a,
     * which links against this library, not the other way round. */
    void (*settle)(CallbackRecord *, const ShipWeapons *);
    TrackVector *settle_target;  /* DAT_801e9818.target */
    Gte *gte;                   /* 8014c704's SquareRoot0 */
} ShipHomingUpdate;
/* 8014cb54, a weapon record hook reading `ShipWeapons.homing`, on a record
 * laid out as for 8014c704 with flags kind_data[0]. The record's section
 * walks (8012ed50) to its position. Its lead face is the section's first
 * face with flag bit 0, one further when flag 2 is set; the next section's
 * lead face is found the same way. Scene entry 0 pulses (801516ec, phase
 * life, mode 0). The record steers
 * steadily (8014c704) toward the next lead face's point average, raised by
 * 300, and life drops by speed_scale as halfwords. Flag 4 alternates the
 * smoke puff: when set, one draw sizes r % 16 + 48 for kind 1 at height +300
 * and the flag clears; otherwise kind r % 3 + 3 and size r % 16 + 24 at
 * +150 and the flag sets. Both spawn (8011daa0) owner -1, zero vectors,
 * count 1. At life (active) <= 0 the callback becomes settle, notify clears,
 * life is settle_life * 5 (halfword) and settle_target takes the lead face's
 * point average. Sums wrap; averages use sra. Faces and point indices must lie
 * in the circuit, as every native circuit consumer requires. A speed mode
 * outside 0..3 aborts in 8014c704. */
void ship_homing_update(CallbackRecord *record, const ShipWeapons *weapons);
/* 8014c214: the homing record's launcher (installed by 8014ea88). The
 * record always takes the owner's section. While scene entry 0's
 * unknown_04 is set, life clears and nothing else happens. Otherwise
 * scene_slot becomes 4 and entry 0's unknown_04 1; the launch is projected
 * (801540d4) from the ship's dir and position onto the section's first face
 * with flag bit 1, through `homing->circuit` and `homing->gte`. Each axis is
 * multiplied by speed_scale * 77 >> (steer.physics_shift + 6) mod 32, then
 * by the speed for steer.speed_mode (256, 351, 500, 600; tripled with
 * `ShipWeapons.speed_flag`) >> 8, wrapped 32-bit. vel_x/vel_y/vel_z take the
 * ship's velocity >> 6, the floor distance clears, the position and angle_x/angle_y
 * are the ship's (x/y/z, angle[0..1]), and the hooks become 8014cb54
 * (`ship_homing_update`) and 8015b904 (`ship_record_model_first_draw`).
 * kind_data[0] becomes 1 when ((p0.x - p1.x) >> 1) * ((z - p1.z) >> 1) -
 * ((p0.z - p1.z) >> 1) * ((x - p1.x) >> 1) >= 0 for the face's point[0]
 * and point[1] (wrapped differences and products), else 2. The direction's pad word is 0 (801540d4
 * only forwards it as 800ed8ac's unread origin pad), and retail's NULL test of the velocity pointer always
 * passes. Aborts: an owner outside 0..14 (retail reads past the 15 ship
 * rows), and on the launch path an owner without a section, a scan leaving
 * the circuit's faces and a speed mode outside 0..3 (retail's speed is then
 * a stale register). Point indices must lie in the circuit, as for every
 * native circuit consumer. */
void ship_homing_launch(CallbackRecord *record, const ShipWeapons *weapons);
/* 8014cfb8: fills the 3x3 grid over the face edge from point[2] to point[1].
 * Columns are point[2], the midpoint point[2] + ((point[1] - point[2]) >> 1)
 * and point[1]; rows add normal * scale >> 12, normal * (scale >> 1) >> 12
 * and nothing (wrapped products and sums, sra shifts). grid_short then takes
 * each cell's halfwords, odd cells rotated (vz, vx, vy). target.vx becomes
 * the halfwords of grid_short[0][0] (low) and [0][2] (high), retail's fifth
 * pass reading past grid. That pass also writes grid_short[1][1] into the
 * unnamed padding halfword before target, which nothing reads. Grid pads,
 * target.vy/vz and every other field are untouched. Point indices must lie
 * in the circuit, as for every native circuit consumer. */
void ship_gate_grid(Position *, const Circuit *, const TrackFace *);
/* 800ec9f8: contact<=0 pushes position; 1..30 pushes velocity; >=31 is
 * an owner-independent no-op. Signed normal >>3, wrapped products and MIPS
 * five-bit variable shifts, including the distinct vertical shift. */
void ship_surface_push(Ship *, const TrackFace *, int32_t contact,
                       int32_t speed, int32_t physics_shift);
/* 800ebdf0: actual ships/model table/transforms; object2 supplies primitive
 * bytes/count and its first four vertices, object1 the indexed triangles.
 * Only kinds 1/2/5/6; all indices have backing. Exact transform and GTE order,
 * six directed edges, inclusive t=[0,4096] and >=30000 angle sum. */
int32_t ship_models_intersect(int32_t first, int32_t second, const Ship *,
                             ObjectHeader *const *models, Gte *);
#endif

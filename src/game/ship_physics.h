/* Native ship physics: the off-track projection and its callers. */
#ifndef SHIP_GAME_SHIP_PHYSICS_H
#define SHIP_GAME_SHIP_PHYSICS_H

#include <libgte.h>
#include "ship.h"
#include "surface_contact.h"
#include "wall_response.h"
#include "wipe/gte.h"
#include <stdint.h>

/* 800f2278: projects pos towards the line from next to at (the section's
 * next and own centres). With wrapped words, first = |pos - next|, second
 * = |at - next| and third = |pos - at| through 8014b614 (in that order, with
 * its GTE effects). cosine = (-(second^2 + first^2 + third^2) << 12) /
 * (2 * first * second), angle = 8014b670(cosine) and scale =
 * (rcos(angle >> 2) * first) >> 12; out = next - (at - next) * scale / second
 * per axis, writing x, y and z only. SquareRoot0's roots are at most 46152,
 * and only 32768 has 2^15 as a factor (all 2^32 inputs checked). So
 * 2 * first * second never wraps to zero, though it turns negative from
 * first * second >= 2^30, and no division overflows.
 *
 * Lazy aborts, each with a message on stderr:
 * - first or second zero. Retail leaves out unwritten, and its callers
 *   then read stale stack words;
 * - cosine outside -4095..4095. Retail's 8014b670 then reads past its
 *   table into live game memory. Without a wrap the cosine is always below
 *   -4095; with one it stays in the table while first * second >= 262209.
 * Retail callers are player physics 800f04e8 (off-track flags 0x10), AI
 * 800e2d00 (two sites) and chase camera 800e8e14. A retail race1 trace
 * recorded 33,783 calls, with zero out-of-table inputs. */
void ship_section_projection(VECTOR *out, VECTOR pos, const int32_t next[3], const int32_t at[3], Gte *);

typedef struct {
    int32_t thrust;
    ShipBrakePressure brakes;
} ShipDrive;

/* Gate repeated contact responses, not time spent accelerating on a pad.
 * The first impulse pays for one PAL step of drive; input changes still apply. */
typedef struct {
    int64_t pad_until, floor_until, jump_until;
    int64_t drive_until;
    ShipDrive drive;
    int8_t countersteer; /* signed digital reversal still held this update */
    int8_t digital;
    bool stable, project_yaw;
    int32_t projected_rate;
    /* Rolling PAL window for ground forces, carried with the replay pose. */
    int64_t next_turn;
    int32_t alignment_length, last_vx, last_vz;
    int16_t headings[8];
    uint8_t count, cursor;
} ShipTrackMotion;

/* Inputs of the physics step 800f04e8. The wall context also supplies the
 * circuit (DAT_801985d4), the track (DAT_801d1b7c[5]) and the GTE; the
 * surface context the racers (801910e0), the wreck counters (801e9da4),
 * speed_scale and physics_shift. */
typedef struct {
    ShipWallContact wall;           /* 800ed48c */
    ShipSurfaceContact surface;     /* 800ec654 */
    uint8_t strong_pads;            /* DAT_8018ae41 */
    void (*rescue)();               /* 800ef810, the caller-bound native rescue handler */
    int16_t steering_rate;          /* before controls, for the subdivided yaw drift */
    double *pitch_fractions;        /* per ship; only used by detached substeps */
    ShipTrackMotion *track_motion;  /* per ship at 2x-8x */
} ShipPhysics;
/* 800f04e8: the player's physics step (80119d50 is the only caller). Words
 * and halfwords wrap; variable shift counts take their low five bits.
 * - thrust = (thrust_scalar * dir * k) >> 6, k being 1, 3 or 6 for boost
 *   countdown (ship_class) 0, 1..2 and 3 up; length = |vel >> 2| << 2
 *   (8014b614); speed = length >> 1 unless unknown_152 is set; target =
 *   8014b6a4(length * dir, 12).
 * - A jump section (flags & 2) sets dist to the plane distance (800ed8ac)
 *   of its first flag-1 face, and sets flags 0x10 when 800eaa04 (mode 2)
 *   does not contain the ship.
 * - On the track (no flags 0x10): wall collision (800ed48c) with that face;
 *   face flags 0x20 with ship flags 0x20 pushes velocity along the section
 *   by 0x4d (0x268 with strong_pads), the next face's 0x20 without them by
 *   0x4d (0x9a). Without ship flags 0x20 the next face is used. dist = its
 *   plane distance, at least -300, feeds 800ec654. Acceleration, normal
 *   force (dist at least 75, unknown_168), height, the track lift ramps
 *   (tracks 0x10, 0x15 and 0x16, by lap_slot) and drag integrate velocity
 *   and position; dist becomes the nose probe's distance. Unless unknown_13a
 *   is set, rate[1] climbs or falls with it and the airbrakes turn angle[0];
 *   a wreck counter of -1 also feeds rate[2].
 * - Off the track: 800f2278 projects towards the section line; a fall
 *   (y >> 7 upwards, else all << 3) longer than 32000 installs rescue.
 *   Acceleration, lift 80000 and drag integrate likewise.
 * - Angles then step and fold (8014b6c0; angle[1] at least -700). Leaving a
 *   jump for a plain section without flags 8 replays the move along the
 *   section line. Off the track, a ship heading backwards at least 1000
 *   above a jump section that follows a plain one installs rescue.
 * - A type-zero racer (8013491c) with a wreck counter above 32 clears
 *   unknown_168; a dist below 30 sets active, else motion damps and active
 *   and thrust_scalar clear. Off the track on a non-jump section, dist is
 *   80119d50's leftover 0x80170000, which is negative.
 * The rescue install sets handler, flags bit 1, timer 500, thrust_scalar 0,
 * the racer's droid height to 0x400 and droid state to 2. Retail's unused
 * first-face walk off the track (when vel.vy is below the section's y) is
 * omitted; shipped sections always reach a flag-1 face, as the other walks
 * assume.
 *
 * Lazy aborts, each with a message on stderr: ship_index above 14 (every
 * call reads its racer); a negative boost countdown (retail takes k from
 * its caller's leftover registers; only 80119d50 and 80132aec write it,
 * keeping it in 0..9); and a zero divisor or INT32_MIN / -1 in the
 * acceleration response, mass or drag (retail's break 7 and break 6). */
void ship_physics_step(Ship *ship, ShipDrive drive, const ShipPhysics *);
/* The rescue install above: ship->handler = rescue (800ef810), flags bit 1,
 * timer 500, thrust_scalar 0, droid height 0x400 and droid state 2. */
void ship_physics_install_rescue(Ship *ship, Racer *racer, void (*rescue)());

#endif

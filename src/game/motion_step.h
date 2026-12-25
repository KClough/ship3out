#ifndef SHIP_GAME_MOTION_STEP_H
#define SHIP_GAME_MOTION_STEP_H

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct { unsigned count, phase; } ShipMotionStep;
typedef struct { int16_t left, right; } ShipBrakePressure;

/* One PAL update, divisible by every supported step count (1..8). */
enum { SHIP_MOTION_UNITS = 840 };

/* The portable part of a replay sample is also the native ghost wire format.
 * Section is a circuit index, phase is in motion units (not a step number). */
typedef struct {
    int32_t clock, position[3], section;
    int16_t angle[3];
    uint16_t phase;
} ShipMotionPose;

/* The stock console schedules whole PAL updates only. Keep the integer
 * solver, without linking the fractional solver through runtime inputs. */
static inline bool ship_motion_split(ShipMotionStep step)
{
#ifdef SHIP_PSX
    (void)step;
    return false;
#else
    return step.count > 1;
#endif
}

static inline unsigned ship_motion_phase(ShipMotionStep step)
{
    return step.phase ? step.phase * (SHIP_MOTION_UNITS / step.count) : 0;
}

static inline int64_t ship_motion_time(int32_t frame, ShipMotionStep step)
{
    return (int64_t)frame * SHIP_MOTION_UNITS + ship_motion_phase(step);
}

static inline bool ship_motion_pose_after(const ShipMotionPose *pose, int32_t clock, unsigned phase)
{
    return pose->clock > clock || (pose->clock == clock && pose->phase > phase);
}

/* An independent track can run at a different rate. Hold the latest pose
 * through gaps and past the finish; never show a future substep on rewind. */
static inline const ShipMotionPose *ship_motion_pose_at(const ShipMotionPose *poses, size_t count,
                                                       size_t *cursor, int32_t clock, ShipMotionStep step)
{
    if (!count) return NULL;
    const unsigned phase = ship_motion_phase(step);
    while (*cursor && ship_motion_pose_after(&poses[*cursor], clock, phase)) --*cursor;
    while (*cursor + 1 < count && !ship_motion_pose_after(&poses[*cursor + 1], clock, phase)) ++*cursor;
    return ship_motion_pose_after(&poses[*cursor], clock, phase) ? NULL : &poses[*cursor];
}

/* Split a PAL delta, distributing integer remainders across its phases.
 * At constant input, summing all phases yields the original delta exactly.
 * count 0/1 is the untouched PAL path; phase is zero-based. */
static inline int32_t ship_motion_delta(ShipMotionStep step, int32_t delta)
{
    if (!ship_motion_split(step)) return delta;
    const int32_t count = (int32_t)step.count, phase = (int32_t)step.phase;
    const int32_t remainder = delta % count;
    /* Only a carry across a whole unit changes this phase's share. Keep
     * the residue signed: truncation toward zero must mirror negative deltas. */
    const int32_t carry = (remainder * phase) % count + remainder;
    return delta / count + (carry >= count) - (carry <= -count);
}

/* A PAL relaxation x' = x + delta(x), with retention 1 - loss, has
 * substep retention (1 - loss)^(1/N). Scale the entire affine delta,
 * not just its damping term, so its equilibrium is unchanged. */
static inline double ship_motion_relaxation(ShipMotionStep step, double loss)
{
    if (!ship_motion_split(step)) return 1;
    if (loss <= 0 || loss > 1) return 1.0 / step.count;
    double retention = 1 - loss;
    if (step.count & (step.count - 1))
        retention = pow(retention, 1.0 / step.count);
    else
        for (unsigned n = step.count; n > 1; n >>= 1) retention = sqrt(retention);
    return (1 - retention) / loss;
}

static inline int32_t ship_motion_quantize(ShipMotionStep step, double change)
{
    return (int32_t)((int64_t)(change * (step.phase + 1)) - (int64_t)(change * step.phase));
}

static inline int32_t ship_motion_damping(ShipMotionStep step, int32_t delta, double loss)
{
    return !ship_motion_split(step) ? delta : ship_motion_quantize(step, delta * ship_motion_relaxation(step, loss));
}

/* A step's undithered change to x under PAL's x' = (x + drive) * (1 - loss),
 * drive being the whole update's: it relaxes toward PAL's equilibrium over
 * PAL's curve. ship_motion_quantize the result. */
static inline double ship_motion_relax(ShipMotionStep step, double x, double drive, double loss)
{
    return ((x + drive) * (1 - loss) - x) * ship_motion_relaxation(step, loss);
}

/* A PAL step's turn toward a target with retention 1 - loss: PAL takes the
 * retail integer turn, an arithmetic shift of the error; substeps relax over
 * the same curve from the exact one instead of repeating the PAL fraction.
 * They floor as the shift does, so a turn settles in the same dead zone:
 * a small negative error still turns by -1 per update, a positive one stays. */
static inline int32_t ship_motion_turn(ShipMotionStep step, int32_t pal, double exact, double loss)
{
    if (!ship_motion_split(step)) return pal;
    const double change = exact * ship_motion_relaxation(step, loss);
    return (int32_t)(floor(change * (step.phase + 1)) - floor(change * step.phase));
}

/* Bias the drift by half of the kick a PAL step would have applied first.
 * At constant acceleration this recovers PAL's semi-implicit displacement. */
static inline int32_t ship_motion_drift(ShipMotionStep step, int32_t before, int32_t after)
{
    if (!ship_motion_split(step)) return after;
    return (int32_t)((int64_t)after + ((int64_t)after - before) * (step.count - 1) / 2);
}

#endif

/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_geometry.h"
#include "camera_simulation.h"
#include "collision_vectors.h"
#include "gte_math.h"
#include <libgte.h>
#include "ship_abort.h"
#include "weapon_dispatch.h"

static int32_t wrap_turn(int32_t angle)
{
    if (angle > 0x800)
        return angle - 0x1000;
    return angle < -0x800 ? angle + 0x1000 : angle;
}

static int32_t mul(int32_t a, int32_t b) { return (int32_t)((uint32_t)a * (uint32_t)b); }

void ship_homing_steer(CallbackRecord *record, const VECTOR *target, int32_t steady, const ShipHomingInputs *in,
                       Gte *gte, ShipMotionStep step)
{
    static const int32_t speeds[4] = {256, 351, 500, 600};
    if (in->speed_mode < 0 || in->speed_mode > 3)
        abort(); /* retail scales by an unassigned register */
    const int32_t dx = (int32_t)((uint32_t)target->vx - (uint32_t)record->x) >> 3;
    const int32_t dy = (int32_t)((uint32_t)target->vy - (uint32_t)record->y) >> 3;
    const int32_t dz = (int32_t)((uint32_t)target->vz - (uint32_t)record->z) >> 3;
    const int32_t distance = (int32_t)ship_square_root0(gte, (int32_t)((uint32_t)mul(dx, dx) + (uint32_t)mul(dz, dz)));
    int32_t yaw = -ratan2(dx, dz) - record->angle_x;
    int32_t pitch = -ratan2(dy, distance) - record->angle_y;
    const int32_t jitter = ship_random_peek(in->random_a, in->random_b);
    const int32_t offset_jitter = ship_random_offset_peek(in->random_a, in->random_b);
    if (!steady) {
        yaw += jitter % 128 - 64;
        pitch += offset_jitter % 128 - 64;
    }
    yaw = wrap_turn(yaw);
    pitch = wrap_turn(pitch);
    record->angle_x = (int16_t)ship_angle_fold(record->angle_x + ship_motion_turn(step, yaw >> 1, yaw / 2.0, 0.5));
    record->angle_y = (int16_t)ship_angle_fold(record->angle_y + ship_motion_turn(step, pitch >> 1, pitch / 2.0, 0.5));
    const int32_t vx = mul(-rsin(record->angle_x), rcos(record->angle_y)) >> 16;
    const int32_t vy = -rsin(record->angle_y) >> 4;
    const int32_t vz = mul(rcos(record->angle_x), rcos(record->angle_y)) >> 16;
    const int32_t force = mul(in->speed_scale, 77);
    const unsigned shift = (uint32_t)(in->physics_shift + 6) & 31u;
    int32_t speed = speeds[in->speed_mode];
    if (in->triple_speed)
        speed *= 3;
    record->dir[0] = mul(mul(vx, force) >> shift, speed) >> 8;
    record->dir[1] = mul(mul(vy, force) >> shift, speed) >> 8;
    record->dir[2] = mul(mul(vz, force) >> shift, speed) >> 8;
    int32_t keep = 2;
    if (!steady) {
        record->dir[0] -= record->dir[0] >> (jitter % 3 + 1);
        record->dir[1] -= record->dir[1] >> (offset_jitter % 3 + 1);
        record->dir[2] -= record->dir[2] >> (ship_random_wide_peek(in->random_a, in->random_b) % 3 + 1);
        keep = 1;
    }
    /* drift += vel, then drift -= drift >> keep; pos += drift (all wrapping). */
    int32_t *const drift[3] = {&record->vel_x, &record->vel_y, &record->vel_z};
    int32_t *const position[3] = {&record->x, &record->y, &record->z};
    for (unsigned k = 0; k < 3; ++k)
        *position[k] = (int32_t)((uint32_t)*position[k] +
                                 (uint32_t)ship_weapon_flight(step, drift[k], record->dir[k], (unsigned)keep));
}

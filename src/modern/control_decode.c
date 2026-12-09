/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "control_map.h"
#include "ship_abort.h"
#include "wipe/pad.h"
#include <stdbool.h>
static const uint32_t action_flags[8] = {0x1000, 0x2000, 0x8000, 0x400, 0x800, 0x4000, 0x200, 0x10000};

uint32_t ship_control_digital(const ShipControlMap *map, unsigned player, uint16_t pressed)
{
    uint32_t flags = pressed & 0xf9u;
    for (unsigned action = 0; action < 8; ++action)
        if (map->action[action][player][0] & pressed) flags |= action_flags[action];
    return flags;
}

uint16_t ship_control_airbrakes(const ShipControlMap *map, unsigned player, uint8_t pad[8], uint16_t triggers)
{
    if (!triggers || pad[0] != 0) return 0;
    const unsigned mode = pad[1] == 0x73 ? 2 : 0;
    const uint16_t right = map->action[3][player][mode], left = map->action[4][player][mode];
    unsigned l = 0, r = 0;
    for (unsigned i = 0; i < 2; i++) {
        const uint16_t button = i ? PAD_R2 : PAD_L2;
        const unsigned pressure = (triggers >> (i * 8)) & 255u;
        const bool to_left = left < 0x8ff0 && (left & button);
        const bool to_right = right < 0x8ff0 && (right & button);
        if (to_left && pressure > l) l = pressure;
        if (to_right && pressure > r) r = pressure;
        if (!to_left && !to_right && pressure >= 125) pad[3] &= (uint8_t)~(button >> 8);
    }
    return (uint16_t)(l | r << 8);
}

void ship_control_decode_sample(const ShipControlMap *map, unsigned player, const uint8_t pad[8],
                                ControlState *control)
{
    const uint16_t type = (uint16_t)(pad[0] | pad[1] << 8);
    if (type != 0x2300 && type != 0x4100 && type != 0x7300) {
        control->kind = 0;
        control->previous_flags = 0;
        return;
    }
    if (player > 1) abort();
    const unsigned mode = type == 0x2300 ? 1 : type == 0x7300 ? 2 : 0;
    const uint16_t pressed = (uint16_t)~(pad[2] | pad[3] << 8);
    if (mode == 0) {
        control->flags |= ship_control_digital(map, player, pressed);
        control->kind = 1;
        return;
    }
    control->flags |= pressed & 0xf9u;
    if (mode == 1) {
        control->kind = 2;
        control->steer_axis = pad[4];
        control->flags |= 4;
    } else {
        control->kind = 3;
        control->steer_axis = pad[6];
        control->flags |= 4;
        control->pitch_axis = pad[7];
        control->flags |= 0x100;
    }
    for (unsigned action = 0; action < 8; ++action) {
        const uint16_t row = map->action[action][player][mode];
        if (row < 0x8ff0) {
            if (row & pressed) control->flags |= action_flags[action];
            continue;
        }
        const unsigned select = row & 3;
        const unsigned axis = mode == 1 ? (select == 1 ? 6 : select == 2 ? 7 : 5)
                                         : (action == 3 && select == 2 ? 5 : 4 + select);
        if (action == 5) {
            control->flags |= 2;
            control->throttle_axis = pad[axis];
        } else if ((int8_t)pad[axis] < 0) {
            control->flags |= action_flags[action];
        }
    }
}

void ship_control_decode(const ShipControlMap *map, int32_t player, Racer *racer)
{
    ControlState control = {
        .flags = racer->flags_0c, .previous_flags = racer->previous_control_flags,
        .throttle_axis = racer->target_19, .steer_axis = racer->target_1a, .pitch_axis = racer->pitch_axis,
    };
    ship_control_decode_sample(map, (unsigned)player, racer->pad_sample, &control);
    racer->flags_0c = control.flags;
    racer->previous_control_flags = control.previous_flags;
    racer->control_kind = control.kind;
    racer->target_19 = control.throttle_axis;
    racer->target_1a = control.steer_axis;
    racer->pitch_axis = control.pitch_axis;
}

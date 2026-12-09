/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_CONTROL_MAP_H
#define SHIP_MODERN_CONTROL_MAP_H
#include "countdown_state.h"
#include "input_state.h"
#include "racer.h"
#include <stdint.h>

/* Controller mapping rows: action x player x pad mode (0 digital 0x4100,
 * 1 NeGcon 0x2300, 2 analog 0x7300). Retail keeps the eight actions in
 * separate [2][3] arrays 801cd964 801cd958 80197398 801a4b6c 801a5810
 * 801cd98c 8019be48 8018f0b8; actions set flags 0x1000 0x2000 0x8000 0x400
 * 0x800 0x4000 0x200 0x10000. A row >= 0x8ff0 names a pad axis by its low
 * two bits instead of a button mask (digital pads ignore that distinction);
 * an axis bound to action 5 supplies analogue throttle. Readers include the
 * decoder, recording setup 80102c44 and frontend config packer 800ce280. */
typedef struct {
    uint16_t action[8][2][3];
} ShipControlMap;

/* 8011a9d4: the same default rows for both players. */
void ship_control_map_defaults(ShipControlMap *);
/* 8011aba8: for count racers, unknown_14 = flags_0c, unknown_2c = the old
 * unknown_2a, then flags_0c/unknown_2a/unknown_2e are cleared. */
void ship_control_latch(Racer *racers, uint16_t count);
/* 8011ac04 for one racer's own pad bytes unknown_20[0..7] (type, inverted
 * buttons, four signed axes) into its control state: flags_0c gains bits;
 * unknown_18 = kind (0 none, 1 digital, 2 NeGcon, 3 analog); target_19 the
 * action-5 axis, target_1a/unknown_1b the twist/second axis. An unknown pad
 * type sets kind 0 and clears unknown_14 only. Retail's eight-row copy at
 * 801a4b50 is written only here and read by no instruction, so it is local.
 * Retail's analog action-3 axis selector 2 reads axis byte 5, kept as is.
 * Callers pass player 0/1; other values (retail reads unrelated bss) abort.
 * Retail returns no value; callers ignore v0. */
void ship_control_decode(const ShipControlMap *, int32_t player, Racer *);
void ship_control_decode_sample(const ShipControlMap *, unsigned player, const uint8_t pad[8], ControlState *);
uint32_t ship_control_digital(const ShipControlMap *, unsigned player, uint16_t pressed);
/* Route physical trigger pressure through the same bindings as digital input.
 * Non-airbrake bindings still get a digital press at the usual threshold. */
uint16_t ship_control_airbrakes(const ShipControlMap *, unsigned player, uint8_t pad[8], uint16_t triggers);

/* Directions override the stick on their own axis, not the other controls. */
static inline uint32_t ship_control_sticks(uint32_t flags, uint8_t steer, uint8_t pitch)
{
    flags &= ~(4u | 0x100u);
    if (!(flags & 0xa0) && steer != 128) flags |= 4;
    if (!(flags & 0x50) && pitch != 128) flags |= 0x100;
    return flags;
}
/* 8011b884 for one racer's own pad bytes (every retail caller passes
 * state + 0x20): a known pad type ORs pressed buttons 0x30f8 into unknown_2a,
 * then NeGcon adds negative axes 5/6/7 as 0x4000/0x8000/0x400 plus button
 * 0x800, and digital/analog add buttons 0xcf01; unknown_30 = kind 2/1/3.
 * An unknown type zeroes unknown_2a/2c/2e/30 and stores buttons 0xffff.
 * The no-pad byte 801d1b3f (countdown no_pad) becomes 1 for kind 0,
 * else 0. */
void ship_control_hold(Racer *, CountdownState *);
#endif

/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_RACER_STATE_H
#define SHIP_MODERN_RACER_STATE_H
#include <stdbool.h>
#include <stdint.h>
#include "racer.h"
#include "ship.h"
/* 8011bd4c: per racer (count is DAT_80198628), unknown_10 = newly set
 * flags_0c bits against unknown_14, unknown_1c &= flags_0c, and unknown_2e =
 * buttons in unknown_2a not in unknown_2c. Then a pending latch byte
 * (DAT_80175ce4) moves to latched (DAT_80175ce5) and is cleared. */
void ship_racer_input_edges(Racer *racers, uint16_t count, uint8_t *pending, int8_t *latched);
/* 80124b34: unknown_08 = 1 for racers with unknown_02 set whose ship has
 * flags_ec bit 0x8000, or for every such racer when mode (DAT_801973cc) is 2
 * or force is 1; otherwise 0. ships parallels racers. */
void ship_racer_mark_active(Racer *racers, const Ship *ships, uint16_t count, int32_t mode,
                            int32_t force);
/* 80127fbc: the timer (DAT_8018f0c8) resets while the primary racer, or the
 * secondary one when present (DAT_8018ae94 != 0), holds any unknown_2a
 * button; otherwise it advances by speed_scale, wrapped to 16 bits. True
 * when limit < the timer as a signed halfword. */
bool ship_racer_idle_elapsed(const Racer *primary, const Racer *secondary, uint16_t speed_scale,
                             uint16_t *timer, int32_t limit);
/* 8012c1cc: clears unknown_2e for count racers. */
void ship_racer_clear_pressed(Racer *racers, uint16_t count);
/* 80134a44: false without a racer (index -1). Otherwise tests button bit 1
 * when unknown_02 is 1 and bit 5 for any other value. */
bool ship_racer_button_held(int32_t buttons, const Racer *racer);
#endif

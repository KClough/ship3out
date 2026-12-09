/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_RACER_EFFECTS_H
#define SHIP_MODERN_RACER_EFFECTS_H
#include "racer.h"
#include <stdbool.h>
#include <stdint.h>

/* 8013491c / 80134964. Every negative index returns false without reading
 * racers. Otherwise index names a readable native Racer: unknown_00 ==0,
 * with unknown_03 ==1 additionally required by the second predicate. */
bool ship_racer_type_zero(const Racer *racers, int32_t index);
bool ship_racer_type_zero_mode_one(const Racer *racers, int32_t index);
/* 80134ad8: exact mode byte zero, not the negation of mode==1. */
bool ship_racer_type_zero_mode_zero(const Racer *racers, int32_t index);
/* 801349ec. Only index ==-1 returns false without reading racers; every
 * other index must name actual backing (including any explicitly provided
 * prefix). local_view_slot ==1 selects word bit 0, all other byte values bit 4.
 * The second-bit entry 80134a44 is ship_racer_button_held in racer_state.h. */
bool ship_racer_effect_bit(const Racer *racers, int32_t index, uint32_t word);
/* 80134b60: true for zero count or when every type-zero racer is destroyed
 * with its signed counter <5. A counter is not read for other racer types
 * or an undestroyed racer. Owners cover count; zero count permits NULL. */
bool ship_racers_disabled(const Racer *, const int32_t *counters, uint16_t count);
/* 80104750: credits scorer for wrecking victim. Nothing while
 * ship_racers_disabled(racers, wrecks, count) (801e9da4, DAT_80198628).
 * Otherwise a victim wreck counter of 100 for a type-zero racer (8013491c),
 * or 15 for any other, adds one to scores[scorer] (8017c484); phase
 * (80194b90) 7 also to tallies[scorer] (8018ad64) and phase 6 to
 * league[0x1e + scorer] (8018ad88), all wrapping. A victim outside 0..14
 * where its counter is read, or a credited scorer outside 0..14, aborts. */
void ship_kill_credit(const Racer *racers, const int32_t wrecks[15], uint16_t count,
                      int32_t victim, int32_t scorer, int32_t phase, uint32_t scores[15],
                      uint8_t tallies[0x24], uint8_t league[0xac]);
/* 8014ac54: seven interleaved flag clears in the two selected wingtip trails only;
 * both are actual full reset blocks and may alias. The engine trail bank is retained. */
void ship_racer_reset_flags(Racer *, int32_t selected);
#endif

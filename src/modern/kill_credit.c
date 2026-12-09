/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_effects.h"
#include "ship_abort.h"

void ship_kill_credit(const Racer *racers, const int32_t wrecks[15], uint16_t count,
                      int32_t victim, int32_t scorer, int32_t phase, uint32_t scores[15],
                      uint8_t tallies[0x24], uint8_t league[0xac])
{
    if (ship_racers_disabled(racers, wrecks, count)) {
        return;
    }
    if (victim < 0 || victim >= 15)
        abort(); /* past the fifteen wreck counters */
    if (wrecks[victim] != (ship_racer_type_zero(racers, victim) ? 100 : 15))
        return;
    if (scorer < 0 || scorer >= 15)
        abort(); /* past the fifteen scores */
    ++scores[scorer];
    if (phase == 7)
        ++tallies[scorer];
    if (phase == 6)
        ++league[0x1e + scorer];
}

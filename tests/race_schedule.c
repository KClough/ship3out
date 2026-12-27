/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#include "race_schedule.h"
#include "race_reports.h"
#include <assert.h>

int main(void)
{
    ShipRaceReports reports = {0};
    ship_race_offer(&reports, (ShipRaceReport){.at = 40, .held = 1}, true);
    ship_race_offer(&reports, (ShipRaceReport){.at = 45, .held = 2}, false);
    assert(ship_race_report_at(&reports, 44, true)->held == 1);
    assert(ship_race_report_at(&reports, 45, true)->held == 2);
    assert(ship_race_report_at(&reports, 45, false)->held == 1);
    ship_race_offer(&reports, (ShipRaceReport){.at = 60, .held = 3}, true);
    assert(ship_race_report_at(&reports, 59, true)->held == 2);
    assert(ship_race_report_at(&reports, 59, false)->held == 1);
    assert(ship_race_report_at(&reports, 60, false)->held == 3);

    ShipRaceClock clock = {.active = true, .now = 40, .next_field = 60, .early = true};
    ShipRaceCommit plan = ship_race_plan(&clock, 1, false, LINK_EARLY_SAME, NULL);
    assert(plan.audio_at == 40 && plan.pal_end == 60);
    plan = ship_race_plan(&clock, 1, false, LINK_EARLY_NEXT, NULL);
    assert(plan.audio_at == 60 && plan.pal_end == 60);
    plan = ship_race_plan(&clock, 2, false, LINK_EARLY_SAME, NULL);
    assert(plan.audio_at == 60 && plan.pal_end > 60);
    ship_race_clock_advance(&clock, plan.audio_at);
    ship_race_clock_advance(&clock, plan.pal_end);
    assert(clock.polls == 2 && clock.milliseconds == 40);

    /* A device overrun must not rebase a late step. All multipliers land
     * at the same rational PAL boundary, including the fractional ones. */
    for (unsigned rate = 1; rate <= 8; ++rate) {
        ShipRaceSchedule steps = {0};
        ship_race_schedule_begin(&steps, 100, rate);
        assert(ship_race_wake_delay(&steps, false, true, steps.deadline + 1, steps.deadline + 50) == 1);
        for (unsigned i = 1; i < rate; ++i) ship_race_schedule_advance(&steps);
        assert(steps.deadline == 100 + 2 * PSX_FRAME_PAL_NUM / PSX_FRAME_PAL_DEN);
        assert(ship_race_wake_delay(&steps, false, true, 100, 110) == 10);
    }
}

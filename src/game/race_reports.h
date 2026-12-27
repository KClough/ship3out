/* Native input delivery. Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_RACE_REPORTS_H
#define SHIP_GAME_RACE_REPORTS_H
#include "controller.h"
#include "pad_native.h"
#include "wipe/link.h"

/* Input producers are synchronous: they can get one field ahead when a
 * callback straddles the last tick of a step. Do not expose it early. */
typedef struct {
    uint64_t at;
    uint32_t held, axes[2], brakes;
    bool connected[2];
} ShipRaceReport;

typedef struct {
    ShipRaceReport field[2], live[2];
    unsigned field_slot, live_slot;
} ShipRaceReports;

static inline void ship_race_offer(ShipRaceReports *reports, ShipRaceReport report, bool field)
{
    reports->live_slot ^= 1;
    reports->live[reports->live_slot] = report;
    if (field) {
        reports->field_slot ^= 1;
        reports->field[reports->field_slot] = report;
    }
}

/* Original uses the last PAL field and the calibrated settling filter.
 * Reduced accepts every host request, including a tie at the deadline. */
static inline const ShipRaceReport *ship_race_report_at(const ShipRaceReports *reports,
                                                        uint64_t deadline, bool reduced)
{
    const ShipRaceReport *pair = reduced ? reports->live : reports->field;
    unsigned slot = reduced ? reports->live_slot : reports->field_slot;
    if (pair[slot].at > deadline) slot ^= 1;
    return &pair[slot];
}

static inline const uint8_t *ship_race_report_pad(const ShipRaceReport *report, unsigned port,
    const LinkSettings *settings, ShipControllerPoll *poll, uint8_t sample[8], uint16_t *brakes, bool substep)
{
    const unsigned shift = port * 16;
    const bool present = report->connected[port];
    *brakes = present ? (uint16_t)(report->brakes >> shift) : 0;
    if (poll) {
        ship_psyz_pad_encode(poll->current[port], present, (uint16_t)(report->held >> shift), report->axes[port]);
        poll->current_airbrakes[port] = *brakes;
        return ship_controller_pad(poll, (int32_t)port * 4);
    }
    if (!present && substep) return NULL;
    if (!(link_settings_brakes(settings, port) & LINK_BRAKE_ANALOG)) *brakes = 0;
    if (!present) sample[2] = sample[3] = 0xff;
    if (!present || !report->axes[port]) sample[4] = sample[5] = sample[6] = sample[7] = 0x80;
    ship_psyz_pad_encode(sample, present, (uint16_t)(report->held >> shift), report->axes[port]);
    return sample;
}
#endif

/* Race-only playback. Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_SIM_INPUT_H
#define SHIP_GAME_SIM_INPUT_H
#include "game_main.h"
#include "race_schedule.h"
#include "wipe/demo.h"

typedef struct {
    Demo *demo;
    DemoCursor cursor;
    LinkRaceSetup setup;
    LinkSettings settings;
    uint32_t field; /* PAL fields since release from the line */
    int32_t clock;  /* controller clock, milliseconds; caller can seed at the line */
    uint32_t bios_seed;
    bool native, immediate;
    unsigned steps; /* 0 stock PAL, otherwise latched for this update */
    unsigned restarts;

    ShipControllerPoll *poll;
    ShipRaceSchedule schedule;
    ShipRaceReports reports;
    uint64_t now;
    uint64_t field_at, next_field;
    uint32_t phase, update, last_poll;
    bool begun, late, early, second, pending_poll;
    bool scheduled_pal;
    enum { CONTINUOUS_PAL, FROM_SCHEDULED_PAL, FROM_SUBSTEPS } handoff;
    uint8_t samples[2][8];
} ShipSimInput;

/* A legacy menu tape needs the matching initial ShipSimStart export. A
 * native race already contains the setup and optional demo_race_ghost(). */
bool ship_sim_input_open(ShipSimInput *, const char *demo, const char *optional_setup);
void ship_sim_input_bind(ShipSimInput *, ShipControllerPoll *);
/* One call per PAL update. Returned pad storage lasts until the next read. */
bool ship_sim_input_next(ShipSimInput *, ShipRaceInput *, bool can_step);
bool ship_sim_input_restart(ShipSimInput *);
bool ship_sim_input_resume(ShipSimInput *);
/* Call for phases 1..steps-1, including Original input. Pass NULL for a
 * phase suppressed by the countdown or halt (no published step). */
bool ship_sim_input_substep(ShipSimInput *, ShipRaceInput *);
void ship_sim_input_close(ShipSimInput *);
#endif

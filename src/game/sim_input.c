/* Race-only playback. Game-code notice: src/game/UPSTREAM_NOTICE. */
#include "sim_input.h"
#include "sim_start.h"
#include "race_entry.h"
#include "pad_native.h"
#include "wipe/dev.h"
#include <stdio.h>
#include <string.h>

static bool load_start(ShipSimInput *input, const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file) {
        perror(path);
        return false;
    }
    ShipSimStart start;
    const bool complete = fread(&start, sizeof start, 1, file) == 1 && fgetc(file) == EOF && !ferror(file);
    if (fclose(file) || !complete || !demo_race_valid(&start.setup) || start.setup.ghost_bytes ||
        (start.setup.team[1] != LINK_RACE_NO_TEAM && demo_pads(input->demo) != 2)) {
        fprintf(stderr, "%s: invalid race start\n", path);
        return false;
    }
    input->setup = start.setup;
    input->clock = start.clock;
    input->bios_seed = start.bios_seed;
    if (demo_session(input->demo) >= 0) {
        input->native = true;
        input->phase = start.setup.pal_phase;
        while (input->cursor.words < start.input_words) {
            if (demo_part_over(input->demo, &input->cursor)) {
                fprintf(stderr, "%s: race start beyond end of session\n", path);
                return false;
            }
            demo_pad(input->demo, &input->cursor, PHASE_ELSEWHERE, UINT32_MAX);
        }
        input->settings = input->cursor.settings;
    }
    return true;
}

bool ship_sim_input_open(ShipSimInput *input, const char *path, const char *optional_setup)
{
    char error[512];
    *input = (ShipSimInput){0};
    Demo *demo = demo_load(path, error, sizeof error);
    if (!demo) {
        fprintf(stderr, "%s\n", error);
        return false;
    }
    input->demo = demo;
    const LinkRaceSetup *race = demo_race_setup(demo);
    if (race) {
        if (optional_setup) {
            fprintf(stderr, "%s: race already contains a setup\n", path);
            goto fail;
        }
        input->native = true;
        input->setup = *race;
        input->settings = demo_settings(demo);
        input->phase = race->pal_phase;
        input->clock = SHIP_DIRECT_RACE_CLOCK_MS;
    } else {
        if (!optional_setup) {
            fprintf(stderr, "%s: menu replay requires a race start\n", path);
            goto fail;
        }
        if (!load_start(input, optional_setup)) goto fail;
        if (input->native) return true;
        demo_enter(demo, &input->cursor, DEMO_RACE);
        if (demo_part_over(demo, &input->cursor)) {
            fprintf(stderr, "%s: no separate race input\n", path);
            goto fail;
        }
        input->begun = demo_race_begun(demo, 0);
        input->late = demo_race_late(demo, 0);
        input->second = demo_race_second(demo, 0) != LINK_SECOND_NONE;
        input->early = demo_race_early(demo, 0) != LINK_EARLY_NONE;
        /* Loading holds the recorded idle pad without spending a race word. */
        demo_pad(demo, &input->cursor, PHASE_ELSEWHERE, UINT32_MAX);
    }
    return true;
fail:
    ship_sim_input_close(input);
    return false;
}

static bool request(ShipSimInput *input, bool field)
{
    DemoCursor *cursor = &input->cursor;
    /* Stock checkpoints can extend a race beyond its last held word.
     * The shared cursor releases the pad on those fields and at a handoff. */
    if (demo_over(input->demo, cursor)) return false;
    demo_pad(input->demo, cursor, PHASE_RACE, UINT32_MAX);
    if (input->native) input->settings = cursor->settings;
    if (input->settings.race_timing == LINK_TIMING_SIMULATION) {
        ship_race_offer(&input->reports, (ShipRaceReport){
            .at = field ? input->next_field : input->now,
            .held = cursor->held, .axes = {cursor->controllers.axes[0], cursor->controllers.axes[1]},
            .brakes = cursor->controllers.airbrakes,
            .connected = {!(cursor->dev & DEV_UNPLUG(0)),
                          demo_pads(input->demo) == 2 && !(cursor->dev & DEV_UNPLUG(1))},
        }, field);
    }
    return true;
}

static bool report(const ShipSimInput *input, unsigned port, uint8_t *data, uint16_t *brakes)
{
    const DemoCursor *c = &input->cursor;
    const bool present = port < demo_pads(input->demo) && !(c->dev & DEV_UNPLUG(port));
    ship_psyz_pad_encode(data, present, (uint16_t)(c->held >> (16 * port)), c->controllers.axes[port]);
    *brakes = present ? (uint16_t)(c->controllers.airbrakes >> (16 * port)) : 0;
    return present;
}

static void store_poll(const ShipSimInput *input)
{
    ShipControllerPoll *poll = input->poll;
    poll->clock = input->clock;
    for (unsigned port = 0; port < 2; ++port)
        report(input, port, poll->current[port], &poll->current_airbrakes[port]);
}

void ship_sim_input_bind(ShipSimInput *input, ShipControllerPoll *poll)
{
    input->poll = poll;
    if (input->native) ship_controller_native_sticks(poll);
    /* Race setup decodes the loading pad before the first race poll.
     * Native races load with released buttons, legacy with the idle hold. */
    store_poll(input);
}

/* The driver stores one report per VBlank. Race input drains the whole ring,
 * retaining just the poll count and the most recent report per port. */
static bool poll_field(ShipSimInput *input)
{
    if (input->native) {
        if (!request(input, true)) return false;
        input->field_at = input->next_field;
        input->next_field += ship_race_field_ticks(&input->phase);
    } else if (input->field >= 3u + input->begun && (input->update || !input->restarts)) {
        /* Release, line, then the first shared word. G sees that word one
         * field later. A changed race clock on frame 1 skips a tape word. */
        if (!request(input, true)) return false;
        if (input->cursor.race_frames == 1 && (input->late || input->early || input->second))
            demo_skip(input->demo, &input->cursor);
        /* The host finishes on the request, one field before the stock
         * controller would latch that word. A following menu keeps polling. */
        if (demo_over(input->demo, &input->cursor)) return false;
    }
    ++input->field;
    input->clock = (int32_t)((uint32_t)input->clock + 20u);
    store_poll(input);
    return true;
}

/* Every published phase yields, even the last one. Consume its resume
 * request before starting another update: a tape can end at the yield. */
bool ship_sim_input_resume(ShipSimInput *input)
{
    if (input->pending_poll) {
        if (!poll_field(input)) return false;
        input->pending_poll = false;
    }
    return request(input, false);
}

static bool wait_deadline(ShipSimInput *input)
{
    while (input->next_field <= input->schedule.deadline)
        if (!poll_field(input)) return false;
    return true;
}

static void latch(ShipSimInput *input, ShipRaceInput *controls, bool substep)
{
    *controls = (ShipRaceInput){0};
    if (!substep) {
        controls->polls = (int32_t)(input->field - input->last_poll);
        input->last_poll = input->field;
    }
    if (input->settings.race_timing == LINK_TIMING_SIMULATION && (input->steps || input->scheduled_pal)) {
        if (substep && !input->immediate) return;
        const ShipRaceReport *sample = ship_race_report_at(&input->reports, input->now, input->immediate);
        for (unsigned port = 0; port < 2; ++port)
            controls->pad[port] = ship_race_report_pad(sample, port, &input->settings,
                input->immediate ? NULL : input->poll, input->samples[port], &controls->brakes[port], substep);
        return;
    }
    for (unsigned port = 0; port < 2; ++port) {
        if (input->immediate) {
            uint8_t *sample = input->samples[port];
            memcpy(sample, (uint8_t[]){0, 0, 0xff, 0xff, 0x80, 0x80, 0x80, 0x80}, 8);
            if (report(input, port, sample, &controls->brakes[port]) || !substep)
                controls->pad[port] = sample;
            if (!(link_settings_brakes(&input->settings, port) & LINK_BRAKE_ANALOG)) controls->brakes[port] = 0;
        } else if (!substep) {
            controls->pad[port] = ship_controller_pad(input->poll, (int32_t)port * 4);
            controls->brakes[port] = input->poll->current_airbrakes[port];
        }
    }
}

bool ship_sim_input_restart(ShipSimInput *input)
{
    /* Scheduled PAL leaves a flip one field away. Substeps flush the
     * queue, so the halted frame submits and retires its own picture. */
    if (!input->steps) {
        unsigned fields = input->handoff == FROM_SUBSTEPS ? 2u + !input->early :
                          input->handoff == FROM_SCHEDULED_PAL ? 1 : 2;
        while (fields--) if (!poll_field(input)) return false;
    }
    input->update = 0;
    input->begun = input->late = false;
    ++input->restarts;
    input->second = demo_restart_second(input->demo, input->restarts) != LINK_SECOND_NONE;
    input->early = demo_restart_early(input->demo, input->restarts) != LINK_EARLY_NONE;
    return true;
}

bool ship_sim_input_next(ShipSimInput *input, ShipRaceInput *controls, bool can_step)
{
    if (!input->native && demo_has_next_part(input->demo, &input->cursor) &&
        demo_part_over(input->demo, &input->cursor)) return false;
    if (input->steps) {
        if (can_step && !wait_deadline(input)) return false;
    } else {
        /* The first update normally runs on release; the next starts one
         * field later. A late second still leaves the third on its field. */
        unsigned fields = !input->update ? 1u + input->begun + input->late :
                          ship_race_interval(input->update - 1, input->early || input->second);
        /* Drain queued pictures before the line poll. A halt that cut
         * short a scheduled interval leaves two pictures instead of one.
         * Native tapes spend a word per field; stock tapes hold the pad. */
        if (!input->update && input->restarts && input->handoff != FROM_SUBSTEPS)
            fields += input->handoff == FROM_SCHEDULED_PAL ? 4 : 2;
        if (input->scheduled_pal && !can_step) fields = 1;
        /* A paused update following a substep flush has no warm-up flip. */
        if (input->update && input->handoff == FROM_SUBSTEPS) fields = 2;
        if (input->update == 1 && input->second) ++fields;
        for (unsigned i = 0; i < fields; ++i)
            if (!poll_field(input)) return false;
    }
    const uint32_t flags = input->settings.flags;
    if (input->native && !input->update) input->early = ship_race_early_flip(flags);
    input->steps = can_step ? (flags & LINK_SETTINGS_SIM_MASK) >> LINK_SETTINGS_SIM_SHIFT : 0;
    input->handoff = can_step ? CONTINUOUS_PAL : input->scheduled_pal ? FROM_SCHEDULED_PAL :
                     input->schedule.steps ? FROM_SUBSTEPS : CONTINUOUS_PAL;
    input->scheduled_pal = can_step && !input->steps && input->settings.race_timing == LINK_TIMING_SIMULATION;
    if (!input->steps) input->schedule = (ShipRaceSchedule){0};
    input->immediate = (input->steps || (can_step && input->settings.race_timing >= LINK_TIMING_SNAPSHOT)) &&
                       (flags & LINK_SETTINGS_INPUT_LAG) && !(flags & LINK_SETTINGS_INPUT_LAG_ORIGINAL);
    if (input->steps) {
        /* Every new schedule starts at the release field, including
         * pre-scheduler recordings that restart mid-tape. */
        if (!input->schedule.steps)
            input->schedule.deadline = input->field_at;
        /* The step clock starts at phase zero; the PAL bus keeps the
         * recorded phase. The two can differ by one CPU tick. When the
         * latch wins, that poll falls inside the PAL update, *before*
         * its checkpoint, rather than in the following step's wait. */
        input->pending_poll = input->next_field == input->schedule.deadline + 1;
        input->now = input->schedule.deadline;
        ship_race_schedule_begin(&input->schedule, input->schedule.deadline, input->steps);
    } else input->now = input->field_at;
    ++input->update;
    latch(input, controls, false);
    return true;
}

bool ship_sim_input_substep(ShipSimInput *input, ShipRaceInput *controls)
{
    if (!wait_deadline(input)) return false;
    input->now = input->schedule.deadline;
    ship_race_schedule_advance(&input->schedule);
    if (controls) latch(input, controls, true);
    return true;
}

void ship_sim_input_close(ShipSimInput *input)
{
    demo_close(input->demo);
    input->demo = NULL;
}

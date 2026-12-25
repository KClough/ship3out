/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#include "sim_boot.h"
#include "sim_input.h"
#include "sim_load.h"
#include "game_state.h"
#include "race_entry.h"
#include "semantic_native.h"
#include "settings_game.h"
#include "../disc_import.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static ShipGame game;
static ShipSimInput input;
static FILE *samples;

static uint64_t now(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) abort();
    return (uint64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

static void sample(SemBoundary at)
{
    if (!samples) return;
    semantic_native_sample_at(&game, at, input.field);
    const uint8_t *data;
    uint32_t size = (uint32_t)semantic_native_take(&data);
    if (size < SEM_HEADER_WORDS * 4 || fwrite(&size, sizeof size, 1, samples) != 1 ||
        fwrite(data, 1, size, samples) != size) {
        fprintf(stderr, "sim: cannot write semantic sample\n");
        exit(1);
    }
}

static int32_t poll_clock(ShipGame *owner)
{
    (void)owner;
    return input.clock;
}

static bool import_ghost(void)
{
    ShipTrial *trial = &game.session.trial;
    const uint8_t *ghost = demo_race_ghost(input.demo);
    if (!ghost || input.setup.ghost_bytes < sizeof trial->image) return false;
    memcpy(trial->image, ghost, sizeof trial->image);
    size_t length = input.setup.ghost_bytes - sizeof trial->image;
    if (length) {
        trial->poses = malloc(length);
        if (!trial->poses) return false;
        memcpy(trial->poses, ghost + sizeof trial->image, length);
        trial->pose_count = length / LINK_TRIAL_POSE_BYTES;
    }
    return ship_trial_import(trial, (input.setup.rules & LINK_RACE_DETACHED_GHOST) != 0) &&
        trial->track == input.setup.track && trial->speed == input.setup.speed && trial->ship == input.setup.team[0];
}

static bool run(void)
{
    game.port_settings.values = input.settings;
    ship_settings_original_apply(&game, &input.setup.original);
    ship_race_demo_select(&game, &input.setup);
    if (input.setup.ghost_bytes && !import_ghost()) {
        fprintf(stderr, "sim: invalid or missing trial ghost\n");
        return false;
    }
    const RosterEntry *entry = &game.entry;
    ship_controller_calibrate(&game.poll, 0, (int8_t)entry->p1_twist_center_offset,
                              entry->p1_twist_dead_zone, entry->p1_twist_endpoint, 0, 255);
    ship_controller_calibrate(&game.poll, 4, entry->p2_twist_center_offset,
                              entry->p2_twist_dead_zone, entry->p2_twist_endpoint, 0, 255);
    ship_sim_input_bind(&input, &game.poll);
    /* Direct races keep the startup roster roll. Only menu exports
     * carry a later BIOS state, which may itself be zero. */
    if (!demo_race_setup(input.demo)) game.bios_random.state = input.bios_seed;
    ship_game_race_session(&game);
    sample(SEM_AT_SESSION_ENTER);
    ship_race_demo_progress(&game, &input.setup);
    ship_sim_load(&game);
    ship_race_demo_prepare(&game, NULL, &input.setup, false);
    ship_game_race_reset(&game, game.frontend_result, poll_clock(&game));
    game.race.event_page = input.setup.page;
    sample(SEM_AT_START);
    uint64_t elapsed = 0;
    unsigned updates = 0;
    ShipRaceInput controls;
    for (;;) {
        /* A subdivided update publishes before its final deadline wait.
         * PAL instead consumes its fields before the next update exists.
         * The tape can end at either of those input requests. */
        const bool before_wait = input.native && input.steps;
        if (before_wait) sample(SEM_AT_UPDATE);
        if (!ship_sim_input_next(&input, &controls, ship_game_race_can_step(&game))) goto tape_end;
        if (!before_wait) sample(SEM_AT_UPDATE);
        if (input.native) {
            game.port_settings.values = input.settings;
            game.race_menu.blind = true;
            game.race_menu.resume = input.cursor.resume ? *input.cursor.resume : (LinkRaceResume){0};
        }
        const uint64_t started = now();
        ++updates;
        game.fixed_race = input.steps != 0;
        game.motion_step = (ShipMotionStep){input.steps, 0};
        game.presentation_steps = input.steps;
        game.immediate_race_input = input.immediate;
        ship_game_race_begin_tick(&game);
        if (!ship_game_race_controls(&game, &controls)) {
            ship_game_race_leave(&game, true);
            break;
        }
        ShipRaceTick tick = ship_game_race_tick(&game, poll_clock);
        if (tick.exit != SHIP_RACE_STAY) {
            ship_game_race_leave(&game, tick.exit == SHIP_RACE_RESET);
            break;
        }
        const ShipRaceCommit timing = {.audio_at = input.scheduled_pal ? input.next_field : input.now};
        const bool restart = ship_game_race_complete(&game, NULL, timing);
        if (input.steps && !ship_sim_input_resume(&input)) goto tape_end;
        if (restart) {
            if (!ship_sim_input_restart(&input)) goto tape_end;
            ship_game_race_reset(&game, game.race.playback_mode == 2 ? 2 : 0, poll_clock(&game));
            sample(SEM_AT_START);
        } else if (input.steps && ship_game_race_can_step(&game)) {
            for (unsigned phase = 1; phase < input.steps; ++phase) {
                const ShipRacePhase action = ship_game_race_phase(&game, &tick);
                if (!ship_sim_input_substep(&input, action == SHIP_STEP_SKIP ? NULL : &controls)) goto tape_end;
                if (action == SHIP_STEP_SKIP) continue;
                if (action == SHIP_STEP_CAMERA || action == SHIP_STEP_MOTION)
                    ship_game_race_integrate(&game, phase, input.immediate ? &controls : NULL);
                if (!ship_sim_input_resume(&input)) goto tape_end;
            }
        }
        elapsed += now() - started;
    }
    sample(SEM_AT_SESSION_EXIT);
    /* A tape can stop mid-frame. Only an actual race exit has an exit sample. */
tape_end:;
    const Ship *ship = &race_ships[race_primary_racer_index];
    printf("updates=%u ticks=%d time=%d lap=%d position=%d,%d,%d simulation_ns=%" PRIu64 "\n",
           updates, game.race.frame_clock, ship->race_time, ship->lap_number,
           ship->pos.vx, ship->pos.vy, ship->pos.vz, elapsed);
    return updates != 0;
}

int main(int argc, char **argv)
{
    if (argc < 3 || argc > 4) {
        fprintf(stderr, "usage: %s ASSETS|DISC.chd|DISC.cue DEMO [MENU-SETUP]\n", argv[0]);
        return 2;
    }
    if (!ship_sim_input_open(&input, argv[2], argc == 4 ? argv[3] : NULL)) return 1;
    ShipDisc disc = {0};
    DiscImport job = {0};
    const char *extension = strrchr(argv[1], '.');
    const bool image = extension && (!strcasecmp(extension, ".chd") || !strcasecmp(extension, ".cue"));
    if (image && !disc_image_open(&job, argv[1], &disc)) {
        fprintf(stderr, "sim: %s\n", job.error);
        return 1;
    }
    if (!ship_sim_open(&game, argv[1], image ? &disc : NULL)) return 1;
    const char *path = getenv("SHIP3OUT_RACE_AUDIT");
    if (path && *path && !(samples = fopen(path, "wb"))) { perror(path); return 1; }
    bool ok = run();
    if (samples && fclose(samples)) { perror(path); ok = false; }
    ship_sim_close(&game);
    ship_sim_input_close(&input);
    return !ok;
}

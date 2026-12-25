/* Renderer-free race for the DS: race 1's start and race input, recorded by
 * the normal ROM (DRV_RECORD_RACE), replayed through the shared simulation
 * as tools' ship3out-sim does, built with SHIP_NO_DISPLAY and SHIP_NO_SPU.
 * Prints the same state sums as DRV_STATE_SUM and the logic time per update. */
#include "game_main.h"
#include "game_state.h"
#include "race_entry.h"
#include "settings_game.h"
#include "sim_boot.h"
#include "sim_load.h"
#include "sim_start.h"
#include "drv.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>

typedef struct { int32_t polls; uint16_t brakes; uint8_t has_pad, pad[8]; uint8_t clocks; int32_t clock[4]; } RecUpdate;
extern const uint8_t sim_start_bytes[], sim_settings_bytes[], sim_updates_bytes[];
extern const unsigned sim_start_size, sim_settings_size, sim_updates_size;

const char *drv_stage = "boot";
uint32_t drv_race_updates, drv_menu_frames;
static ShipGame game;
static RecUpdate current;
static unsigned clock_index;

static int32_t recorded_clock(ShipGame *owner)
{
    (void)owner;
    const unsigned sample = clock_index++;
    return sample < current.clocks ? current.clock[sample] : 0;
}

static void state_sum(uint32_t update)
{
    uint32_t h = 2166136261u;
    for (int32_t i = 0; i < race_racer_count; ++i) {
        const Ship *s = &race_ships[i];
        const uint32_t w[7] = { (uint32_t)s->pos.vx, (uint32_t)s->pos.vy, (uint32_t)s->pos.vz,
                                (uint32_t)s->vel.vx, (uint32_t)s->vel.vy, (uint32_t)s->vel.vz, s->speed };
        for (int k = 0; k < 7; ++k) h = (h ^ w[k]) * 16777619u;
    }
    fprintf(stderr, "state sum at update %lu: %08lx\n", (unsigned long)update, (unsigned long)h);
}

uint32_t ds3d_now(void); /* cpuGetTiming: the bus clock, 33513982 Hz */
static double ms(uint64_t t) { return t * 1000.0 / 33513982.0; }

int drv_run(const char *assets, bool movies)
{
    (void)movies;
    ShipSimStart start;
    if (sim_start_size != sizeof start ||
        (sim_settings_size != sizeof(LinkSettings) && sim_settings_size != offsetof(LinkSettings, rewind_mode) &&
         sim_settings_size != offsetof(LinkSettings, race_timing)) ||
        !sim_updates_size || sim_updates_size % sizeof current) {
        fprintf(stderr, "sim: recording does not match this build\n");
        return 1;
    }
    const unsigned sim_update_count = sim_updates_size / sizeof current;
    memcpy(&start, sim_start_bytes, sizeof start);
    drv_stage = "sim open";
    if (!ship_sim_open(&game, assets, NULL)) return 1;
    game.port_settings.values.race_timing = LINK_TIMING_RETAIL;
    game.port_settings.values.rewind_mode = LINK_REWIND_UNAVAILABLE;
    memcpy(&game.port_settings.values, sim_settings_bytes, sim_settings_size);
    ship_settings_original_apply(&game, &start.setup.original);
    ship_race_demo_select(&game, &start.setup);
    const RosterEntry *entry = &game.entry;
    ship_controller_calibrate(&game.poll, 0, (int8_t)entry->p1_twist_center_offset,
                              entry->p1_twist_dead_zone, entry->p1_twist_endpoint, 0, 255);
    ship_controller_calibrate(&game.poll, 4, entry->p2_twist_center_offset,
                              entry->p2_twist_dead_zone, entry->p2_twist_endpoint, 0, 255);
    game.poll.clock = start.clock;
    game.bios_random.state = start.bios_seed;
    drv_stage = "sim load";
    ship_game_race_session(&game);
    ship_race_demo_progress(&game, &start.setup);
    ship_sim_load(&game);
    ship_race_demo_prepare(&game, NULL, &start.setup, false);
    ship_game_race_reset(&game, game.frontend_result, start.clock);
    drv_stage = "sim race";
    fprintf(stderr, "sim: replaying %u updates\n", sim_update_count);
    uint64_t total = 0, block = 0, worst = 0;
    for (unsigned update = 0; update < sim_update_count; ++update) {
        memcpy(&current, sim_updates_bytes + update * sizeof current, sizeof current);
        if (current.clocks > 4 || current.has_pad > 1) {
            fprintf(stderr, "sim: invalid recording at update %u\n", update);
            return 1;
        }
        clock_index = 0;
        const uint32_t t0 = ds3d_now();
        ship_game_race_begin_tick(&game);
        const ShipRaceInput controls = {
            .pad = {current.has_pad ? current.pad : NULL, NULL},
            .brakes = {current.brakes, 0},
            .polls = current.polls,
        };
        if (!ship_game_race_controls(&game, &controls)) break;
        const ShipRaceTick tick = ship_game_race_tick(&game, recorded_clock);
        if (clock_index != current.clocks) {
            fprintf(stderr, "sim: update %u requested %u of %u clock samples\n", update, clock_index, current.clocks);
            return 1;
        }
        if (tick.exit != SHIP_RACE_STAY) {
            ship_game_race_leave(&game, tick.exit == SHIP_RACE_RESET);
            break;
        }
        const bool restart = ship_game_race_complete(&game, NULL, (ShipRaceCommit){0});
        const uint32_t t = ds3d_now() - t0;
        total += t; block += t;
        if (t > worst) worst = t;
        ++drv_race_updates;
        if (update % 250 == 0) state_sum(update);
        if (update % 250 == 249) {
            fprintf(stderr, "SIM updates %u..%u: %.2f ms per update, worst %.2f ms\n",
                    update - 249, update, ms(block) / 250, ms(worst));
            block = worst = 0;
        }
        if (restart) {
            fprintf(stderr, "sim: race restarted at update %u, stopping\n", update);
            break;
        }
    }
    fprintf(stderr, "SIM total %lu updates: %.2f ms per update\n", (unsigned long)drv_race_updates,
            ms(total) / (drv_race_updates ? drv_race_updates : 1));
    fprintf(stderr, "sim done\n");
    return 0;
}

void drv_heap_bounds(uintptr_t b[4]) { b[0] = b[1] = b[2] = b[3] = 0; }
void drv_heap_usage(unsigned *temp_kib, unsigned *main_kib) { *temp_kib = *main_kib = 0; }

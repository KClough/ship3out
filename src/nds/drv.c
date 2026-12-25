/* Minimal driver for ship3out's native game code (G) without the window
 * link: runs the original game loop directly, pressing Cross on a timer.
 * Shared by the host prototype and the DS build. */
#include "game_main.h"
#include "camera_player.h"
#include "circuit_ops.h"
#include "game_state.h"
#include "heap.h"
#include "pal.h"
#include "pad_native.h"
#include "racer_effects.h"
#include "sound_game.h"
#include "ship_physics.h"
#include "start_control.h"
#ifdef DRV_AUTO_LAP
#include "ai_control.h"
#endif
#include "race_entry.h"
#include "race_compat.h"
#include "wipe/gpu.h"
#include "wipe/pad.h"
#include "wipe/link.h"
#include <libetc.h>
#include <stdio.h>
#include <string.h>
#include "drv.h"
#include "dashboard.h"
#ifdef DRV_RECORD_RACE
#include "sim_start.h"
#endif
#if defined(DRV_SCENE_RECORD)
#include "scene_record.h"
#ifdef SCENE_MEM_LOG
void ship_scene_mem_report(void);
#endif
#endif

/* Measurement switches (all off by default):
 * DRV_SCENE_RECORD=<distance> records the window renderers' scene stream
 *   (no texture mirror: the DS has none) and retires every scene at once;
 *   tools/measure-scene.sh describes the measurement patch and extra
 *   memory needed to fit the recorder on the DS;
 * DRV_STATE_SUM prints a checksum of every ship's position, speed and
 *   velocity each 250 updates, to show drawing never changes the race. */
#ifdef DRV_STATE_SUM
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
#endif

static ShipGame game;
static ShipGameHost game_host;
static uint32_t fields;

const char *drv_stage = "boot";
uint32_t drv_race_updates, drv_menu_frames;
#if defined(DS_MEMORY_STATS) && defined(SHIP_DS3D)
/* The retail field called "used" is the remaining free payload. Include
 * headers and arena alignment losses, even for untouched packet buffers. */
static unsigned peak_temp, peak_main, peak_both;

static void sample_heaps(void)
{
    unsigned temp = SHIP_GAME_TEMP_BYTES - ship_temp_heap->used;
    unsigned main = SHIP_GAME_MAIN_BYTES - ship_main_heap->used;
    if (temp > peak_temp) peak_temp = temp;
    if (main > peak_main) peak_main = main;
    if (temp + main > peak_both) peak_both = temp + main;
}

void *__real_ship_heap_alloc_front(heap_blk *, u32);
void *__real_ship_heap_alloc_rear(heap_blk *, u32);

static void *record_alloc(heap_blk *heap, u32 size, void *p)
{
    if (!p)
        fprintf(stderr, "heap failure %s: %s request=%u free=%u\n", drv_stage,
                heap == ship_temp_heap ? "temp" : "main", size, heap->used);
    sample_heaps();
    return p;
}

void *__wrap_ship_heap_alloc_front(heap_blk *heap, u32 size)
{
    return record_alloc(heap, size, __real_ship_heap_alloc_front(heap, size));
}

void *__wrap_ship_heap_alloc_rear(heap_blk *heap, u32 size)
{
    return record_alloc(heap, size, __real_ship_heap_alloc_rear(heap, size));
}

void drv_heap_report(void)
{
    sample_heaps();
    fprintf(stderr, "arenas %s: temp=%u main=%u combined=%u bytes peak\n",
            drv_stage, peak_temp, peak_main, peak_both);
    peak_temp = peak_main = peak_both = 0;
    sample_heaps();
}
#endif

static void field_boundary(void)
{
    ++fields;
#ifndef DRV_LIVE_INPUT
    uint16_t held = drv_buttons(fields);
    ship_psyz_pad_input(0, true, held, 0, 0, false);
#ifdef DRV_TRACE_MENU
    { static uint16_t lh; if (held != lh) { fprintf(stderr, "pad f%lu %04x\n", (unsigned long)fields, held); lh = held; } }
#endif
#endif
    drv_field(fields);
}

#ifdef DRV_RECORD_RACE
/* DRV_RECORD_RACE prints race 1's start and every update's race input and
 * clock samples ("SIMSTART"/"SIMIN" lines), for the renderer-free replay. */
static ShipSimStart rec_start;
static void rec_hex(const char *tag, const void *p, size_t n)
{
    const uint8_t *b = p;
    fprintf(stderr, "%s ", tag);
    for (size_t i = 0; i < n; ++i) fprintf(stderr, "%02x", b[i]);
    fprintf(stderr, "\n");
}
typedef struct { int32_t polls; uint16_t brakes; uint8_t has_pad, pad[8]; uint8_t clocks; int32_t clock[4]; } RecUpdate;
static RecUpdate rec_now;
static bool rec_on, rec_done;
void drv_record_controls(const ShipRaceInput *input)
{
    if (!rec_on) return;
    rec_now = (RecUpdate){ .polls = input->polls, .brakes = input->brakes[0], .has_pad = input->pad[0] != NULL };
    if (input->pad[0]) memcpy(rec_now.pad, input->pad[0], 8);
}
static int32_t rec_clock(ShipGame *g)
{
    const int32_t v = ship_game_race_clock(g);
    if (rec_on) {
        if (rec_now.clocks == 4) {
            fprintf(stderr, "SIMIN clock sample overflow\n");
            rec_on = false;
        } else {
            rec_now.clock[rec_now.clocks++] = v;
        }
    }
    return v;
}
#endif

static void before_submit(ShipGame *owner, uint64_t at, unsigned early)
{
    drv_mark(DRV_MARK_BUILD);
    ship_race_compat_commit(owner, at, early);
}

static bool race_main(void)
{
#ifdef SHIP_DS3D
    bool paused = false;
#endif
    for (uint32_t update = 0;; ++update) {
#ifdef DRV_AUTO_LAP
        /* Repeatable texture-cache stress run with DS_SCRIPTED_INPUT:
         * take over after launch and follow Porto Kora past the gulls. */
        if (update == 210) {
            Ship *s = &race_ships[race_primary_racer_index];
            s->handler = ship_ai_control;
            s->autopilot_time_left = 30000;
        }
        if (update % 25 == 0) {
            int near = 0;
            for (int i = 0; i < game.race.birds.count; ++i)
                near += game.race.birds.entries[i].shown && game.race.birds.entries[i].depth_class == 2;
            fprintf(stderr, "lap test %lu birds %d speed %d\n", (unsigned long)update, near, race_ships[race_primary_racer_index].speed);
        }
#endif
#ifdef DRV_LIVE_INPUT
        ship_psyz_pad_input(0, true, drv_live_buttons(paused, update == 0), 0, 0, false);
#endif
        ShipRaceTick tick;
#ifdef DRV_RECORD_RACE
        /* ship_game_race_frame, with the clock samples recorded. */
        if (!ship_game_race_frame_input(&game)) break;
        tick = ship_game_race_tick(&game, rec_clock);
        ship_game_race_publish_world(&game);
        if (rec_on) rec_hex("SIMIN", &rec_now, sizeof rec_now);
        rec_now.clocks = 0;
        if (tick.exit != SHIP_RACE_STAY) {
            ship_game_race_exit(&game, tick.exit == SHIP_RACE_RESET);
            break;
        }
#else
        if (!ship_game_race_frame(&game, &tick)) break;
#endif
        drv_mark(DRV_MARK_LOGIC);
        const ShipRaceCommit timing = ship_game_race_plan(&game, update, LINK_EARLY_NONE, before_submit);
        const bool restart = ship_game_race_present(&game, false, timing);
        drv_mark(DRV_MARK_SUBMIT);
#ifdef DRV_SCENE_RECORD
        const char *error = ship_scene_defer(UINT32_MAX);
        if (error) {
            fprintf(stderr, "scene recording failed: %s\n", error);
            return false;
        }
#endif
#ifdef DRV_STATE_SUM
        if (update % 250 == 0) state_sum(update);
#endif
#if defined(DRV_SCENE_RECORD) && defined(SCENE_MEM_LOG)
        if (update == 24 || update % 250 == 0) ship_scene_mem_report();
#endif
#ifdef SHIP_DS3D
        const bool pause = race_countdown_state.halt == 1 && !race_countdown_state.run_on &&
                           !race_countdown_state.countdown_phase;
        if (paused && !pause) ship_game_autosave(&game);
#ifdef DS_DASHBOARD
        if (!(update % 3) || pause != paused) dashboard_race(&game, pause);
#endif
        paused = pause;
#endif
        ++drv_race_updates;
        drv_race_update(update, race_countdown_state.started);
#ifdef DRV_HEAP_SWEEP
        if (update == 2) {
            ship_game_race_exit(&game, false);
            break;
        }
#endif
        if (restart) {
            ship_game_race_restart(&game, game.race.playback_mode == 2 ? 2 : 0, ship_game_race_clock(&game));
            while (game.host->frame.busy) ship_psyz_advance_to(ship_psyz_clock()->next_field);
            ship_psyz_advance_to(ship_psyz_clock()->next_field);
        }
    }
    return false;
}

static void enter_stage(const char *stage)
{
#if defined(DS_MEMORY_STATS) && defined(SHIP_DS3D)
    extern void ds_memory_report(void);
    ds_memory_report();
#endif
    drv_stage = stage;
}

static void game_main(bool movies)
{
    drv_stage = "boot";
#ifdef DS_DASHBOARD
    dashboard_loading("STARTING SYSTEMS", 1);
#endif
    ship_game_boot(&game, 0);
#ifdef DRV_LIVE_INPUT
    game.immediate_race_input = true;
#endif
    if (movies) {
        ship_game_movie(&game, 2);
        ship_game_movie(&game, 0);
        ship_game_movie(&game, 1);
    }
    enter_stage("startup");
#ifdef DS_DASHBOARD
    dashboard_loading("LOADING AUDIO", 2);
#endif
    ship_game_startup(&game);
#ifdef DRV_HEAP_SWEEP
    bool returning = false;
#endif
    for (;;) {
        enter_stage("frontend load");
#ifdef DS_DASHBOARD
        dashboard_loading("LOADING FRONT END", 3);
#endif
#ifdef SHIP_DS_MENU
        _Static_assert(sizeof(heap_blk) <= 32, "menu overlay header");
        drv_load_menu(game.heaps->temp_heap, sizeof game.heaps->temp_heap);
#endif
        ship_game_frontend_open(&game);
        ship_game_frontend_begin(&game);
#ifdef DS_DASHBOARD
        dashboard_loading("LOADING GRAPHICS", 4);
#endif
        ship_game_frontend_assets(&game);
        ship_game_frontend_finish(&game);
        enter_stage("menu");
#ifdef DRV_LIVE_INPUT
        bool first_poll = true;
#endif
        while (!game.session.quit) {
#ifdef DRV_LIVE_INPUT
            ship_psyz_pad_input(0, true, drv_live_buttons(true, first_poll), 0, 0, false);
            first_poll = false;
#endif
            ship_game_frontend_poll(&game);
#ifdef DRV_TRACE_MENU
            {
                static int16_t last[8]; static int lscr = -1;
                ShipFrontendRuntime *f = &game.host->frontend; int ch = f->screen != lscr;
                for (int k = 0; k < 8; ++k) ch |= f->pages[k].selected != last[k];
                if (ch) {
                    fprintf(stderr, "menu f%lu scr %d sel", (unsigned long)fields, (int)f->screen);
                    for (int k = 0; k < 8; ++k) fprintf(stderr, " %d", (last[k] = f->pages[k].selected));
                    fprintf(stderr, "\n");
                    lscr = f->screen;
                }
            }
#endif
            ship_game_frontend_draw(&game);
#ifdef DS_DASHBOARD
            dashboard_menu(&game);
#endif
            drv_mark(DRV_MARK_BUILD);
#ifdef SHIP_DS3D
            const int screen = game.host->frontend.screen;
#endif
            ship_game_frontend_input(&game);
#ifdef SHIP_DS3D
            if (screen != game.host->frontend.screen || game.session.quit) ship_game_autosave(&game);
#endif
            if (game.session.quit == SHIP_FRONTEND_EXIT) break;
            ship_game_frontend_present(&game);
            ++drv_menu_frames;
            drv_menu_frame();
#ifdef DRV_HEAP_SWEEP
            if (returning) {
                fprintf(stderr, "heap sweep complete\n");
                return;
            }
#endif
        }
        if (game.session.quit == SHIP_FRONTEND_EXIT) return;
        enter_stage("race load");
#if DRV_HEAP_SWEEP == 2
        LinkRaceSetup setup;
        ship_race_demo_capture(&game, &setup);
        ship_race_demo_line(&game, &setup);
        setup.team[1] = (setup.team[0] + 1) % LINK_RACE_NO_TEAM;
        ship_race_demo_select(&game, &setup);
#endif
        ship_game_frontend_end(&game);
        ship_game_race_session(&game);
#ifdef DRV_RECORD_RACE
        if (!rec_done) ship_race_demo_capture(&game, &rec_start.setup);
#endif
#ifdef DRV_HEAP_SWEEP
        /* Exercise every course, then reload the first after 22 unloads. */
        unsigned course = 0;
#endif
        for (;;) {
#ifdef DRV_HEAP_SWEEP
            game.entry.track_id = course % 22 + 1;
            fprintf(stderr, "heap sweep: track %u\n", (unsigned)game.entry.track_id);
#endif
#ifdef DS_DASHBOARD
            dashboard_loading("LOADING CIRCUIT", 1);
#endif
            ship_game_race_resources(&game);
#ifdef DS_DASHBOARD
            dashboard_loading("BUILDING GRID", 3);
#endif
            ship_game_race_build(&game);
            ship_game_race_trails(&game);
            ship_circuit_fix_visibility(&game.race.circuit);
            ship_circuit_clear_marks(&game.race.circuit.circuit);
            ship_game_race_begin(&game);
            ship_game_race_scene(&game);
            ship_game_race_setup(&game);
#ifdef DRV_RECORD_RACE
            const bool rec_first = !rec_done;
            if (rec_first) ship_race_demo_prepare(&game, &rec_start.setup, NULL, true);
#endif
            ship_game_race_restart(&game, game.frontend_result, ship_game_race_clock(&game));
            ship_psyz_advance_to(ship_psyz_clock()->next_field);
#ifdef DRV_RECORD_RACE
            if (rec_first) {
                /* As the host exports a menu tape's start, at the line. */
                ship_race_demo_line(&game, &rec_start.setup);
                rec_start.setup.pal_phase = ship_psyz_field_phase();
                rec_start.clock = game.poll.clock;
                rec_start.bios_seed = game.bios_random.state;
                rec_hex("SIMSTART", &rec_start, sizeof rec_start);
                rec_hex("SIMSETTINGS", &game.port_settings.values, sizeof game.port_settings.values);
                rec_on = true;
                rec_done = true;
            }
#endif
            enter_stage("race");
#ifdef DRV_SCENE_RECORD
            ship_scene_enable(DRV_SCENE_RECORD);
#endif
#ifdef DS_DASHBOARD
            dashboard_grid(&game);
#endif
            drv_race_start();
            race_main();
#ifdef SHIP_DS3D
            ship_game_autosave(&game);
#endif
#ifdef DRV_RECORD_RACE
            rec_on = false;
#endif
#ifdef DRV_SCENE_RECORD
            ship_scene_enable(0);
#endif
            enter_stage("race end");
            ship_game_race_unload(&game);
#ifdef DRV_HEAP_SWEEP
            if (++course == 23) {
                /* The circuit has overwritten menu code and lookup tables. */
                returning = true;
                break;
            }
            race_phase = game.entry.saved_race_phase;
#else
            if (!ship_game_race_next(&game)) break;
#endif
            enter_stage("race load");
        }
    }
}

int drv_run(const char *assets, bool movies)
{
    if (!ship_game_open(&game, &game_host, assets)) return 1;
    drv_opened(game.executable.image, game.executable.base, game.executable.size);
    ship_psyz_pad_input(0, true, 0, 0, 0, false);
    ship_psyz_pad_input(1, false, 0, 0, 0, false);
    ship_psyz_field_boundary(field_boundary);
    game_main(movies);
    return 0;
}

/* Touched 4 KiB pages of each heap (a page with any non-zero byte). */
static unsigned touched(const uint8_t *p, size_t n)
{
    unsigned pages = 0;
    for (size_t at = 0; at < n; at += 4096) {
        const uint8_t *q = p + at; size_t m = n - at < 4096 ? n - at : 4096;
        for (size_t i = 0; i < m; i++) if (q[i]) { pages++; break; }
    }
    return pages;
}
void drv_heap_bounds(uintptr_t b[4])
{
    b[0] = (uintptr_t)game.heaps->temp_heap; b[1] = b[0] + sizeof game.heaps->temp_heap;
    b[2] = (uintptr_t)game.heaps->main_heap; b[3] = b[2] + sizeof game.heaps->main_heap;
}
void drv_heap_usage(unsigned *temp_kib, unsigned *main_kib)
{
    *temp_kib = touched(game.heaps->temp_heap, sizeof game.heaps->temp_heap) * 4;
    *main_kib = touched(game.heaps->main_heap, sizeof game.heaps->main_heap) * 4;
}

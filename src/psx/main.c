#include "psx.h"
#include "game_state.h"
#include "circuit_ops.h"
#include "ship_abort.h"
#include "frame_internal.h"
#include "racer_effects.h"
#include "file_io.h"
#include "heap.h"
#include <libcd.h>
#include <libetc.h>
#include <stdio.h>

ShipGame game __attribute__((section(".bss.psx_low")));
static ShipGameHost game_host __attribute__((section(".bss.psx_low")));

uint32_t psx_tick_ms;
/* Written by P's input probe; a standalone disc leaves both controls off. */
volatile uint32_t psx_race_view;
bool psx_boot_ntsc, psx_menu_ntsc, psx_ntsc;
uint8_t psx_field_phase;

/* Adjust the resident layout once per change, not the packets every frame.
 * Positive rows are top anchors, negative rows bottom anchors. In horizontal
 * split the inner edges (mode 3 bottom and mode 4 top) stay at the divider. */
static void inset_hud(int inset)
{
    extern int32_t hud_layout_modes[106][5];
    static const int8_t rows[] = {
        -6,-7,-8,-9,-10,-11, -13,-17, 21,23,25,27,29,31,33,
        -39,-40,-41,-42,-43, -45,-47,-49,-51,-53, 55,57,61,
        -63,-65,69,-71,-73,75,77,-79,81,83, -90,-91,-92,-93,-94,
        -97,99,-101,-103,105,
    };
    for (unsigned i = 0; i < sizeof rows; ++i) {
        int row = rows[i];
        int32_t *y = hud_layout_modes[row < 0 ? -row : row];
        for (unsigned mode = 0; mode < 5; ++mode)
            if (y[mode] && mode != (row < 0 ? 3 : 4))
                y[mode] += row < 0 ? -inset : inset;
    }
}

/* Keep the PAL drawing coordinates and 256-line VRAM page stride. NTSC
 * scans the middle 240 lines of each page, not part of the next page. */
void psx_video_setup(ShipDisplay *display, bool ntsc)
{
    SetVideoMode(ntsc ? MODE_NTSC : MODE_PAL);
    if (ntsc != psx_ntsc) inset_hud(ntsc ? 12 : -12);
    psx_ntsc = ntsc;
    psx_field_phase = 0;
    for (unsigned i = 0; i < 2; ++i) {
        DISPENV *env = &display->display[i];
        env->disp.y = i * 256 + (ntsc ? 8 : 0);
        env->disp.h = ntsc ? 240 : 256;
        env->screen.y = ntsc ? 0 : 18;
        env->screen.h = env->disp.h;
    }
}

void psx_publish_pad(ShipGame *source)
{
    ShipControllerPoll *poll = &source->poll;
    ShipFrame *frame = &source->host->frame;
    ship_frame_enter(frame);
    /* Keep samples newer than this deadline for catch-up ticks. The
     * counter is the number of fields since the last stored sample. */
    const unsigned fields = ((uint32_t)poll->clock - psx_tick_ms) / 20;
    const unsigned newer = (fields + poll->delay - poll->counter) / (poll->delay + 1);
    const unsigned available = (poll->write_index - poll->read_index) & 15;
    const unsigned due = available > newer ? available - newer : 0;
    poll->published = (poll->read_index + due) & 15;
    /* The first tick can inherit an entire ring from the loading screen. */
    if (due > 2) poll->read_index = (poll->published - 2) & 15;
    ship_frame_leave(frame);
}

#ifdef SHIP_PSX_DYNAMIC
#ifndef PSX_DEFAULT_FPS
#define PSX_DEFAULT_FPS PSX_FPS_UNLIMITED
#endif
PsxFps psx_fps = PSX_DEFAULT_FPS;
PsxFps psx_menu_fps;

void psx_video_apply(PsxFps fps, bool ntsc)
{
    psx_fps = fps;
    if (ntsc == psx_ntsc) return;
    ship_frame_enter(&game.host->frame);
    psx_video_setup(&game.host->display, ntsc);
    ship_frame_leave(&game.host->frame);
}

const bool psx_interpolate = true;
#else
const bool psx_interpolate = false;
#endif

#ifdef SHIP_PSX_FIXED
const bool psx_fixed = true;

static bool wait_tick(void)
{
    ShipFrame *frame = &game_host.frame;
    for (;;) {
        ship_frame_enter(frame);
        const int32_t late = (int32_t)((uint32_t)game.poll.clock - psx_tick_ms);
        /* A late tick starts recovery. End it as soon as we have time
         * to wait for input, not just when we reach the current field. */
        if (late != 0) frame->recover = late > 0;
        if (frame->busy && !frame->period) ship_frame_try_flip(frame);
        const bool pending = frame->busy;
        ship_frame_leave(frame);
#ifdef SHIP_PSX_DYNAMIC
        /* Six pictures span five PAL updates. Allow the double picture
         * two fields of debt; never shift the input deadline. */
        if (late >= 0 && psx_fps == PSX_FPS_30 && !race_split_screen) return late > 40;
#endif
        if (late >= 0) return late >= 40;
        if (!pending) VSync(0);
    }
}
#else
const bool psx_fixed = false;
#endif

extern void psx_flush_cache(void);
extern uint8_t __arena[], __boot_end[], __menu_end[], __loader_end[];
_Static_assert(sizeof(heap_blk) <= 32, "overlay header space");

static void load_overlay(const char *path, uint8_t *end)
{
    const size_t bytes = (uintptr_t)end - (uintptr_t)__arena;
    if (ship_file_size(&game.files, path) != bytes ||
        ship_read_file(&game.files, path, __arena) != bytes) abort();
    psx_flush_cache();
}

/* Course texture descriptors retire together at arena reset. Frontend
 * textures, in contrast, must remain individually freeable. */
static QuadTextureResource *course_textures;
static int texture_slots = -1;

QuadTextureResource *psx_alloc_texture(void)
{
    if (texture_slots < 0 || ship_active_heap != ship_temp_heap)
        return ship_heap_alloc_rear(ship_active_heap, sizeof(QuadTextureResource));
    if (!texture_slots) {
        texture_slots = 16;
        course_textures = ship_heap_alloc_rear(ship_temp_heap, texture_slots * sizeof *course_textures);
        if (!course_textures) abort();
    }
    return &course_textures[--texture_slots];
}

static __attribute__((noinline, section(".load_entry"))) void build_course(void)
{
    texture_slots = 0;
    ship_game_race_resources(&game);
    ship_game_race_build(&game);
    texture_slots = -1;
    course_textures = NULL;
    /* The menu and race share the same loader. Drop even the last TOC
     * and input window before starting the countdown. */
    ship_archive_close();
}

static __attribute__((noinline, section(".handoff"))) void load_course(void)
{
    /* Stop CD-DA before the first data seek, not inside the loader. */
    ship_game_music_fade(&game);
    load_overlay("\\COURSE.BIN;1", __loader_end);
    /* The first block owns the loader until its last instruction returns.
     * Release just that block, keeping all course allocations in place. */
    ship_heap_reset(ship_temp_heap, __loader_end);
    build_course();
    ship_heap_free(ship_temp_heap, (uintptr_t)(ship_temp_heap + 1));
}

static __attribute__((noinline)) void race(void)
{
    load_course();
    psx_racing = true;
    ship_game_race_trails(&game);
    ship_circuit_fix_visibility(&game.race.circuit);
    ship_circuit_clear_marks(&game.race.circuit.circuit);
    ship_game_race_begin(&game);
    ship_game_race_scene(&game);
    ship_game_race_setup(&game);
    /* Race-lifetime output storage, outside both the course and malloc
     * arenas. No camera or visibility data survives a course unload. */
    ShipWatchCamera cameras[SCENE_RACE_PLAYERS];
    ShipWatchVisibility visibility;
    game_host.race_visual.watch = cameras;
    game_host.race_visual.watch_visibility = &visibility;
    psx_restart(game.frontend_result, ship_game_race_clock(&game));
#ifdef SHIP_PSX_FIXED
    /* Keep retail input recording. The host fixed_race flag additionally
     * records per-ship substep histories, which this 1x schedule never uses. */
    psx_tick_ms = ship_controller_clock(&game.poll, &game_host.frame);
    game_host.frame.recover = game_host.frame.paced = false;
#endif
#if defined(SHIP_PSX_UNLOCKED) || defined(SHIP_PSX_FIXED)
    /* The race owns this queue until ship_frame_reset restores PAL pacing.
     * Keep the real controller/VBlank clock as the measurement time base. */
#ifdef SHIP_PSX_DYNAMIC
    /* A PAL picture owns two fields. Flipping on the first ready field
     * would turn small changes in draw time into a 20/60 ms pair. */
    game_host.frame.period = race_split_screen || psx_fps == PSX_FPS_PAL ? 2 : psx_fps == PSX_FPS_50;
#else
    game_host.frame.period = 0;
#endif
#endif
#ifdef SHIP_PSX_FIXED
    if (psx_interpolate) psx_begin_samples();
#elif defined(SHIP_PSX_UNLOCKED)
    uint32_t start = ship_game_race_clock(&game);
    unsigned frames = 0;
#endif
    ShipRaceTick tick;
    for (;;) {
#ifdef SHIP_PSX_FIXED
        const bool behind = wait_tick();
#endif
        if (!ship_game_race_frame(&game, &tick)) break;
        const uint32_t view = psx_race_view;
        game.race_menu.director = (view & LINK_RACE_DIRECTOR) != 0;
        game.race_menu.hide_hud = (view & LINK_RACE_HIDE_HUD) != 0;
#ifdef SHIP_PSX_FIXED
        /* Catch up through the same view updates without recording a picture. */
        ShipRaceVisual *visual = game.race.visual;
        if (behind && !race_countdown_state.halt &&
            !ship_racers_disabled(race_racers, game.race.wrecks, race_racer_count)) {
            game.race.visual = NULL;
            if (psx_interpolate) psx_reset_samples();
        }
#endif
        const bool restart = ship_game_race_complete(&game, false, NULL, 0);
#ifdef SHIP_PSX_FIXED
        game.race.visual = visual;
        if (psx_interpolate && !restart) psx_present_sample();
        psx_tick_ms += 40;
        if (restart) {
            psx_tick_ms = ship_controller_clock(&game.poll, &game_host.frame);
            if (psx_interpolate) psx_reset_samples();
        }
#endif
        if (restart)
            psx_restart(game.race.playback_mode == 2 ? 2 : 0, ship_game_race_clock(&game));
#ifdef SHIP_PSX_UNLOCKED
        ++frames;
        const uint32_t now = ship_game_race_clock(&game);
        const uint32_t elapsed = now - start;
        if (elapsed >= 1000) {
            const unsigned tenths = (frames * 10000u + elapsed / 2) / elapsed;
            printf("[PSX] unlocked: %u.%u FPS (%u frames in %u ms)\n",
                   tenths / 10, tenths % 10, frames, (unsigned)elapsed);
            frames = 0;
            start = now;
        }
#endif
    }
    ship_game_race_unload(&game);
    game_host.race_visual.watch = NULL;
    game_host.race_visual.watch_visibility = NULL;
    psx_racing = false;
}

static __attribute__((noinline, section(".menu_entry"))) void frontend(void)
{
    ship_game_frontend_open(&game);
    ship_game_frontend_begin(&game);
    ship_game_frontend_assets(&game);
    ship_game_frontend_finish(&game);
    while (!game.session.quit) {
        ship_game_frontend_poll(&game);
        ship_game_frontend_draw(&game);
        ship_game_frontend_input(&game);
        ship_game_frontend_present(&game);
    }
    ship_game_frontend_end(&game);
}

/* Only this resident section can enter the overlay. Keep it separate even
 * when LTO inlines race setup into main. */
static __attribute__((noinline, section(".handoff"))) void run_frontend(void)
{
    /* Only the menu's free tail is available until its code returns. */
    heap_blk *arena = ship_temp_heap;
    load_overlay("\\MENU.BIN;1", __menu_end);
    ship_temp_heap = (heap_blk *)__menu_end;
    frontend();
    ship_temp_heap = arena;
}

static __attribute__((noinline, section(".boot_entry"))) void boot(void)
{
#if defined(SHIP_PSX_DYNAMIC) && !defined(SHIP_PSX_2MB)
    enum { ARENA_BYTES = SHIP_GAME_TEMP_BYTES + sizeof(PsxPacketPage) };
#else
    enum { ARENA_BYTES = SHIP_GAME_TEMP_BYTES };
#endif
    static _Alignas(16) uint8_t arena[ARENA_BYTES] __attribute__((section(".bss.psx_temp")));
    static ShipGameHeaps heaps = {arena, sizeof arena};
    game.heaps = &heaps;
    if (!ship_game_open(&game, &game_host, NULL)) abort();
    ship_game_boot(&game, 0);
    ship_game_startup(&game);
}

static __attribute__((noinline, section(".handoff"))) void run_boot(void)
{
    load_overlay("\\BOOT.BIN;1", __boot_end);
    boot();
}

int main(void)
{
    /* GetVideoMode reports the SDK's last request, not the console.
     * Prefer the ROM territory; a replacement BIOS can omit the string. */
    const uint8_t region = *(volatile const uint8_t *)0xbfc7ff52;
    psx_boot_ntsc = region == 'A' || region == 'J' || region == 'I' ||
        (region != 'E' && !(*(volatile const uint32_t *)0xbf801814 & (1u << 20)));
    ResetCallback();
    SetVideoMode(psx_boot_ntsc ? MODE_NTSC : MODE_PAL);
    if (!CdInit()) abort();
    run_boot();
    psx_cold_init();
    for (;;) {
        run_frontend();
        ship_game_race_session(&game);
        do race(); while (ship_game_race_next(&game));
        race_link_mode = 2;
        race_phase = 99;
    }
}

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

ShipGame game __attribute__((section(".bss.psx_low")));
bool psx_expanded_ram;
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

/* At 512 pixels PsyQ's X=0 starts at dot 635 PAL / 615 NTSC.
 * One pixel left (5 dots) aligns both with the nominal visible window.
 * Centre Y in scanlines 20..307 PAL / 16..255 NTSC. */
void psx_video_setup(ShipDisplay *display, bool ntsc, PsxPosition position)
{
    SetVideoMode(ntsc ? MODE_NTSC : MODE_PAL);
    if (ntsc != psx_ntsc) {
        inset_hud(ntsc ? 12 : -12);
        psx_ntsc = ntsc;
        psx_field_phase = 0;
    }
    for (unsigned i = 0; i < 2; ++i) {
        DISPENV *env = &display->display[i];
        /* NTSC has no spare scanlines. Pan the 240-line window inside
         * the 256-line page instead of letting PsyQ clip negative Y. */
        env->disp.y = i * 256 + (ntsc ? 8 - (position.y - 18) : 0);
        env->disp.h = ntsc ? 240 : 256;
        env->screen.x = position.x - 16 - 1;
        env->screen.y = ntsc ? 0 : position.y - 1;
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

PsxFps psx_fps = PSX_FPS_PAL;
PsxFps psx_menu_fps;

PsxPosition psx_ntsc_position = {16, 18}, psx_menu_position;

void psx_video_apply(PsxFps fps, bool ntsc, PsxPosition position)
{
    psx_fps = fps;
    ship_frame_enter(&game.host->frame);
    psx_video_setup(&game.host->display, ntsc, position);
    ship_frame_leave(&game.host->frame);
}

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
        /* Six pictures span five PAL updates. Allow the double picture
         * two fields of debt; never shift the input deadline. */
        if (late >= 0 && psx_fps == PSX_FPS_30 && !race_split_screen) return late > 40;
        if (late >= 0) return late >= 40;
        if (!pending) VSync(0);
    }
}

extern void psx_flush_cache(void);
extern void psx_startup_movies(void);
extern uint8_t __arena[SHIP_GAME_TEMP_BYTES], __boot_end[], __menu_end[], __loader_end[];
_Static_assert(sizeof(heap_blk) <= 32, "overlay header space");

/* Probe the unused course arena before any overlay is loaded. On 2 and
 * 4 MiB machines the upper word mirrors the lower one. Use uncached aliases
 * and require independent readback, not just a different power-on value. */
static bool expanded_ram(void)
{
    const uintptr_t address = (uintptr_t)__arena | 0x20000000u;
    volatile uint32_t *low = (volatile uint32_t *)address;
    volatile uint32_t *high = (volatile uint32_t *)(address + 0x400000u);
    const uint32_t saved_low = *low, saved_high = *high;
    *low = saved_high;
    *high = ~saved_high;
    const bool expanded = *low == saved_high && *high == ~saved_high;
    *high = saved_high;
    *low = saved_low;
    return expanded;
}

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
    ship_game_race_restart(&game, game.frontend_result, ship_game_race_clock(&game));
    /* Keep retail input recording. The host fixed_race flag additionally
     * records per-ship substep histories, which this 1x schedule never uses. */
    psx_tick_ms = ship_controller_clock(&game.poll, &game_host.frame);
    game_host.frame.recover = game_host.frame.paced = false;
    /* The race owns this queue until ship_frame_reset restores PAL pacing.
     * Keep the real controller/VBlank clock as the measurement time base. */
    /* A PAL picture owns two fields. Flipping on the first ready field
     * would turn small changes in draw time into a 20/60 ms pair. */
    game_host.frame.period = race_split_screen || psx_fps == PSX_FPS_PAL ? 2 : psx_fps == PSX_FPS_50;
    psx_begin_samples();
    ShipRaceTick tick;
    for (;;) {
        const bool behind = wait_tick();
        if (!ship_game_race_frame(&game, &tick)) break;
        const uint32_t view = psx_race_view;
        game.race_menu.director = (view & LINK_RACE_DIRECTOR) != 0;
        game.race_menu.hide_hud = (view & LINK_RACE_HIDE_HUD) != 0;
        /* Catch up through the same view updates without recording a picture. */
        ShipRaceVisual *visual = game.race.visual;
        if (behind && !race_countdown_state.halt &&
            !ship_racers_disabled(race_racers, game.race.wrecks, race_racer_count)) {
            game.race.visual = NULL;
            psx_reset_samples();
        }
        const bool restart = ship_game_race_complete(&game, false, NULL, 0);
        game.race.visual = visual;
        if (restart) {
            psx_tick_ms = ship_controller_clock(&game.poll, &game_host.frame);
            psx_reset_samples();
            ship_game_race_restart(&game, game.race.playback_mode == 2 ? 2 : 0, ship_game_race_clock(&game));
        } else {
            psx_present_sample();
            psx_tick_ms += 40;
        }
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
    static ShipGameHeaps heaps = {__arena, sizeof __arena};
    game.heaps = &heaps;
    if (!ship_game_open(&game, &game_host, NULL)) abort();
    ship_game_boot(&game, 0);
    psx_startup_movies();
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
    psx_expanded_ram = expanded_ram();
    ResetCallback();
    SetVideoMode(psx_boot_ntsc ? MODE_NTSC : MODE_PAL);
    if (!CdInit()) abort();
    run_boot();
    for (;;) {
        run_frontend();
        ship_game_race_session(&game);
        do race(); while (ship_game_race_next(&game));
        race_link_mode = 2;
        race_phase = 99;
    }
}

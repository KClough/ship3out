/* DS platform for the minimal driver: files from NitroFS, DS buttons as the
 * PS pad (B = Cross), DS hardware timers for timing, and the PS1 picture
 * scaled onto the top screen now and then. Logs go to the no$gba port. */
#include <nds.h>
#include <filesystem.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <malloc.h>
#include <unistd.h>
#include "drv.h"
#include "dashboard.h"

#ifdef SHIP_DS_MENU
void drv_load_menu(void *arena, size_t capacity)
{
    extern uint8_t __ds_menu_end[];
    const size_t bytes = (uintptr_t)__ds_menu_end - (uintptr_t)arena;
    FILE *file = fopen("nitro:/menu.bin", "rb");
    if (!file || bytes <= 32 || bytes >= capacity || fread(arena, 1, bytes, file) != bytes)
        abort();
    fclose(file);
    DC_FlushRange(arena, bytes);
    IC_InvalidateRange(arena, bytes);
}
#endif

#if !defined(SHIP_DS3D) && !defined(DS_SIM)
#define DS_BITMAP
#undef VRAM_H
#include "wipe/gpu.h"
#endif
#include "wipe/pad.h"

#if defined(DS_STATS) || defined(DS_BITMAP)
/* 64-bit time from the cascaded timers 0+1 at the 33.5 MHz bus clock. */
static uint64_t ticks_total;
static uint32_t ticks_last;
static uint64_t now(void)
{
    uint32_t t = cpuGetTiming();
    ticks_total += t - ticks_last;
    ticks_last = t;
    return ticks_total;
}
#ifdef DS_STATS
static double ms(uint64_t t) { return t * 1000.0 / BUS_CLOCK; }
#endif

static uint64_t excluded;        /* time spent on our own display copies */
#endif
#ifdef DS_STATS
/* What the game is doing, for the emulator's profiler: 1 logic, 2 scene
 * building, 3 submit, 4 frame end, 5 model jobs, 6 sound. */
volatile uint32_t ds_phase;
static uint64_t mark_at;
static uint64_t race_t0, race_logic, race_build, race_submit, race_wait;
#ifdef SHIP_DS3D
static uint64_t race_swap;
#endif
static uint32_t race_n;
static uint64_t menu_t0; static uint32_t menu_n;
#endif

#ifndef DS_SCRIPTED_INPUT
static uint16_t map_buttons(uint16_t k)
{
    uint16_t pad = 0;
    if (k & KEY_B) pad |= PAD_CROSS;      /* thrust, confirm */
    if (k & KEY_A) pad |= PAD_CIRCLE;     /* fire */
    if (k & KEY_Y) pad |= PAD_SQUARE;     /* drop weapon */
    if (k & KEY_X) pad |= PAD_TRIANGLE;   /* view, back */
    if (k & KEY_START) pad |= PAD_START;
    if (k & KEY_SELECT) pad |= PAD_R1;    /* the race's R1 action */
    if (k & KEY_UP) pad |= PAD_UP;
    if (k & KEY_DOWN) pad |= PAD_DOWN;
    if (k & KEY_LEFT) pad |= PAD_LEFT;
    if (k & KEY_RIGHT) pad |= PAD_RIGHT;
    if (k & KEY_L) pad |= PAD_L2;         /* left airbrake */
    if (k & KEY_R) pad |= PAD_R2;         /* right airbrake */
    return pad;
}
#endif
#ifdef DRV_LIVE_INPUT
/* A front-end update may span several hardware refreshes. Keep changes,
 * including releases between two taps of the same button, not repeats. */
enum { INPUT_SLOTS = 8 };
static volatile uint16_t changes[INPUT_SLOTS], held, pressed;
static volatile unsigned read_at, write_at;

static void sample_keys(void)
{
    /* X and Y come from the ARM7, not REG_KEYINPUT. */
    scanKeys();
    const uint16_t keys = keysHeld() & 0xfff;
    if (keys == held) return;
    pressed |= keys & ~held;
    held = keys;
    if (write_at - read_at == INPUT_SLOTS) ++read_at;
    changes[write_at++ % INPUT_SLOTS] = keys;
}

uint16_t drv_live_buttons(bool menu, bool reset)
{
    int ime = enterCriticalSection();
    if (reset) {
        /* Ignore taps during loading, but keep a button still held. */
        read_at = write_at;
        pressed = 0;
    }
    uint16_t k = held;
    if (menu) {
        if (read_at != write_at) k = changes[read_at++ % INPUT_SLOTS];
    } else {
        /* Never queue steering behind older samples while racing. */
        k |= pressed;
        read_at = write_at;
    }
    pressed = 0;
    leaveCriticalSection(ime);
    return map_buttons(k);
}
#elif defined(DS_SCRIPTED_INPUT)
uint16_t drv_buttons(uint32_t field)
{
    /* Test runs: the same presses at the same game fields whatever the speed,
     * so different builds reach the same game state. */
#ifdef DS_SCRIPT_RIGHT
    /* Another track for test runs: also press Right between the Crosses
     * before the race (the presses go to whatever menu is open). */
    if (field > 30 && field < DS_SCRIPT_RIGHT && field % 20 >= 10 && field % 20 < 12) return PAD_RIGHT;
#endif
    return field > 30 && field % 20 < 2 ? PAD_CROSS : 0;
}
#else
uint16_t drv_buttons(uint32_t field)
{
    (void)field;
    scanKeys();
    return map_buttons(keysHeld());
}
#endif

#ifdef DS_BITMAP
/* Scale the PS1 display (RGB24) to the 256x192 top-screen bitmap. */
static void show(void)
{
    extern const uint16_t *gpu_vram_ds(void);
    const uint64_t t = now();
    const uint16_t *vram = gpu_vram_ds();
    int x, y, w, h;
    gpu_display_rect(&x, &y, &w, &h);
    if (w > 0 && h > 0) {
        u16 *fb = bgGetGfxPtr(3);
        for (int dy = 0; dy < 192; dy++) {
            const uint16_t *row = vram + (size_t)((y + dy * h / 192) & 511) * 1024;
            for (int dx = 0; dx < 256; dx++) fb[dy * 256 + dx] = row[(x + dx * w / 256) & 1023] | 0x8000;
        }
    }
    excluded += now() - t;
}
#endif

/* Real-time pacing: in the menus and the race, a PAL field (20 ms) of game
 * time takes at least 20 ms, as on the PS1. Time saved by a quick field is
 * spent waiting; time lost by a slow one is made up later, up to two fields. */
enum { FIELD_TICKS = 670280 }; /* BUS_CLOCK / 50 */
static uint32_t pace_last;
static int32_t pace_credit;
static uint64_t ds_pace_waited;
#ifdef DS_STATS
static uint32_t ds_pace_busy, ds_pace_fields;
#endif
static void pace(bool on)
{
    uint32_t now = cpuGetTiming();
#ifdef DS_STATS
    ds_pace_busy += now - pace_last; ++ds_pace_fields;
#endif
#ifdef DS_NO_PACING
    on = false;
#endif
    if (on) {
        pace_credit += FIELD_TICKS - (int32_t)(now - pace_last);
        if (pace_credit > 0) {
            const uint32_t until = now + (uint32_t)pace_credit;
            while ((int32_t)(cpuGetTiming() - until) < 0) {}
            ds_pace_waited += (uint32_t)pace_credit;
            now = until;
            pace_credit = 0;
        } else if (pace_credit < -2 * FIELD_TICKS) pace_credit = -2 * FIELD_TICKS;
    } else pace_credit = 0;
    pace_last = now;
}

#if defined(DS_MEMORY_STATS) && defined(SHIP_DS3D)
/* Loading can allocate and release entire buffers without yielding a field. */
static unsigned peak_live, peak_break;
static bool reporting;
extern void *fake_heap_start;
extern void ds3d_memory_report(void);

static void sample_memory(void)
{
    if (reporting || !fake_heap_start) return;
    const unsigned live = mallinfo().uordblks;
    const unsigned taken = (char *)sbrk(0) - (char *)fake_heap_start;
    if (live > peak_live) peak_live = live;
    if (taken > peak_break) peak_break = taken;
}

void ds_memory_report(void)
{
    sample_memory();
    reporting = true;
    extern void drv_heap_report(void);
    drv_heap_report();
    fprintf(stderr, "RAM %s: live=%u peak=%u arena_peak=%u bytes\n",
            drv_stage, (unsigned)mallinfo().uordblks, peak_live, peak_break);
    ds3d_memory_report();
    reporting = false;
    peak_live = peak_break = 0;
    sample_memory();
}

void *__real_malloc(size_t);
void *__real_calloc(size_t, size_t);
void *__real_realloc(void *, size_t);
void *__real_memalign(size_t, size_t);
void *__wrap_malloc(size_t n)
{
    void *p = __real_malloc(n);
    sample_memory();
    return p;
}
void *__wrap_calloc(size_t n, size_t size)
{
    void *p = __real_calloc(n, size);
    sample_memory();
    return p;
}
void *__wrap_realloc(void *old, size_t n)
{
    void *p = __real_realloc(old, n);
    sample_memory();
    return p;
}
void *__wrap_memalign(size_t alignment, size_t n)
{
    void *p = __real_memalign(alignment, n);
    sample_memory();
    return p;
}
#endif

static uint32_t fields;
void drv_field(uint32_t field)
{
    fields = field;
#if defined(DS_MEMORY_STATS) && defined(SHIP_DS3D)
    sample_memory();
    if (field % 250 == 0 && !strcmp(drv_stage, "race")) ds_memory_report();
#endif
    {
        const char *s = drv_stage;
        pace((s[0] == 'r' && s[1] == 'a' && s[4] == 0) || (s[0] == 'm' && s[1] == 'e'));
    }
#ifdef DS_STOP_FIELD
    /* Test runs: hold the picture of this field. */
    if (field >= DS_STOP_FIELD) {
        fprintf(stderr, "stopped at field %lu\n", (unsigned long)field);
        for (;;) swiWaitForVBlank();
    }
#endif
#ifdef DS_BITMAP
    if (field % 25 == 0) show();
#endif
#ifdef DS_STATS
    if (field % 100 == 0) {
        fprintf(stderr, "field %lu stage %s menu %lu race %lu real %.0f ms\n", (unsigned long)field, drv_stage,
                (unsigned long)drv_menu_frames, (unsigned long)drv_race_updates, ms(now() - excluded));
    }
#endif
}

void drv_opened(uint8_t *exe, uint32_t base, uint32_t size)
{
    (void)exe;
    fprintf(stderr, "game opened: executable %08lx + %lu bytes\n", (unsigned long)base, (unsigned long)size);
}

/* The timing report (DS_STATS): fps and where the time goes, every 25 race
 * updates and 50 menu frames, on the no$gba debug port. */
void drv_mark(int mark)
{
#ifndef DS_STATS
    (void)mark;
#else
    ds_phase = mark + 2;
    uint64_t t = now();
    uint64_t d = t - mark_at;
    mark_at = t;
    if (race_t0) {
        if (mark == DRV_MARK_LOGIC) race_logic += d;
        else if (mark == DRV_MARK_BUILD) race_build += d;
        else race_submit += d;
    }
#endif
}

void drv_menu_frame(void)
{
#ifdef DS_STATS
    race_t0 = 0;
    uint64_t t = now() - excluded;
    if (!menu_t0) { menu_t0 = t; menu_n = 0; }
    if (++menu_n % 50 == 0) {
        fprintf(stderr, "MENU %lu frames: %.1f ms/frame = %.2f fps\n", (unsigned long)menu_n,
                ms(t - menu_t0) / menu_n, menu_n * 1000.0 / ms(t - menu_t0));
    }
#endif
}

#if defined(DS_STATS) && defined(SHIP_DS3D)
extern uint32_t ds3d_t_jobs, ds3d_t_2d, ds3d_t_swap, ds3d_t_fifo;
extern unsigned ds3d_uploads, ds3d_list_hits, ds3d_list_builds, ds3d_list_stale, ds3d_list_words;
extern unsigned ds3d_list_stale0, ds3d_list_patched, ds3d_list_gen, ds3d_list_collide, ds3d_list_bad, ds3d_list_resets;
extern uint32_t spu_ds_keyons, spu_ds_misses, spu_ds_steals, spu_ds_msgs, spu_ds_noise, spu_ds_pmon,
    spu_ds_capped, spu_ds_env_steps, spu_ds_short;
extern uint32_t ds_snd_t_run, ds_snd_t_fifo, ds_snd_n_run, ds_snd_t_game, ds_snd_n_game;
#ifdef DS3D_TIMING
extern uint32_t ds3d_t_enqueue, ds3d_t_dispatch, ds3d_t_dispatch_words, ds3d_t_dma, ds3d_t_packets, ds3d_n_packets;
extern void *ds3d_job_fn[8];
extern uint32_t ds3d_job_t[8], ds3d_job_n[8], ds3d_t_class[4], ds3d_n_class[4];
extern uint32_t ship_t_mbegin, ship_t_mcall, psyz_t_advance, psyz_n_advance;
extern unsigned ship_box_hits, ship_box_misses, ship_box_wrong, ship_tbox_hits, ship_tbox_misses, ship_tbox_wrong;
#endif
#ifdef GP0_HIST
extern unsigned gp0_hist[256];
#endif
#ifdef GTE_HIST
extern unsigned gte_hist[64], gte_mvmva_hist[256], gte_hist_t[64], gte_n_read, gte_n_write;
#endif

/* Start a clean 25-update window, including the first one after loading.
 * Resident sound memory and last-frame gauges are not interval counters. */
static void reset_window(void)
{
    ds3d_t_jobs = ds3d_t_2d = ds3d_t_swap = ds3d_t_fifo = ds3d_uploads = 0;
    ds3d_list_hits = ds3d_list_builds = ds3d_list_stale = ds3d_list_words = 0;
    ds3d_list_stale0 = ds3d_list_patched = 0;
    ds3d_list_gen = ds3d_list_collide = ds3d_list_bad = ds3d_list_resets = 0;
    ds_snd_t_run = ds_snd_t_fifo = ds_snd_n_run = ds_snd_t_game = ds_snd_n_game = 0;
    spu_ds_keyons = spu_ds_short = spu_ds_misses = spu_ds_noise = spu_ds_pmon = 0;
    spu_ds_steals = spu_ds_capped = spu_ds_msgs = spu_ds_env_steps = 0;
#ifdef DS3D_TIMING
    ds3d_t_enqueue = ds3d_t_dispatch = ds3d_t_dispatch_words = ds3d_t_dma = 0;
    ds3d_t_packets = ds3d_n_packets = 0;
    memset(ds3d_job_fn, 0, sizeof ds3d_job_fn);
    memset(ds3d_job_t, 0, sizeof ds3d_job_t);
    memset(ds3d_job_n, 0, sizeof ds3d_job_n);
    memset(ds3d_t_class, 0, sizeof ds3d_t_class);
    memset(ds3d_n_class, 0, sizeof ds3d_n_class);
    ship_t_mbegin = ship_t_mcall = psyz_t_advance = psyz_n_advance = 0;
    ship_box_hits = ship_box_misses = ship_box_wrong = ship_tbox_hits = ship_tbox_misses = ship_tbox_wrong = 0;
#endif
#ifdef GP0_HIST
    memset(gp0_hist, 0, sizeof gp0_hist);
#endif
#ifdef GTE_HIST
    gte_n_read = gte_n_write = 0;
    memset(gte_hist_t, 0, sizeof gte_hist_t);
    memset(gte_hist, 0, sizeof gte_hist);
    memset(gte_mvmva_hist, 0, sizeof gte_mvmva_hist);
#endif
}
#endif

#ifdef DS_TIMING_READOUT
static struct {
    uint32_t last, worst, n;
    uint64_t waited_last, sum;
} readout;
#endif

void drv_race_start(void)
{
    ds_pace_waited = 0;
#ifdef DS_STATS
    fprintf(stderr, "RACE START at field %lu, %.0f ms after boot (stage changes: %s)\n", (unsigned long)fields,
            ms(now() - excluded), drv_stage);
    menu_t0 = 0;
    ds_pace_busy = ds_pace_fields = 0;
    race_n = 0;
    race_logic = race_build = race_submit = race_wait = 0;
#ifdef SHIP_DS3D
    reset_window();
    race_swap = 0;
#endif
    ds_phase = 1;
    mark_at = now();
    race_t0 = mark_at - excluded;
#endif
#if defined(DS_STATS) || defined(DS_TIMING_READOUT)
    pace_last = cpuGetTiming();
    pace_credit = 0;
#endif
#ifdef DS_TIMING_READOUT
    memset(&readout, 0, sizeof readout);
    readout.last = pace_last;
#endif
}

#ifdef DS_TIMING_READOUT
/* On-screen timing for hardware tests: every 25 race updates, the bottom
 * screen shows the machine mode and the time an update took, less the
 * real-time pacing wait, against the 40 ms a PAL update allows. */
static void timing_readout(void)
{
    /* The first sample starts at drv_race_start, never at the last race. */
    const uint32_t now_t = cpuGetTiming();
    const uint32_t waited = (uint32_t)(ds_pace_waited - readout.waited_last);
    readout.waited_last = ds_pace_waited;
    const uint32_t busy = now_t - readout.last - waited;
    readout.last = now_t;
    readout.sum += busy;
    if (busy > readout.worst) readout.worst = busy;
    if (++readout.n < 25) return;
    const bool dsi = isDSiMode();
    const bool fast = dsi && (REG_SCFG_CLK & 1);
    const unsigned avg10 = (unsigned)(readout.sum * 10 / readout.n / 33514);
    const unsigned worst10 = (unsigned)((uint64_t)readout.worst * 10 / 33514);
    printf("\x1b[18;0H%s %s MHz          \n", dsi ? "DSi mode" : "DS mode", fast ? "134" : "67");
    printf("update %u.%u ms, worst %u.%u ms   \n", avg10 / 10, avg10 % 10, worst10 / 10, worst10 % 10);
    printf("budget 40.0 ms (25 per second)  \n");
    readout.sum = readout.n = readout.worst = 0;
}
#endif

void drv_race_update(uint32_t update, int started)
{
    (void)started;
#ifdef DS_TIMING_READOUT
    timing_readout();
#endif
#ifdef DS_TEST_DELAY
    { const uint32_t until = cpuGetTiming() + DS_TEST_DELAY * 33514u; while ((int32_t)(cpuGetTiming() - until) < 0) {} }
#endif
#ifdef DS_STATS
    ds_phase = 1;
    uint64_t t = now();
    race_wait += t - mark_at; /* frame end + field waits after the submit */
    mark_at = t;
    ++race_n;
    if (race_n % 25 == 0) {
        ds_phase = 7; /* the report itself */
        double total = ms(now() - excluded - race_t0);
        const double spare = ms(ds_pace_waited) / race_n;
#ifdef SHIP_DS3D
        race_swap += ds3d_t_swap;
        fprintf(stderr, "WORK %lu updates: %.1f ms total less %.1f ms swap wait\n", (unsigned long)race_n,
                total - spare * race_n - ms(race_swap), ms(race_swap));
#endif
        fprintf(stderr, "RACE %lu updates (started=%d): %.1f ms/update = %.2f fps | logic %.1f build %.1f raster+submit %.1f rest %.1f ms | busy %.1f ms, real-time wait %.1f ms\n",
                (unsigned long)race_n, started, total / race_n, race_n * 1000.0 / total,
                ms(race_logic) / race_n, ms(race_build) / race_n, ms(race_submit) / race_n, ms(race_wait) / race_n,
                total / race_n - spare, spare);
        fprintf(stderr, "fields: %u, busy %.1f ms per field (last 25 updates)\n", (unsigned)ds_pace_fields,
                ms(ds_pace_busy) / (ds_pace_fields ? ds_pace_fields : 1));
        ds_pace_busy = ds_pace_fields = 0;
#ifdef SHIP_DS3D
        extern unsigned ds3d_polys_last, ds3d_dropped_last, ds3d_hw_faces_last, ds3d_ram_polys_last;
        fprintf(stderr, "2D polys %u (dropped %u), model faces sent %u, polygons drawn %u, texture uploads %u\n",
                ds3d_polys_last, ds3d_dropped_last, ds3d_hw_faces_last, ds3d_ram_polys_last, ds3d_uploads);
        fprintf(stderr, "per update: model jobs %.1f ms (of it waiting on the geometry engine %.1f), 2D primitives %.1f ms, swap wait %.1f ms\n",
                ms(ds3d_t_jobs) / 25, ms(ds3d_t_fifo) / 25, ms(ds3d_t_2d) / 25, ms(ds3d_t_swap) / 25);
#ifdef DS3D_TIMING
        fprintf(stderr, "ordering tables: %.1f ms per update, of it parsing and drawing %.1f ms (%u words)\n",
                ms(ds3d_t_enqueue) / 25, ms(ds3d_t_dispatch) / 25, (unsigned)(ds3d_t_dispatch_words / 25));
        for (int k = 0; k < 8 && ds3d_job_fn[k]; ++k) {
            fprintf(stderr, "job %p: %u per update, %.2f ms\n", ds3d_job_fn[k], (unsigned)(ds3d_job_n[k] / 25), ms(ds3d_job_t[k]) / 25);
        }
        fprintf(stderr, "model jobs: matrix %.2f ms, list lookup and send %.2f ms\n", ms(ship_t_mbegin) / 25, ms(ship_t_mcall) / 25);
        fprintf(stderr, "virtual PS1 clock: %u advances, %.1f ms per update (includes callbacks)\n",
                (unsigned)(psyz_n_advance / 25), ms(psyz_t_advance) / 25);
        fprintf(stderr, "waiting for display lists to reach the geometry engine: %.1f ms per update\n", ms(ds3d_t_dma) / 25);
        fprintf(stderr, "packets: %u per update, %.1f ms\n", (unsigned)(ds3d_n_packets / 25), ms(ds3d_t_packets) / 25);
        fprintf(stderr, "  jobs %u %.1f ms, polygons %u %.1f ms, rectangles %u %.1f ms, other %u %.1f ms\n",
                (unsigned)(ds3d_n_class[0] / 25), ms(ds3d_t_class[0]) / 25, (unsigned)(ds3d_n_class[1] / 25), ms(ds3d_t_class[1]) / 25,
                (unsigned)(ds3d_n_class[2] / 25), ms(ds3d_t_class[2]) / 25, (unsigned)(ds3d_n_class[3] / 25), ms(ds3d_t_class[3]) / 25);
        fprintf(stderr, "bounds: models %u kept %u new %u wrong, track %u kept %u new %u wrong\n",
                ship_box_hits / 25, ship_box_misses / 25, ship_box_wrong, ship_tbox_hits / 25, ship_tbox_misses / 25, ship_tbox_wrong);
#endif
        fprintf(stderr, "display lists: %u sent, %u built (%u KiB), %u changed (%u track), %u colours patched\n",
                ds3d_list_hits, ds3d_list_builds, ds3d_list_words / 256, ds3d_list_stale, ds3d_list_stale0, ds3d_list_patched);
        fprintf(stderr, "  rebuilt for: texture moved %u, hash collision %u, not kept %u; pool restarts %u\n",
                ds3d_list_gen, ds3d_list_collide, ds3d_list_bad, ds3d_list_resets);
        {
            extern uint32_t spu_ds_upload_end, spu_ds_upload_bytes;
            struct mallinfo mi = mallinfo();
            extern void *fake_heap_end;
            fprintf(stderr, "sound RAM used up to %u KiB (%u KiB uploaded); heap free %d KiB + %d KiB never taken\n",
                    (unsigned)(spu_ds_upload_end / 1024), (unsigned)(spu_ds_upload_bytes / 1024), (int)mi.fordblks / 1024,
                    (int)((char *)fake_heap_end - (char *)sbrk(0)) / 1024);
            extern uint32_t spu_ds_ima_bytes;
            fprintf(stderr, "sound: %u KiB of DS samples; %u key-ons (%u over within the field), %u missed, %u noise, %u pitch-mod, %u stolen, %u capped; %u channel messages, %u envelope steps\n",
                    (unsigned)(spu_ds_ima_bytes / 1024), (unsigned)spu_ds_keyons, (unsigned)spu_ds_short,
                    (unsigned)spu_ds_misses, (unsigned)spu_ds_noise, (unsigned)spu_ds_pmon, (unsigned)spu_ds_steals,
                    (unsigned)spu_ds_capped, (unsigned)spu_ds_msgs, (unsigned)spu_ds_env_steps);
            fprintf(stderr, "sound time: %u us per update in %u runs, of it starting channels %u us\n",
                    (unsigned)(ds_snd_t_run / 33.513982 / 25), (unsigned)ds_snd_n_run,
                    (unsigned)(ds_snd_t_fifo / 33.513982 / 25));
            fprintf(stderr, "game's sound driver: %u us per update in %u calls\n",
                    (unsigned)(ds_snd_t_game / 33.513982 / 25), (unsigned)ds_snd_n_game);
            unsigned ta, tb; drv_heap_usage(&ta, &tb);
            fprintf(stderr, "heap touched temp %u KiB main %u KiB\n", ta, tb);
        }
#ifdef GP0_HIST
        fprintf(stderr, "GP0 per update:");
        for (int k = 0; k < 256; ++k) if (gp0_hist[k]) fprintf(stderr, " %02X:%u", k, gp0_hist[k] / 25);
        fprintf(stderr, "\n");
#endif
#ifdef GP0_SRC
        { extern void gp0_src_dump(void); gp0_src_dump(); }
#endif
#ifdef GTE_HIST
        {
            fprintf(stderr, "GTE per update: reads %u writes %u, ops (count us):", gte_n_read / 25, gte_n_write / 25);
            for (int k = 0; k < 64; ++k) if (gte_hist[k]) fprintf(stderr, " %02X:%u %u", k, gte_hist[k] / 25, (unsigned)(gte_hist_t[k] / 33.513982 / 25));
            fprintf(stderr, " | MVMVA cv sv mx sf lm:");
            for (int k = 0; k < 256; ++k) if (gte_mvmva_hist[k] >= 25)
                fprintf(stderr, " %u%u%u%c%c:%u", k & 3, (k >> 2) & 3, (k >> 4) & 3, k & 64 ? 'S' : '-', k & 128 ? 'L' : '-', gte_mvmva_hist[k] / 25);
            fprintf(stderr, "\n");
        }
#endif
        reset_window();
#endif
        const uint64_t t2 = now(); /* keep the report itself out of the figures */
        excluded += t2 - t; mark_at = t2;
        pace_last += t2 - t; /* the report is not the game's time */
        ds_phase = 1;
    }
#endif
    (void)update;
}

static int game_thread(void *arg)
{
    (void)arg;
    int rc = drv_run("nitro:", false);
    fprintf(stderr, "drv_run returned %d at stage %s\n", rc, drv_stage);
    return rc;
}

#ifdef ALIGN_CHECK
__attribute__((target("arm"), noinline)) static void align_check_on(void)
{
    unsigned r;
    __asm__ volatile("mrc p15, 0, %0, c1, c0, 0\n orr %0, %0, #2\n mcr p15, 0, %0, c1, c0, 0" : "=r"(r));
}
#endif

int main(void)
{
#ifdef SHIP_DS3D
    extern void ds3d_init(void);
    ds3d_init();
    /* Bank H serves the sub display; leave A-D to the texture cache. */
    videoSetModeSub(MODE_0_2D);
    vramSetBankH(VRAM_H_SUB_BG);
#ifdef DS_DASHBOARD
    bgInitSub(0, BgType_Text4bpp, BgSize_T_256x256, 15, 0);
    dashboard_init(BG_TILE_RAM_SUB(0), BG_MAP_RAM_SUB(15), BG_PALETTE_SUB);
#else
    consoleInit(NULL, 0, BgType_Text4bpp, BgSize_T_256x256, 0, 1, false, true);
#endif
#elif defined(DS_SIM)
    consoleDemoInit();
#else
    videoSetMode(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    bgInit(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
    consoleDemoInit();
#endif
    consoleDebugInit(DebugDevice_NOCASH);
    defaultExceptionHandler();
#ifdef ALIGN_CHECK
    align_check_on();
#endif
#ifdef DRV_LIVE_INPUT
    irqSet(IRQ_VBLANK, sample_keys);
    irqEnable(IRQ_VBLANK);
#endif
    cpuStartTiming(0);
#if defined(DS_STATS) || defined(DS_BITMAP)
    ticks_last = cpuGetTiming();
#endif
    extern void *fake_heap_end, *fake_heap_start;
    fprintf(stderr, "dsport: heap %p..%p\n", fake_heap_start, fake_heap_end);
    if (!nitroFSInit(NULL)) {
        fprintf(stderr, "nitroFS failed\n");
#ifdef DS_DASHBOARD
        dashboard_loading("NITROFS ERROR", 0);
#endif
        for (;;) swiWaitForVBlank();
    }
#ifdef DS_STATS
    {
        struct stat st; int r = stat("nitro:/files/SCES_028.45", &st);
        FILE *f = fopen("nitro:/files/SCES_028.45", "rb");
        fprintf(stderr, "stat %d mode %o size %ld fopen %p\n", r, (unsigned)st.st_mode, (long)st.st_size, (void *)f);
        if (f) fclose(f);
    }
#endif
    /* The game's frames outgrow the 16 KiB DTCM stack: give it a big one. */
    cothread_t t = cothread_create(game_thread, NULL, 256 * 1024, 0);
    if (t < 0) fprintf(stderr, "cannot start the game thread\n");
    /* Only yield: waiting for VBlank here would idle the CPU whenever the game yields. */
    for (;;) cothread_yield();
}

/* Free-memory report for allocation failures in the game. */
#include <malloc.h>
void ds_heap_report(const char *where)
{
    struct mallinfo m = mallinfo();
    extern void *fake_heap_end, *fake_heap_start;
    fprintf(stderr, "heap at %s: arena %d used %d free %d (heap %p..%p)\n", where, (int)m.arena, (int)m.uordblks,
            (int)m.fordblks, fake_heap_start, fake_heap_end);
}

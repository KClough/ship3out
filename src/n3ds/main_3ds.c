/* The 3DS window: G as a thread, asked one PAL field at a time over an
 * in-memory link. The picture goes to the top screen (n3ds_video.c),
 * the sound to NDSP (n3ds_audio.c). */
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "wipe/card_image.h"
#include "wipe/config.h"
#include "wipe/link.h"
#include "wipe/machine_g.h"
#include "wipe/pad.h"
#include "wipe/pal.h"
#include "game/mdec.h"
#include "wipe/scene.h"
#include "n3ds.h"

extern bool (*ship_replay_room)(size_t bytes); /* (game_race.h) */

#define ROOT "sdmc:/3ds/ship3out"

/* The main thread's stack (libctru's default is 32 KB): ship3out's scene decoder (scene_read, scene_probe)
 * overflowed it on the console and crashed on entry. */
u32 __stacksize__ = 1 << 20;

/* The link: two byte rings, one lock. Every condition here has ONE thread that waits on it: libctru's CondVar_Wait
 * counts itself in, unlocks, then sleeps if the count shows a waiter. When another thread starts waiting on the
 * same condition in between, a wake-up already sent is lost and both sleep for good (it hung races). */
typedef struct {
    uint8_t *data;
    size_t size, head, used;
} Ring;

static struct {
    LightLock lock;
    CondVar readable[2], writable[2]; /* by ring */
    Ring ring[2]; /* to G, to the window */
    bool closed;
} pipe_;

static bool link_transfer(int ring, void *data, size_t bytes, bool writing)
{
    Ring *r = &pipe_.ring[ring];
    uint8_t *p = data;
    LightLock_Lock(&pipe_.lock);
    while (bytes) {
        if (pipe_.closed) break;
        size_t n;
        if (writing) {
            n = r->size - r->used;
            if (!n) { CondVar_Wait(&pipe_.writable[ring], &pipe_.lock); continue; }
            if (n > bytes) n = bytes;
            const size_t tail = (r->head + r->used) % r->size;
            const size_t first = n < r->size - tail ? n : r->size - tail;
            memcpy(r->data + tail, p, first);
            memcpy(r->data, p + first, n - first);
            r->used += n;
        } else {
            n = r->used;
            if (!n) { CondVar_Wait(&pipe_.readable[ring], &pipe_.lock); continue; }
            if (n > bytes) n = bytes;
            const size_t first = n < r->size - r->head ? n : r->size - r->head;
            if (p) {
                memcpy(p, r->data + r->head, first);
                memcpy(p + first, r->data, n - first);
            }
            r->head = (r->head + n) % r->size;
            r->used -= n;
        }
        if (p) p += n;
        bytes -= n;
        CondVar_Broadcast(writing ? &pipe_.readable[ring] : &pipe_.writable[ring]);
    }
    const bool ok = !bytes;
    LightLock_Unlock(&pipe_.lock);
    return ok;
}

static void link_close(void)
{
    LightLock_Lock(&pipe_.lock);
    pipe_.closed = true;
    for (int i = 0; i < 2; ++i) CondVar_Broadcast(&pipe_.readable[i]), CondVar_Broadcast(&pipe_.writable[i]);
    LightLock_Unlock(&pipe_.lock);
}

/* G's side: it writes to the window's ring and reads from its own. */
static bool g_transfer(void *context, void *data, size_t bytes, bool writing)
{
    (void)context;
    n3ds_at[2] = writing ? 1 : 2; /* 1 answering, 2 waiting for a turn, 0 running the game */
    const bool ok = link_transfer(writing ? 1 : 0, data, bytes, writing);
    n3ds_at[2] = 0;
    return ok;
}

static bool w_write(const void *data, size_t bytes) { return link_transfer(0, (void *)data, bytes, true); }
static bool w_read(void *data, size_t bytes) { return link_transfer(1, data, bytes, false); }

volatile int n3ds_at[3];
static int g_status = -1;
static void g_thread(void *arg)
{
    (void)arg;
    static char *argv[] = {"ship3out-machine-g", ROOT, "1", "g", "none", "on", NULL};
    static const MachineLink link = {NULL, g_transfer};
    g_status = machine_g_main(6, argv, &link);
    fprintf(stderr, "[G] stopped: %d\n", g_status);
    link_close();
}

/* What the desktop window's game_settings() sends for a live solo session. */
static LinkSettings live_settings(const Config *cfg)
{
    uint32_t inputs = LINK_INPUT_ACTION_MENU | LINK_INPUT_CONTROL_SETUP | LINK_INPUT_PLAYER_BRAKES |
        LINK_INPUT_DEVICE_LABELS | LINK_INPUT_ADAPTIVE_PORTS | LINK_INPUT_SPLIT_BINDINGS | LINK_INPUT_UNIFIED_BINDINGS |
        LINK_INPUT_PAIRED_AXES | LINK_INPUT_MAPPINGS | LINK_INPUT_COMPACT_MENU | LINK_INPUT_VIDEO_V3 |
        LINK_INPUT_RETAIL_TRIAL | LINK_INPUT_FIXED_DISPLAY;
    for (unsigned p = 0; p < 2; p++) {
        const unsigned brakes = (cfg->analog_airbrakes[p] ? LINK_BRAKE_ANALOG : 0) |
            (cfg->trigger_feedback[p] << LINK_BRAKE_FEEDBACK_SHIFT);
        inputs |= brakes << link_brake_shift(p);
    }
    const unsigned renderer = timing_profile(&cfg->view);
    const VideoProfile *profile = &cfg->video[renderer];
    LinkSettings settings = {
        .flags = LINK_SETTINGS_ENABLED | LINK_SETTINGS_CATEGORIES | LINK_SETTINGS_VIDEO_V2 | LINK_SETTINGS_MOVIE_OPTION |
                 LINK_SETTINGS_NAME_EDITOR | LINK_SETTINGS_GAME_MENU | LINK_SETTINGS_MENU_BACK |
                 (cfg->language << LINK_SETTINGS_LANGUAGE_SHIFT) |
                 LINK_SETTINGS_FULLSCREEN |
                 (cfg->music ? LINK_SETTINGS_MUSIC : 0) |
                 (cfg->skip_movies ? LINK_SETTINGS_SKIP_MOVIES : 0) |
                 LINK_SETTINGS_INPUT_LAG | LINK_SETTINGS_INPUT_LAG_ORIGINAL,
        .scale = (uint32_t)cfg->scale, .aspect = profile->aspect, .dither = profile->color,
        .draw_distance = profile->draw_distance,
        .r_resolution = profile->resolution, .r_box = profile->box,
        .r_fps = profile->fps,
        .video_preset = video_match(profile, renderer) | (cfg->has_custom[renderer] ? VIDEO_HAS_CUSTOM : 0),
        .input_devices = inputs | LINK_INPUT_RECORDING_MODES | LINK_INPUT_RECORDING_OFF,
    };
    link_set_osd_mode(&settings, OSD_OFF);
    return settings;
}

/* Positional buttons, as on a PlayStation pad: B cross, A circle, Y square,
 * X triangle; L/R shoulders L1/R1, ZL/ZR L2/R2 (airbrakes). */
static uint16_t read_pad(uint32_t held, uint32_t *axes)
{
    uint16_t pad = 0;
    if (held & KEY_B) pad |= PAD_CROSS;
    if (held & KEY_A) pad |= PAD_CIRCLE;
    if (held & KEY_Y) pad |= PAD_SQUARE;
    if (held & KEY_X) pad |= PAD_TRIANGLE;
    if (held & KEY_L) pad |= PAD_L1;
    if (held & KEY_R) pad |= PAD_R1;
    if (held & KEY_ZL) pad |= PAD_L2;
    if (held & KEY_ZR) pad |= PAD_R2;
    if (held & KEY_START) pad |= PAD_START;
    if (held & KEY_SELECT) pad |= PAD_SELECT;
    if (held & KEY_DUP) pad |= PAD_UP;
    if (held & KEY_DDOWN) pad |= PAD_DOWN;
    if (held & KEY_DLEFT) pad |= PAD_LEFT;
    if (held & KEY_DRIGHT) pad |= PAD_RIGHT;
    circlePosition c;
    hidCircleRead(&c);
    const int dead = n3ds_tune.stick_dead;
    if (abs(c.dx) > dead || abs(c.dy) > dead) {
        int x = 128 + c.dx * 128 / n3ds_tune.stick_range, y = 128 - c.dy * 128 / n3ds_tune.stick_range;
        x = x < 0 ? 0 : x > 255 ? 255 : x;
        y = y < 0 ? 0 : y > 255 ? 255 : y;
        *axes = 0x8080u | (uint32_t)x << 16 | (uint32_t)y << 24;
    } else {
        *axes = 0x80808080u;
    }
    return pad;
}

/* Pictures are drawn on a thread of their own (core 0, below this one), so G's turns are answered while a
 * picture is built. While it draws, the turns' scene sections wait in order, G's GPU recording runs on into the
 * same set, and a picture due meanwhile is drawn as soon as the thread is free. */
static LightLock render_lock;
static CondVar render_wake, render_done; /* waited on by the drawing thread; by the main one */
static bool render_busy, render_quit; /* (under render_lock) */
static void *render_job;
static float render_slider;

static void render_thread(void *arg)
{
    (void)arg;
    LightLock_Lock(&render_lock);
    for (;;) {
        while (!render_busy && !render_quit) CondVar_Wait(&render_wake, &render_lock);
        if (render_quit) break;
        LightLock_Unlock(&render_lock);
        N3DS_AT(1);
        n3ds_gpu_render(render_job, render_slider);
        N3DS_AT(1);
        LightLock_Lock(&render_lock);
        render_busy = false;
        CondVar_Broadcast(&render_done);
    }
    LightLock_Unlock(&render_lock);
}

static bool render_running(void)
{
    LightLock_Lock(&render_lock);
    const bool busy = render_busy;
    LightLock_Unlock(&render_lock);
    return busy;
}

static void render_wait(void)
{
    LightLock_Lock(&render_lock);
    while (render_busy) CondVar_Wait(&render_done, &render_lock);
    LightLock_Unlock(&render_lock);
}

static void render_post(void *job, float slider)
{
    LightLock_Lock(&render_lock);
    while (render_busy) CondVar_Wait(&render_done, &render_lock);
    render_job = job, render_slider = slider, render_busy = true;
    CondVar_Broadcast(&render_wake);
    LightLock_Unlock(&render_lock);
}

/* Movies: half of each frame's MDEC macroblocks decoded here on core 0 (idle then) while G does the rest. */
static LightLock mdec_lock;
static CondVar mdec_wake, mdec_done; /* waited on by the helper; by G */
static void (*mdec_job)(void *);
static void *mdec_arg;
static bool mdec_pending;

static void mdec_thread(void *arg)
{
    (void)arg;
    LightLock_Lock(&mdec_lock);
    for (;;) {
        while (!mdec_pending) CondVar_Wait(&mdec_wake, &mdec_lock);
        LightLock_Unlock(&mdec_lock);
        mdec_job(mdec_arg);
        LightLock_Lock(&mdec_lock);
        mdec_pending = false;
        CondVar_Broadcast(&mdec_done);
    }
}

static void mdec_start(void (*job)(void *), void *arg)
{
    LightLock_Lock(&mdec_lock);
    mdec_job = job, mdec_arg = arg, mdec_pending = true;
    CondVar_Broadcast(&mdec_wake);
    LightLock_Unlock(&mdec_lock);
}

static void mdec_wait(void)
{
    LightLock_Lock(&mdec_lock);
    while (mdec_pending) CondVar_Wait(&mdec_done, &mdec_lock);
    LightLock_Unlock(&mdec_lock);
}

static void render_apt_hook(APT_HookType hook, void *param)
{
    (void)param;
    if (hook == APTHOOK_ONSUSPEND || hook == APTHOOK_ONSLEEP || hook == APTHOOK_ONEXIT) render_wait();
}

static volatile uint32_t host_turns;
static void watchdog(void *arg)
{
    (void)arg;
    uint32_t seen = 0;
    for (int still = 0;;) {
        svcSleepThread(1000000000LL);
        if (host_turns != seen) { seen = host_turns, still = 0; continue; }
        if (++still != 3) continue;
        FILE *f = fopen(ROOT "/stuck.txt", "a");
        if (!f) continue;
        fprintf(f, "turn %lu: main at %d, drawing at %d (busy %d), G at %d; to G %lu bytes, from G %lu, pipe lock %ld, render lock %ld\n",
                (unsigned long)seen, n3ds_at[0], n3ds_at[1], render_busy, n3ds_at[2], (unsigned long)pipe_.ring[0].used,
                (unsigned long)pipe_.ring[1].used, (long)pipe_.lock, (long)render_lock);
        fclose(f);
    }
}

typedef struct { uint32_t at, bytes, writes; bool stepping, new_step; } SceneWait;

int main(void)
{
    osSetSpeedupEnable(true);
    gfxInitDefault();
    n3ds_panel_init();
    n3ds_log_init();
    mkdir(ROOT, 0777);
    n3ds_tune_load(ROOT "/tune.txt");
    fprintf(stderr, "ship3out 3DS\n");

    char image[256] = "";
    FILE *f = fopen(ROOT "/disc.txt", "r");
    if (f) {
        if (fgets(image, sizeof image, f)) image[strcspn(image, "\r\n")] = 0;
        fclose(f);
    }
    if (!*image) snprintf(image, sizeof image, "%s", ROOT "/wipeout3se.chd");
    setenv("SHIP3OUT_GAME_IMAGE", image, 1);
    /* Memory cards, as the desktop window prepares them. */
    mkdir(ROOT "/memcard", 0777);
    bool cards = true;
    for (unsigned slot = 0; cards && slot < 2; ++slot) {
        char path[128];
        static uint8_t card_data[MC_SIZE];
        snprintf(path, sizeof path, ROOT "/memcard/" SHIP_CARD_FILENAME, slot + 1);
        struct stat st;
        if (stat(path, &st)) {
            mc_format(card_data);
            cards = mc_save(path, card_data);
        }
        if (cards) setenv(slot ? "SHIP3OUT_CARD_2" : "SHIP3OUT_CARD", path, 1);
    }
    if (cards) setenv("SHIP3OUT_MEMCARDS", ROOT "/memcard", 1);
    else fprintf(stderr, "cannot prepare the memory cards\n");

    Config cfg;
    /* The game's options live in sdmc:/3ds/ship3out/ship3out.cfg, as on the desktop: menu edits come back in
     * LinkFrame.settings / .original and are kept and saved here (without that, the language picked on the
     * welcome screen was sent back as "none" every field). */
    config_defaults(&cfg);
    config_data_directory(ROOT);
    config_load(&cfg, config_default_path());
    if (n3ds_tune.skip_movies) cfg.skip_movies = true;

    LightLock_Init(&pipe_.lock);
    for (int i = 0; i < 2; ++i) CondVar_Init(&pipe_.readable[i]), CondVar_Init(&pipe_.writable[i]);
    pipe_.ring[0] = (Ring){malloc(64 << 10), 64 << 10, 0, 0};
    pipe_.ring[1] = (Ring){malloc(1 << 20), 1 << 20, 0, 0};

    bool new3ds = false;
    APT_CheckNew3DS(&new3ds);
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    if (new3ds && n3ds_tune.mdec_helper) {
        LightLock_Init(&mdec_lock);
        CondVar_Init(&mdec_wake), CondVar_Init(&mdec_done);
        if (threadCreate(mdec_thread, NULL, 32 << 10, prio - 1, 0, true))
            ship_mdec_helper = (ShipMdecHelper){mdec_start, mdec_wait};
    }
    if (!n3ds_tune.soft_gpu) n3ds_movie_init(prio + 1);
    ship_replay_room = n3ds_replay_room;
    /* G on core 2 of the New 3DS; this thread presents and feeds sound on core 0. */
    Thread g = threadCreate(g_thread, NULL, 1 << 20, prio - 1, new3ds ? 2 : 0, false);
    if (!g) { fprintf(stderr, "cannot start G\n"); n3ds_fatal(); }

    char hello = 0;
    if (!w_read(&hello, 1) || hello != LINK_GAME_HELLO) {
        fprintf(stderr, "G did not start (%d)\n", g_status);
        n3ds_fatal();
    }
    if (!n3ds_gpu_init()) n3ds_video_init();
    LightLock_Init(&render_lock);
    CondVar_Init(&render_wake), CondVar_Init(&render_done);
    Thread render = !n3ds_tune.draw_thread ? NULL : threadCreate(render_thread, NULL, 256 << 10, prio + 1, 0, false);
    static aptHookCookie render_cookie;
    aptHook(&render_cookie, render_apt_hook, NULL);
    if (n3ds_tune.profile) threadCreate(watchdog, NULL, 16 << 10, prio - 1, 0, true);
    n3ds_audio_init();
    void *pending = NULL;
    const void *last_scene = NULL;

    LinkSettings settings = live_settings(&cfg);
    static LinkAsk ask;
    static LinkFrame frame;
    static uint8_t rgb[LINK_MAX_W * LINK_MAX_H * 3];
    static int16_t pcm[LINK_MAX_AUDIO * 2];
    const uint64_t field_ticks = (uint64_t)SYSCLOCK_ARM11 * 50 / 2497; /* the PAL field, 49.94 Hz */
    const double wall_per_tick = (double)field_ticks * PSX_FRAME_PAL_DEN / PSX_FRAME_PAL_NUM;
    uint64_t next = svcGetSystemTick();
    uint32_t music_seed = (uint32_t)svcGetSystemTick() | 1;
    n3ds_profile_reset();

    while (N3DS_AT(0), aptMainLoop()) {
        N3DS_AT(0);
        ++host_turns;
        hidScanInput();
        const uint32_t held = hidKeysHeld();
        if ((held & (KEY_START | KEY_SELECT | KEY_L | KEY_R)) == (KEY_START | KEY_SELECT | KEY_L | KEY_R)) break;

        memset(&ask, 0, sizeof ask);
        uint32_t axes;
        ask.pad = read_pad(held | n3ds_test_keys(), &axes);
        ask.controllers.axes[0] = axes;
        ask.dev = n3ds_test_dev();
        ask.scene_picture = LINK_PICTURE_RGB;
        if (n3ds_tune.profile) ask.scene_flags |= LINK_SCENE_PROFILE;
        /* (Not while a movie shows: its pictures would be copied into the scene stream, unused here; capture
         * coming back reads all of VRAM again.) */
        if ((n3ds_tune.scene_probe || n3ds_tune.renderer) && !frame.rgb24) ask.scene_distance = SCENE_DRAW_ORIGINAL;
        /* renderer 1: races come from the scene, so G skips its PS1 drawing there. */
        if (n3ds_tune.renderer == 1 && frame.phase == PHASE_RACE) ask.scene_picture = LINK_PICTURE_NONE;
        /* scene_probe 2: in races the picture would come from the scene alone, so G skips its PS1 drawing
         * (skip_scene_draw) as for ship3out's own renderer; the top screen stays still meanwhile. */
        if (n3ds_tune.scene_probe == 2 && frame.phase == PHASE_RACE) ask.scene_picture = LINK_PICTURE_NONE;
        /* renderer 1: G runs each 25 Hz race update in `steps` steps of its own (ship3out's PAL 2X-8X), each sent
         * with the ships' and camera's poses there and its effects; one in five of 6 is drawn: 30 a second. */
        if (n3ds_tune.renderer == 1) ask.race_steps = (uint32_t)n3ds_tune.steps;
        /* Race steps: G answers at each step and each field. A picture is drawn at the first answer past each
         * 1/30 s (G's clock), between the last two steps; a step no picture will use skips G's per-step effects
         * and world sample. */
        const unsigned steps = n3ds_tune.steps > 1 ? (unsigned)n3ds_tune.steps : 0;
        const double update_g = 2.0 * PSX_FRAME_PAL_NUM / PSX_FRAME_PAL_DEN; /* G ticks a 25 Hz update */
        const double gap_g = steps ? update_g / steps : 0, slot_g = update_g * 25.0 / 30.0;
        static double last_step_g, next_slot_g;
        static bool have_step;
        if (n3ds_tune.renderer == 1 && steps && have_step && frame.phase == PHASE_RACE && frame.next_event_ticks) {
            const double next_step = last_step_g + gap_g;
            double slot = next_slot_g;
            while (slot <= last_step_g) slot += slot_g;
            if (slot > next_step + gap_g * 0.05) ask.scene_flags |= LINK_SCENE_SKIP_STEP;
        }
        ask.music_seed = music_seed;
        ask.settings = settings;
        ask.original = cfg.original;
        ask.original.present |= LINK_ORIGINAL_KEEP;

        const uint64_t t0 = svcGetSystemTick();
        const bool trace = false;
        if (trace) fprintf(stderr, "t %lu ask\n", (unsigned long)frame.frame);
        N3DS_AT(0);
        if (!w_write(&ask, sizeof ask)) break;
        N3DS_AT(0);
        /* G runs the field; meanwhile the last one's picture is drawn here. */
        const float slider = n3ds_test_slider(osGet3DSliderState());
        if (pending) {
            if (render) render_post(pending, slider);
            else n3ds_gpu_render(pending, slider);
        }
        pending = NULL;
        const uint64_t tr = svcGetSystemTick();
        N3DS_AT(0);
        if (!w_read(&frame, sizeof frame)) break;
        N3DS_AT(0);
        n3ds_scene_bytes(frame.scene_bytes + (frame.video == LINK_VIDEO_NEW ? frame.video_pitch * frame.height : 0));
        if (trace) fprintf(stderr, "t reply %.1f ms phase %lu\n", (svcGetSystemTick() - t0) * 1000.0 / SYSCLOCK_ARM11,
                           (unsigned long)frame.phase);
        if (!frame.ok) {
            fprintf(stderr, "G stopped: %s\n", frame.detail);
            n3ds_fatal();
        }
        const bool stepping = n3ds_tune.renderer == 1 && steps && frame.phase == PHASE_RACE &&
                              frame.next_event_ticks && !frame.pause_picture;
        const double g_now = (double)((uint64_t)frame.instructions_hi << 32 | frame.instructions_lo);
        bool draw = true, new_step = false;
        static double owed_lag; /* from a picture's mark to the answer it was decided at */
        float step_f = -1;
        if (!stepping) {
            have_step = false;
        } else {
            if (frame.race_tick >= LINK_RACE_CHECKPOINT) {
                if (!have_step) next_slot_g = g_now;
                last_step_g = g_now, have_step = new_step = true;
            }
            /* Decided when a step comes: the picture for 1/30 s mark T is between it and the step before. (G's field
             * answers fall on the steps, now just before, now just after: they decide only when no steps come.) */
            draw = have_step && g_now >= next_slot_g && (new_step || g_now - last_step_g > gap_g * 1.5);
            if (draw) {
                owed_lag = g_now - next_slot_g;
                const double f = 1 - (last_step_g - next_slot_g) / gap_g;
                step_f = f < 0 ? 0.0f : f > 1 ? 1.0f : (float)f;
                next_slot_g += slot_g;
                if (next_slot_g + 2 * slot_g < g_now) next_slot_g = g_now + slot_g; /* fell behind: start again */
            }
        }
        static bool draw_owed;
        static float owed_f;
        if (draw) draw_owed = true, owed_f = step_f;
        else if (stepping && have_step && draw_owed) {
            /* Late (the last picture is still being drawn): it shows where things are by now. */
            const double f = 1 - (last_step_g - (g_now - owed_lag)) / gap_g;
            owed_f = f < 0 ? 0.0f : f > 1 ? 1.0f : (float)f;
        }
        const size_t rgb_bytes = (size_t)frame.width * frame.height * 3;
        bool have = frame.picture == LINK_PICTURE_RGB;
        if (have && !w_read(rgb, rgb_bytes)) break;
        if (frame.spu_frames > LINK_MAX_AUDIO || frame.xa_frames > LINK_MAX_AUDIO) break;
        if (!w_read(pcm, frame.spu_frames * 4)) break;
        /* A movie's sound comes on its own, at its own rate. */
        static int16_t xa[LINK_MAX_AUDIO * 2];
        if (!w_read(xa, frame.xa_frames * 4)) break;
        n3ds_audio_movie(pcm, frame.spu_frames, xa, frame.xa_frames, frame.xa_rate, frame.xa_serial);
        n3ds_audio_push(pcm, frame.spu_frames);
        if (!w_read(NULL, frame.semantic_bytes + frame.spu_writes * sizeof(LinkSpuWrite) +
                          frame.spu_state_bytes))
            break;
        static uint8_t *scene_buf;
        static size_t scene_cap, scene_used;
        static SceneWait scene_wait[64];
        static unsigned scene_waiting;
        static uint32_t last_writes;
        if (frame.scene_bytes) {
            if (scene_used + frame.scene_bytes > scene_cap) {
                const size_t cap = scene_used + frame.scene_bytes + (256 << 10);
                uint8_t *grown = realloc(scene_buf, cap);
                if (!grown) break;
                scene_buf = grown, scene_cap = cap;
            }
            if (!w_read(scene_buf + scene_used, frame.scene_bytes)) break;
            scene_wait[scene_waiting++] = (SceneWait){(uint32_t)scene_used, frame.scene_bytes, n3ds_gpu_vram_writes(),
                                                      stepping, new_step};
            scene_used += frame.scene_bytes;
        } else if (new_step && scene_waiting) {
            scene_wait[scene_waiting - 1].new_step = true;
        }
        if (frame.video == LINK_VIDEO_NEW && !w_read(NULL, (size_t)frame.video_pitch * frame.height)) break;
        if (!w_read(NULL, link_menu_bytes(frame.menu_glyphs, frame.menu_view))) break;
        if (frame.game_flags & LINK_GAME_PLAY_RECORDING && !w_read(NULL, LINK_RECORDING_NAME)) break;
        if (frame.race_setup) {
            LinkRaceSetup setup;
            if (!w_read(&setup, sizeof setup)) break;
            if (setup.ghost_bytes && !w_read(NULL, setup.ghost_bytes)) break;
        }
        if (frame.original.present & LINK_ORIGINAL_ALL) {
            cfg.original = frame.original;
            cfg.original.present &= (1u << LINK_ORIGINAL_BUTTON) - 1;
            config_save(&cfg);
        }
        if (frame.settings.flags & LINK_SETTINGS_ENABLED) {
            const LinkSettings *edit = &frame.settings;
            cfg.music = (edit->flags & LINK_SETTINGS_MUSIC) != 0;
            cfg.skip_movies = (edit->flags & LINK_SETTINGS_SKIP_MOVIES) != 0;
            cfg.language = (edit->flags & LINK_SETTINGS_LANGUAGE_MASK) >> LINK_SETTINGS_LANGUAGE_SHIFT;
            for (unsigned p = 0; p < 2; p++) {
                const unsigned brakes = link_settings_brakes(edit, p);
                cfg.analog_airbrakes[p] = (brakes & LINK_BRAKE_ANALOG) != 0;
                cfg.trigger_feedback[p] = brakes >> LINK_BRAKE_FEEDBACK_SHIFT;
            }
            settings = live_settings(&cfg);
            config_save(&cfg);
            n3ds_logf("settings: language %u music %d skip movies %d\n", cfg.language, cfg.music, cfg.skip_movies);
        }
        if (frame.game_flags & LINK_GAME_EXIT) break;
        {
            touchPosition at = {0};
            if (held & KEY_TOUCH) hidTouchRead(&at);
            int tx = at.px, ty = at.py;
            const bool touched = n3ds_test_touch(&tx, &ty) || (held & KEY_TOUCH);
            n3ds_panel_touch(touched, tx, ty);
            n3ds_panel_frame(frame.rgb24);
        }
        const uint64_t t1 = svcGetSystemTick();
        /* The picture thread still drawing: wait only if the scene queue or G's recording would overflow. */
        if (render_running() && (scene_waiting == sizeof scene_wait / sizeof *scene_wait || !n3ds_gpu_can_defer()))
            N3DS_AT(0), render_wait();
        N3DS_AT(0);
        bool drawn = false;
        if (!render_running()) {
            for (unsigned i = 0; i < scene_waiting; ++i) {
                const SceneWait *w = &scene_wait[i];
                last_scene = n3ds_scene_decode(scene_buf + w->at, w->bytes, w->stepping);
                last_writes = w->writes;
                if (last_scene && w->new_step) n3ds_gpu_motion_sample(last_scene);
            }
            scene_waiting = 0, scene_used = 0;
            if (n3ds_gpu_active() && draw_owed) {
                if (last_scene && n3ds_tune.renderer && frame.phase == PHASE_RACE)
                    n3ds_gpu_scene_at(last_scene, stepping ? owed_f : -1.0f, last_writes);
                pending = n3ds_gpu_take();
                drawn = true;
                n3ds_test_gpu_shot(slider, have ? rgb : NULL, (int)frame.width, (int)frame.height);
            }
            if (!n3ds_gpu_active() || drawn) draw_owed = false;
        }
        n3ds_steps_counted(stepping, frame.race_tick, drawn);
        if (n3ds_gpu_active()) {
        } else if (have) {
            n3ds_video_present(rgb, (int)frame.width, (int)frame.height, frame.rgb24 != 0);
        }
        const uint64_t t2 = svcGetSystemTick();
        n3ds_profile_field(t1 - tr, (tr - t0) + (t2 - t1), frame.phase, &frame.cpu_profile);

        /* Pace to G's own clock (a field a turn, or a race step); behind by more than 4 fields, stop catching
         * up. */
        const uint64_t g_clock = (uint64_t)frame.instructions_hi << 32 | frame.instructions_lo;
        static uint64_t g_base;
        if (!g_base || g_clock < g_base) g_base = g_clock, next = svcGetSystemTick();
        const uint64_t due = next + (uint64_t)((double)(g_clock - g_base) * wall_per_tick);
        const uint64_t now = svcGetSystemTick();
        N3DS_AT(0);
        if (now < due) svcSleepThread((due - now) * 1000000000ull / SYSCLOCK_ARM11);
        else if (now - due > 4 * field_ticks) g_base = g_clock, next = now;
        n3ds_test_step(frame.frame);
    }

    if (render) {
        LightLock_Lock(&render_lock);
        while (render_busy) CondVar_Wait(&render_done, &render_lock);
        render_quit = true;
        CondVar_Broadcast(&render_wake);
        LightLock_Unlock(&render_lock);
        threadJoin(render, U64_MAX);
    }
    link_close();
    n3ds_audio_exit();
    n3ds_video_exit();
    gfxExit();
    return 0;
}

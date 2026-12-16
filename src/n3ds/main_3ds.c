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
#include "n3ds.h"

#define ROOT "sdmc:/3ds/ship3out"

/* The link: two byte rings, one lock and condition. */
typedef struct {
    uint8_t *data;
    size_t size, head, used;
} Ring;

static struct {
    LightLock lock;
    CondVar changed;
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
            if (!n) { CondVar_Wait(&pipe_.changed, &pipe_.lock); continue; }
            if (n > bytes) n = bytes;
            const size_t tail = (r->head + r->used) % r->size;
            const size_t first = n < r->size - tail ? n : r->size - tail;
            memcpy(r->data + tail, p, first);
            memcpy(r->data, p + first, n - first);
            r->used += n;
        } else {
            n = r->used;
            if (!n) { CondVar_Wait(&pipe_.changed, &pipe_.lock); continue; }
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
        CondVar_Broadcast(&pipe_.changed);
    }
    const bool ok = !bytes;
    LightLock_Unlock(&pipe_.lock);
    return ok;
}

/* G's side: it writes to the window's ring and reads from its own. */
static bool g_transfer(void *context, void *data, size_t bytes, bool writing)
{
    (void)context;
    return link_transfer(writing ? 1 : 0, data, bytes, writing);
}

static bool w_write(const void *data, size_t bytes) { return link_transfer(0, (void *)data, bytes, true); }
static bool w_read(void *data, size_t bytes) { return link_transfer(1, data, bytes, false); }

static int g_status = -1;
static void g_thread(void *arg)
{
    (void)arg;
    static char *argv[] = {"ship3out-machine-g", ROOT, "1", "g", "none", "on", NULL};
    static const MachineLink link = {NULL, g_transfer};
    g_status = machine_g_main(6, argv, &link);
    fprintf(stderr, "[G] stopped: %d\n", g_status);
    LightLock_Lock(&pipe_.lock);
    pipe_.closed = true;
    CondVar_Broadcast(&pipe_.changed);
    LightLock_Unlock(&pipe_.lock);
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

int main(void)
{
    osSetSpeedupEnable(true);
    gfxInitDefault();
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
    config_defaults(&cfg);
    cfg.skip_movies = n3ds_tune.skip_movies;

    LightLock_Init(&pipe_.lock);
    CondVar_Init(&pipe_.changed);
    pipe_.ring[0] = (Ring){malloc(64 << 10), 64 << 10, 0, 0};
    pipe_.ring[1] = (Ring){malloc(1 << 20), 1 << 20, 0, 0};

    bool new3ds = false;
    APT_CheckNew3DS(&new3ds);
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    /* G on core 2 of the New 3DS; this thread presents and feeds sound on core 0. */
    Thread g = threadCreate(g_thread, NULL, 1 << 20, prio - 1, new3ds ? 2 : 0, false);
    if (!g) { fprintf(stderr, "cannot start G\n"); n3ds_fatal(); }

    char hello = 0;
    if (!w_read(&hello, 1) || hello != LINK_GAME_HELLO) {
        fprintf(stderr, "G did not start (%d)\n", g_status);
        n3ds_fatal();
    }
    if (!n3ds_gpu_init()) n3ds_video_init();
    n3ds_audio_init();
    void *pending = NULL;

    const LinkSettings settings = live_settings(&cfg);
    static LinkAsk ask;
    static LinkFrame frame;
    static uint8_t rgb[LINK_MAX_W * LINK_MAX_H * 3];
    static int16_t pcm[LINK_MAX_AUDIO * 2];
    const uint64_t field_ticks = (uint64_t)SYSCLOCK_ARM11 * 50 / 2497; /* the PAL field, 49.94 Hz */
    uint64_t next = svcGetSystemTick();
    uint32_t music_seed = (uint32_t)svcGetSystemTick() | 1;
    n3ds_profile_reset();

    while (aptMainLoop()) {
        hidScanInput();
        const uint32_t held = hidKeysHeld();
        if ((held & (KEY_START | KEY_SELECT | KEY_L | KEY_R)) == (KEY_START | KEY_SELECT | KEY_L | KEY_R)) break;

        memset(&ask, 0, sizeof ask);
        uint32_t axes;
        ask.pad = read_pad(held | n3ds_test_keys(), &axes);
        ask.controllers.axes[0] = axes;
        ask.scene_picture = LINK_PICTURE_RGB;
        if (n3ds_tune.profile) ask.scene_flags |= LINK_SCENE_PROFILE;
        ask.music_seed = music_seed;
        ask.settings = settings;
        ask.original = cfg.original;
        ask.original.present |= LINK_ORIGINAL_KEEP;

        const uint64_t t0 = svcGetSystemTick();
        const bool trace = false;
        if (trace) fprintf(stderr, "t %lu ask\n", (unsigned long)frame.frame);
        if (!w_write(&ask, sizeof ask)) break;
        /* G runs the field; meanwhile the last one's picture is drawn here. */
        const float slider = n3ds_test_slider(osGet3DSliderState());
        if (pending) {
            if (trace) fprintf(stderr, "t render\n");
            n3ds_gpu_render(pending, slider);
            if (trace) fprintf(stderr, "t rendered %.1f ms\n", (svcGetSystemTick() - t0) * 1000.0 / SYSCLOCK_ARM11);
        }
        pending = NULL;
        const uint64_t tr = svcGetSystemTick();
        if (!w_read(&frame, sizeof frame)) break;
        if (trace) fprintf(stderr, "t reply %.1f ms phase %lu\n", (svcGetSystemTick() - t0) * 1000.0 / SYSCLOCK_ARM11,
                           (unsigned long)frame.phase);
        if (!frame.ok) {
            fprintf(stderr, "G stopped: %s\n", frame.detail);
            n3ds_fatal();
        }
        const size_t rgb_bytes = (size_t)frame.width * frame.height * 3;
        bool have = frame.picture == LINK_PICTURE_RGB;
        if (have && !w_read(rgb, rgb_bytes)) break;
        if (frame.spu_frames > LINK_MAX_AUDIO || frame.xa_frames > LINK_MAX_AUDIO) break;
        if (!w_read(pcm, frame.spu_frames * 4)) break;
        n3ds_audio_push(pcm, frame.spu_frames);
        if (!w_read(NULL, frame.xa_frames * 4 + frame.semantic_bytes + frame.spu_writes * sizeof(LinkSpuWrite) +
                          frame.spu_state_bytes + frame.scene_bytes))
            break;
        if (frame.video == LINK_VIDEO_NEW && !w_read(NULL, (size_t)frame.video_pitch * frame.height)) break;
        if (!w_read(NULL, link_menu_bytes(frame.menu_glyphs, frame.menu_view))) break;
        if (frame.game_flags & LINK_GAME_PLAY_RECORDING && !w_read(NULL, LINK_RECORDING_NAME)) break;
        if (frame.race_setup) {
            LinkRaceSetup setup;
            if (!w_read(&setup, sizeof setup)) break;
            if (setup.ghost_bytes && !w_read(NULL, setup.ghost_bytes)) break;
        }
        if (frame.game_flags & LINK_GAME_EXIT) break;
        const uint64_t t1 = svcGetSystemTick();
        if (n3ds_gpu_active()) {
            pending = n3ds_gpu_take();
            if (trace) fprintf(stderr, "t taken\n");
            n3ds_test_gpu_shot(slider, have ? rgb : NULL, (int)frame.width, (int)frame.height);
        } else if (have) {
            n3ds_video_present(rgb, (int)frame.width, (int)frame.height, frame.rgb24 != 0);
        }
        const uint64_t t2 = svcGetSystemTick();
        n3ds_profile_field(t1 - tr, (tr - t0) + (t2 - t1), frame.phase, &frame.cpu_profile);

        /* Pace to the PAL field; behind by more than 4 fields, stop catching up. */
        next += field_ticks;
        const uint64_t now = svcGetSystemTick();
        if (now < next) svcSleepThread((next - now) * 1000000000ull / SYSCLOCK_ARM11);
        else if (now - next > 4 * field_ticks) next = now;
        n3ds_test_step(frame.frame);
    }

    LightLock_Lock(&pipe_.lock);
    pipe_.closed = true;
    CondVar_Broadcast(&pipe_.changed);
    LightLock_Unlock(&pipe_.lock);
    n3ds_audio_exit();
    n3ds_video_exit();
    gfxExit();
    return 0;
}

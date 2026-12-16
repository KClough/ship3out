/* The 3DS host's small pieces: tunables, log, software present, sound,
 * profile lines and the emulator test script. */
#include <3ds.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "n3ds.h"
#include "wipe/link.h"

#define ROOT "sdmc:/3ds/ship3out"

N3dsTune n3ds_tune = {
    .stick_dead = 12, .stick_range = 150, .skip_movies = 0, .soft_gpu = 0,
    .stereo_plane = 1200.0f, .stereo_strength = 10.0f, .stereo_pop = 0.0f,
    .bilinear = 0, .aa = 2, .profile = 0,
};

void n3ds_tune_load(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) { /* write the defaults, so there is a file to edit */
        if ((f = fopen(path, "w"))) {
            fprintf(f, "# ship3out 3DS tunables; read at start\n"
                       "stick_dead = %d\nstick_range = %d\nskip_movies = %d\nsoft_gpu = %d\n"
                       "stereo_plane = %g\nstereo_strength = %g\nstereo_pop = %g\nbilinear = %d\naa = %d\nprofile = %d\n",
                    n3ds_tune.stick_dead, n3ds_tune.stick_range, n3ds_tune.skip_movies, n3ds_tune.soft_gpu,
                    (double)n3ds_tune.stereo_plane, (double)n3ds_tune.stereo_strength,
                    (double)n3ds_tune.stereo_pop, n3ds_tune.bilinear, n3ds_tune.aa, n3ds_tune.profile);
            fclose(f);
        }
        return;
    }
    char line[128], key[64];
    float v;
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, " %63[a-z_] = %f", key, &v) != 2) continue;
        if (!strcmp(key, "stick_dead")) n3ds_tune.stick_dead = (int)v;
        else if (!strcmp(key, "stick_range")) n3ds_tune.stick_range = (int)v > 0 ? (int)v : 150;
        else if (!strcmp(key, "skip_movies")) n3ds_tune.skip_movies = (int)v;
        else if (!strcmp(key, "soft_gpu")) n3ds_tune.soft_gpu = (int)v;
        else if (!strcmp(key, "stereo_plane")) n3ds_tune.stereo_plane = v;
        else if (!strcmp(key, "stereo_strength")) n3ds_tune.stereo_strength = v;
        else if (!strcmp(key, "stereo_pop")) n3ds_tune.stereo_pop = v;
        else if (!strcmp(key, "bilinear")) n3ds_tune.bilinear = (int)v;
        else if (!strcmp(key, "aa")) n3ds_tune.aa = (int)v == 1 || (int)v == 4 ? (int)v : 2;
        else if (!strcmp(key, "profile")) n3ds_tune.profile = (int)v;
        else if (!strcmp(key, "hw_compare")) n3ds_tune.hw_compare = (int)v;
    }
    fclose(f);
}

static PrintConsole bottom;

/* Queued log lines: the host and G threads never wait on an SD write (one took 5 s on hardware). */
enum { LOG_RING = 32 << 10 };
static char log_ring[LOG_RING];
static size_t log_head, log_tail;
static LightLock log_lock;
static LightEvent log_wake;

static void log_writer(void *arg)
{
    (void)arg;
    static char chunk[4096];
    for (;;) {
        LightEvent_WaitTimeout(&log_wake, 500 * 1000000LL);
        size_t n = 0;
        LightLock_Lock(&log_lock);
        while (log_tail != log_head && n < sizeof chunk) {
            chunk[n++] = log_ring[log_tail];
            log_tail = (log_tail + 1) % LOG_RING;
        }
        LightLock_Unlock(&log_lock);
        if (n) {
            fwrite(chunk, 1, n, stderr);
            fflush(stderr);
        }
    }
}

void n3ds_logf(const char *fmt, ...)
{
    char line[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n >= (int)sizeof line) n = sizeof line - 1;
    LightLock_Lock(&log_lock);
    for (int i = 0; i < n; ++i) {
        const size_t next = (log_head + 1) % LOG_RING;
        if (next == log_tail) break; /* (full: the rest is dropped) */
        log_ring[log_head] = line[i];
        log_head = next;
    }
    LightLock_Unlock(&log_lock);
    LightEvent_Signal(&log_wake);
}

void n3ds_log_init(void)
{
    consoleInit(GFX_BOTTOM, &bottom);
    mkdir(ROOT, 0777);
    if (freopen(ROOT "/log.txt", "w", stderr)) setvbuf(stderr, NULL, _IOLBF, 0);
    LightLock_Init(&log_lock);
    LightEvent_Init(&log_wake, RESET_ONESHOT);
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    threadCreate(log_writer, NULL, 16 * 1024, prio < 0x3E ? prio + 2 : prio, 0, true);
}

void n3ds_fatal(void)
{
    printf("\nship3out stopped; see " ROOT "/log.txt\nPress START to exit.\n");
    fflush(stderr);
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        gspWaitForVBlank();
    }
    gfxExit();
    exit(1);
}

/* Software present: the scanout scaled to 240 lines and a 4:3 width,
 * centred on the 400x240 top screen (BGR8, stored column by column). */
static uint8_t last[512 * 256 * 3];
static int last_w, last_h;

void n3ds_video_init(void)
{
    gfxSetScreenFormat(GFX_TOP, GSP_BGR8_OES);
    gfxSetDoubleBuffering(GFX_TOP, true);
    gfxSet3D(false);
}

void n3ds_video_exit(void) {}

static void blit(uint8_t *fb, const uint8_t *rgb, int w, int h)
{
    const int out_w = 320, x0 = (400 - out_w) / 2;
    memset(fb, 0, 400 * 240 * 3);
    int src_x[400];
    for (int x = 0; x < out_w; ++x) src_x[x] = x * w / out_w;
    for (int y = 0; y < 240; ++y) {
        const int sy = y * h / 240;
        const uint8_t *row = rgb + (size_t)sy * w * 3;
        uint8_t *col = fb + (239 - y) * 3;
        for (int x = 0; x < out_w; ++x) {
            const uint8_t *p = row + src_x[x] * 3;
            uint8_t *d = col + (x0 + x) * 240 * 3;
            d[0] = p[2];
            d[1] = p[1];
            d[2] = p[0];
        }
    }
}

void n3ds_video_present(const uint8_t *rgb, int w, int h, bool rgb24)
{
    (void)rgb24;
    if (w <= 0 || h <= 0 || w > 1024 || h > 512) return;
    blit(gfxGetFramebuffer(GFX_TOP, GFX_LEFT, NULL, NULL), rgb, w, h);
    if (w <= 512 && h <= 256) {
        memcpy(last, rgb, (size_t)w * h * 3);
        last_w = w;
        last_h = h;
    }
    gfxFlushBuffers();
    gfxSwapBuffers();
    char name[64];
    if (n3ds_test_shot_due(name, sizeof name) && last_w) {
        char path[128];
        snprintf(path, sizeof path, ROOT "/test/%s.ppm", name);
        FILE *f = fopen(path, "wb");
        if (f) {
            fprintf(f, "P6\n%d %d\n255\n", last_w, last_h);
            fwrite(last, 1, (size_t)last_w * last_h * 3, f);
            fclose(f);
        }
    }
}

/* Sound: each field's 44.1 kHz stereo into its own wave buffer. */
enum { WAVES = 12, WAVE_FRAMES = 2048 };
static ndspWaveBuf waves[WAVES];
static int16_t *wave_data;
static bool audio_on;
static unsigned wave_next;

void n3ds_audio_init(void)
{
    if (R_FAILED(ndspInit())) {
        fprintf(stderr, "ndspInit failed: no sound (dump the DSP firmware with DSP1)\n");
        return;
    }
    wave_data = linearAlloc(WAVES * WAVE_FRAMES * 4);
    if (!wave_data) return;
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnReset(0);
    ndspChnSetInterp(0, NDSP_INTERP_LINEAR);
    ndspChnSetRate(0, 44100.0f);
    ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);
    float mix[12] = {1.0f, 1.0f};
    ndspChnSetMix(0, mix);
    memset(waves, 0, sizeof waves);
    for (int i = 0; i < WAVES; ++i) {
        waves[i].data_pcm16 = wave_data + i * WAVE_FRAMES * 2;
        waves[i].status = NDSP_WBUF_DONE;
    }
    audio_on = true;
}

void n3ds_audio_exit(void)
{
    if (!audio_on) return;
    ndspChnReset(0);
    ndspExit();
    linearFree(wave_data);
    audio_on = false;
}

void n3ds_audio_push(const int16_t *stereo, unsigned frames)
{
    if (!audio_on || !frames) return;
    if (frames > WAVE_FRAMES) frames = WAVE_FRAMES;
    ndspWaveBuf *w = &waves[wave_next];
    if (w->status != NDSP_WBUF_DONE && w->status != NDSP_WBUF_FREE) return; /* behind: drop this field */
    memcpy(w->data_pcm16, stereo, frames * 4);
    w->nsamples = frames;
    DSP_FlushDataCache(w->data_pcm16, frames * 4);
    ndspChnWaveBufAdd(0, w);
    wave_next = (wave_next + 1) % WAVES;
}

/* Per-second profile: fields asked, G time, present time. */
static uint64_t prof_start, prof_g, prof_present;
static unsigned prof_fields;
static uint64_t prof_cpu[7]; /* game physics graphics raster scene audio reply, ns */

void n3ds_profile_reset(void)
{
    prof_start = svcGetSystemTick();
    prof_g = prof_present = 0;
    prof_fields = 0;
    memset(prof_cpu, 0, sizeof prof_cpu);
}

void n3ds_profile_field(uint64_t g_ticks, uint64_t present_ticks, uint32_t phase, const void *cpu_profile)
{
    const LinkCpuProfile *c = cpu_profile;
    if (c && c->samples) {
        const uint32_t v[7] = {c->game_ns, c->physics_ns, c->graphics_ns, c->raster_ns, c->scene_ns, c->audio_ns, c->reply_ns};
        for (int i = 0; i < 7; ++i) prof_cpu[i] += v[i];
    }
    prof_g += g_ticks;
    prof_present += present_ticks;
    ++prof_fields;
    const uint64_t now = svcGetSystemTick();
    if (now - prof_start < SYSCLOCK_ARM11) return;
    const double ms = 1000.0 / SYSCLOCK_ARM11;
    double gpu_ms = 0;
    unsigned gpu_frames = 0, gpu_cmds = 0, gpu_decodes = 0;
    n3ds_gpu_stats(&gpu_ms, &gpu_frames, &gpu_cmds, &gpu_decodes);
    unsigned disc_misses = 0, disc_seeks = 0;
    n3ds_disc_stats(&disc_misses, &disc_seeks);
    if (n3ds_tune.profile && gpu_frames)
        n3ds_logf("gpu frames %u render %.0f ms cmds/frame %u decodes %u | cd misses %u seeks %u\n", gpu_frames,
                  gpu_ms, gpu_cmds / gpu_frames, gpu_decodes, disc_misses, disc_seeks);
    if (n3ds_tune.profile)
        n3ds_logf("prof fields %u g %.0f ms present %.0f ms phase %lu | game %.0f phys %.0f gfx %.0f raster %.0f scene %.0f audio %.0f reply %.0f\n",
                prof_fields, prof_g * ms, prof_present * ms, (unsigned long)phase, prof_cpu[0] / 1e6, prof_cpu[1] / 1e6,
                prof_cpu[2] / 1e6, prof_cpu[3] / 1e6, prof_cpu[4] / 1e6, prof_cpu[5] / 1e6, prof_cpu[6] / 1e6);
    printf("\x1b[1;1Hfields/s %2u  G %4.0f ms  present %3.0f ms  \n", prof_fields, prof_g * ms, prof_present * ms);
    n3ds_profile_reset();
}

/* Test script, one command per line, by PAL field:
 *   <field> HOLD <fields> <BUTTON>...   buttons: CROSS CIRCLE SQUARE TRIANGLE START SELECT
 *                                        UP DOWN LEFT RIGHT L1 R1 L2 R2
 *   <field> SHOT <name>                 save the next picture as test/<name>.ppm (and _r for the right eye)
 *   <field> SLIDER <0..1>               pretend the 3D slider is there
 *   <field> QUIT */
typedef struct { uint32_t at, until, keys; int kind; float value; char name[32]; } TestCommand;
enum { TEST_HOLD, TEST_SHOT, TEST_SLIDER, TEST_QUIT };
static TestCommand *script;
static unsigned script_count;
static bool script_loaded;
static uint32_t test_field;
static char shot_pending[32];
static float slider_override = -1;

static const struct { const char *name; uint32_t key; } key_names[] = {
    {"CROSS", KEY_B}, {"CIRCLE", KEY_A}, {"SQUARE", KEY_Y}, {"TRIANGLE", KEY_X}, {"START", KEY_START},
    {"SELECT", KEY_SELECT}, {"UP", KEY_DUP}, {"DOWN", KEY_DDOWN}, {"LEFT", KEY_DLEFT}, {"RIGHT", KEY_DRIGHT},
    {"L1", KEY_L}, {"R1", KEY_R}, {"L2", KEY_ZL}, {"R2", KEY_ZR},
};

static void load_script(void)
{
    script_loaded = true;
    FILE *f = fopen(ROOT "/test/script.txt", "r");
    if (!f) return;
    char line[256];
    unsigned cap = 0;
    while (fgets(line, sizeof line, f)) {
        TestCommand c = {0};
        char verb[16];
        int used = 0;
        if (sscanf(line, "%lu %15s %n", (unsigned long *)&c.at, verb, &used) < 2) continue;
        const char *rest = line + used;
        if (!strcmp(verb, "HOLD")) {
            unsigned long n = 0;
            int more = 0;
            sscanf(rest, "%lu %n", &n, &more);
            c.until = c.at + (uint32_t)n;
            char word[16];
            rest += more;
            while (sscanf(rest, "%15s %n", word, &more) == 1) {
                for (size_t i = 0; i < sizeof key_names / sizeof *key_names; ++i)
                    if (!strcmp(word, key_names[i].name)) c.keys |= key_names[i].key;
                rest += more;
            }
            c.kind = TEST_HOLD;
        } else if (!strcmp(verb, "SHOT")) {
            sscanf(rest, "%31s", c.name);
            c.kind = TEST_SHOT;
        } else if (!strcmp(verb, "SLIDER")) {
            sscanf(rest, "%f", &c.value);
            c.kind = TEST_SLIDER;
        } else if (!strcmp(verb, "QUIT")) {
            c.kind = TEST_QUIT;
        } else continue;
        if (script_count == cap) {
            cap = cap ? cap * 2 : 64;
            script = realloc(script, cap * sizeof *script);
        }
        script[script_count++] = c;
    }
    fclose(f);
    fprintf(stderr, "test script: %u commands\n", script_count);
}

uint32_t n3ds_test_keys(void)
{
    if (!script_loaded) load_script();
    uint32_t keys = 0;
    for (unsigned i = 0; i < script_count; ++i)
        if (script[i].kind == TEST_HOLD && test_field >= script[i].at && test_field < script[i].until)
            keys |= script[i].keys;
    return keys;
}

void n3ds_test_step(uint32_t field)
{
    test_field = field;
    for (unsigned i = 0; i < script_count; ++i) {
        if (script[i].at != field) continue;
        if (script[i].kind == TEST_SHOT) snprintf(shot_pending, sizeof shot_pending, "%s", script[i].name);
        else if (script[i].kind == TEST_SLIDER) slider_override = script[i].value;
        else if (script[i].kind == TEST_QUIT) {
            fprintf(stderr, "test script: quit at field %lu\n", (unsigned long)field);
            fflush(stderr);
            n3ds_audio_exit();
            gfxExit();
            exit(0);
        }
    }
}

float n3ds_test_slider(float real) { return slider_override >= 0 ? slider_override : real; }

/* GPU runs: a due shot is taken from the framebuffers once the frame taken now is drawn (next field). */
static char gpu_shot_name[32];
void n3ds_test_gpu_shot(float slider, const uint8_t *sw_rgb, int sw_w, int sw_h)
{
    if (gpu_shot_name[0]) {
        char left[128], right[128];
        snprintf(left, sizeof left, ROOT "/test/%s.ppm", gpu_shot_name);
        snprintf(right, sizeof right, ROOT "/test/%s_r.ppm", gpu_shot_name);
        n3ds_gpu_shot(left, right, slider > 0.0f);
        if (!strcmp(gpu_shot_name, "texdump")) n3ds_gpu_dump_textures(ROOT "/test");
        gpu_shot_name[0] = 0;
    }
    char name[32];
    if (sw_rgb && sw_w > 0 && n3ds_test_shot_due(name, sizeof name)) {
        char path[128];
        snprintf(path, sizeof path, ROOT "/test/%s_sw.ppm", name);
        FILE *f = fopen(path, "wb");
        if (f) {
            fprintf(f, "P6\n%d %d\n255\n", sw_w, sw_h);
            fwrite(sw_rgb, 1, (size_t)sw_w * sw_h * 3, f);
            fclose(f);
        }
        snprintf(gpu_shot_name, sizeof gpu_shot_name, "%s", name);
        return;
    }
    if (n3ds_test_shot_due(name, sizeof name)) snprintf(gpu_shot_name, sizeof gpu_shot_name, "%s", name);
}

bool n3ds_test_shot_due(char *name, int size)
{
    if (!shot_pending[0]) return false;
    snprintf(name, (size_t)size, "%s", shot_pending);
    shot_pending[0] = 0;
    return true;
}

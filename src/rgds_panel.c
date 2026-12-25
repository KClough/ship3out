/* Local RG DS Plus patch: the bottom screen shows the music, as on the 3DS (src/n3ds/music_panel.c there): one of
 * WipEout 3's menu pages, its font taken from VRAM, its colours and its notched plates. Tap a plate: the track
 * before, random or repeat, the track after. The page is drawn by the CPU into memory, only what changed, and
 * reaches the screen through the game's own GPU device on a second window, once per change (the clock: once a
 * second), never waiting for that screen; the race's pictures lose nothing to it.
 *
 * SHIP3OUT_PANEL_DISPLAY (a display name such as "DSI-1") turns it on. SHIP3OUT_TOUCH_DEVICE (an evdev node; default:
 * the first touch screen) and SHIP3OUT_TOUCH_ORIENT ("swap" "flipx" "flipy") say where taps come from. */
#ifdef SHIP_MUSIC_PANEL
#define _GNU_SOURCE
#include "rgds_panel.h"

#include <SDL3/SDL.h>
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "wipe/music_panel.h"

/* The 3DS layout (320 x 240) at 3 screen pixels a unit, centred on the 1024 x 768 screen. */
enum { W = 320, H = 240, LEFT = 16, RIGHT = 304, PLATE_Y = 184, PLATE_H = 36, TAP_Y = 160 };
enum { SCALE = 3, SW = 1024, SH = 768, OX = (SW - W * SCALE) / 2, OY = (SH - H * SCALE) / 2 };

/* The menus' colours; the grey is the 3DS page's (95, 97, 101), which the user chose there by eye. */
#define RGB(r, g, b) ((uint32_t)(r) | (uint32_t)(g) << 8 | (uint32_t)(b) << 16 | 0xff000000u) /* R, G, B, A bytes */
#define PAGE   RGB(95, 97, 101)
#define INK    RGB(14, 16, 18)
#define CREAM  RGB(190, 215, 231)
#define PLATE  RGB(161, 166, 175)
#define PLATE2 RGB(142, 145, 152)
#define BLACK  RGB(0, 0, 0)

static const struct { int x, w; uint32_t color; } plates[3] = {
    {LEFT, 92, PLATE}, {LEFT + 98, 92, PLATE2}, {LEFT + 196, 92, PLATE},
};

static struct {
    bool on;
    SDL_GPUDevice *device;
    SDL_Window *window, *main;
    SDL_GPUTexture *texture;
    SDL_GPUTransferBuffer *transfer;
    uint32_t pixels[SW * SH];
    int dirty_y0, dirty_y1;  /* screen rows to upload, [y0, y1) */
    bool show;               /* the texture is newer than the screen */
    int touch_fd, min_x, max_x, min_y, max_y, down, x, y, tapped;
    bool swap, flip_x, flip_y;
} panel = {.touch_fd = -1, .max_x = 1, .max_y = 1};

static int pressed;
static bool was_held;

static void mark(int y, int h)
{
    const int y0 = OY + y * SCALE, y1 = OY + (y + h) * SCALE;
    if (panel.dirty_y1 <= panel.dirty_y0) panel.dirty_y0 = y0, panel.dirty_y1 = y1;
    else panel.dirty_y0 = SDL_min(panel.dirty_y0, y0), panel.dirty_y1 = SDL_max(panel.dirty_y1, y1);
    panel.dirty_y0 = SDL_max(panel.dirty_y0, 0), panel.dirty_y1 = SDL_min(panel.dirty_y1, SH);
}

/* In page units. */
static void fill(int x, int y, int w, int h, uint32_t c)
{
    const int x0 = SDL_max(x, 0) * SCALE + OX, x1 = SDL_min(x + w, W) * SCALE + OX;
    const int y0 = SDL_max(y, 0) * SCALE + OY, y1 = SDL_min(y + h, H) * SCALE + OY;
    for (int j = y0; j < y1; ++j)
        for (int i = x0; i < x1; ++i) panel.pixels[j * SW + i] = c;
}

/* A string in the menus' font, each texel `scale` units; returns its width (with draw false, only that). */
static int text(const char *s, int x, int y, int scale, uint32_t c, bool draw)
{
    const int from = x;
    int code = 0;
    for (; *s; ++s) {
        const char ch = *s;
        if (ch == ' ') { x += 4 * scale; continue; }
        if (ch >= 'A' && ch <= 'Z') code = ch - 'A';
        else if (ch >= 'a' && ch <= 'z') code = ch - 'a';
        else if (ch >= '0' && ch <= '9') code = ch - 22;
        else switch (ch) {
        case ':': code = 36; break;
        case '/': code = 38; break;
        case '+': code = 39; break;
        case '-': code = 40; break;
        case '%': code = 41; break;
        case '[': code = 46; break;
        case ']': code = 47; break;
        case '?': code = 50; break;
        default: code = 37; break;
        }
        const ShipPanelGlyph *g = &ship_music_panel.font[code];
        for (int j = 0; draw && j < 18; ++j)
            for (int i = 0; i < g->width; ++i)
                if (g->row[j] >> i & 1) fill(x + i * scale, y + j * scale, scale, scale, c);
        x += g->width * scale;
    }
    return x - from;
}

/* The menus' plate: its top right corner notched in steps. */
static void plate(int x, int y, int w, int h, uint32_t c)
{
    static const uint8_t cut[4] = {8, 6, 4, 2};
    for (int j = 0; j < 4; ++j) fill(x, y + j, w - cut[j], 1, c);
    fill(x, y + 4, w, h - 4, c);
}

typedef struct { unsigned track, count, seconds; int pressed; bool repeat, movie; } Shown;
static Shown shown;
static bool any;

static void draw_time(const Shown *n)
{
    char at[16];
    snprintf(at, sizeof at, "%u:%02u", n->seconds / 60 % 10, n->seconds % 60);
    const int w = text(at, 0, 0, 2, 0, false);
    fill(RIGHT - 100, 14, 100, 36, PAGE);
    text(at, RIGHT - w, 14, 2, INK, true);
    mark(14, 36);
}

static void draw_plates(const Shown *n)
{
    static const char *const names[3] = {"PREV", NULL, "NEXT"};
    for (int i = 0; i < 3; ++i) {
        const char *name = names[i] ? names[i] : n->repeat ? "REPEAT" : "RANDOM";
        plate(plates[i].x, PLATE_Y, plates[i].w, PLATE_H, n->pressed == i + 1 ? CREAM : plates[i].color);
        text(name, plates[i].x + 8, PLATE_Y + 10, 1, INK, true);
    }
    mark(PLATE_Y, PLATE_H);
}

static void draw_track(void)
{
    const ShipMusicPanel *p = &ship_music_panel;
    char line[2][sizeof p->title] = {"", ""};
    memcpy(line[0], p->title, sizeof line[0]);
    line[0][sizeof line[0] - 1] = 0;
    /* A long title goes on two lines, broken at the last space that fits. */
    if (text(line[0], 0, 0, 2, 0, false) > RIGHT - LEFT) {
        for (int i = (int)strlen(line[0]) - 1; i > 0; --i) {
            if (p->title[i] != ' ') continue;
            line[0][i] = 0;
            SDL_strlcpy(line[1], p->title + i + 1, sizeof line[1]);
            if (text(line[0], 0, 0, 2, 0, false) <= RIGHT - LEFT) break;
        }
    }
    int y = 60;
    for (int i = 0; i < 2 && line[i][0]; ++i, y += 36) {
        const int scale = text(line[i], 0, 0, 2, 0, false) <= RIGHT - LEFT ? 2 : 1;
        text(line[i], LEFT, y, scale, CREAM, true);
    }
    text(p->artist, LEFT, y + 2, 1, INK, true);
}


/* Touch ------------------------------------------------------------------------------------------------------- */

static int touchscreen(const char *path)
{
    unsigned long abs[(ABS_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {0};
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    struct input_absinfo info;
    if (fd < 0) return -1;
    if (ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs)), abs) < 0 ||
        !(abs[ABS_MT_POSITION_X / (8 * sizeof(long))] & (1UL << (ABS_MT_POSITION_X % (8 * sizeof(long)))))) {
        close(fd);
        return -1;
    }
    if (ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &info) == 0) panel.min_x = info.minimum, panel.max_x = info.maximum;
    if (ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &info) == 0) panel.min_y = info.minimum, panel.max_y = info.maximum;
    return fd;
}

static void touch_open(void)
{
    const char *path = SDL_getenv("SHIP3OUT_TOUCH_DEVICE");
    const char *how = SDL_getenv("SHIP3OUT_TOUCH_ORIENT");
    if (how) {
        panel.swap = SDL_strstr(how, "swap") != NULL;
        panel.flip_x = SDL_strstr(how, "flipx") != NULL;
        panel.flip_y = SDL_strstr(how, "flipy") != NULL;
    }
    if (path) panel.touch_fd = touchscreen(path);
    else {
        DIR *dir = opendir("/dev/input");
        struct dirent *entry;
        char node[300];
        while (dir && panel.touch_fd < 0 && (entry = readdir(dir))) {
            if (SDL_strncmp(entry->d_name, "event", 5)) continue;
            SDL_snprintf(node, sizeof node, "/dev/input/%s", entry->d_name);
            panel.touch_fd = touchscreen(node);
        }
        if (dir) closedir(dir);
    }
    SDL_Log("panel touch screen: %s (x %d-%d, y %d-%d)", panel.touch_fd >= 0 ? "found" : "none", panel.min_x,
            panel.max_x, panel.min_y, panel.max_y);
}

/* The finger's state in page units; a touch counts where it began (as on the 3DS). */
static void touch_poll(void)
{
    struct input_event ev;
    bool began = false;
    if (panel.touch_fd < 0) return;
    while (read(panel.touch_fd, &ev, sizeof ev) == (ssize_t)sizeof ev) {
        if (ev.type == EV_ABS && ev.code == ABS_MT_POSITION_X) panel.x = ev.value;
        else if (ev.type == EV_ABS && ev.code == ABS_MT_POSITION_Y) panel.y = ev.value;
        else if (ev.type == EV_KEY && ev.code == BTN_TOUCH) {
            if (ev.value && !panel.down) began = true;
            panel.down = ev.value;
        } else if (ev.type == EV_SYN && ev.code == SYN_REPORT && began) {
            began = false;
            panel.tapped = 1;
        }
    }
    float fx = (float)(panel.x - panel.min_x) / (float)SDL_max(panel.max_x - panel.min_x, 1);
    float fy = (float)(panel.y - panel.min_y) / (float)SDL_max(panel.max_y - panel.min_y, 1);
    if (panel.swap) { const float t = fx; fx = fy, fy = t; }
    if (panel.flip_x) fx = 1 - fx;
    if (panel.flip_y) fy = 1 - fy;
    const int x = (int)((fx * SW - OX) / SCALE), y = (int)((fy * SH - OY) / SCALE);
    const bool held = panel.down || panel.tapped; /* (a tap begun and ended between two frames still counts) */
    if (!held) pressed = SHIP_PANEL_NONE;
    else if ((!was_held || panel.tapped) && shown.track && !shown.movie && y >= TAP_Y && y < H) {
        pressed = x < plates[1].x - 3 ? SHIP_PANEL_PREV : x < plates[2].x - 3 ? SHIP_PANEL_MODE : SHIP_PANEL_NEXT;
        __atomic_store_n(&ship_music_panel.request, pressed, __ATOMIC_RELEASE);
        SDL_Log("panel tap %d at %d,%d", pressed, x, y);
    }
    panel.tapped = 0;
    was_held = panel.down;
}


/* Screen ------------------------------------------------------------------------------------------------------ */

static SDL_DisplayID display_named(const char *wanted)
{
    SDL_DisplayID chosen = 0;
    int count = 0;
    SDL_DisplayID *displays = SDL_GetDisplays(&count);
    for (int i = 0; displays && i < count; i++) {
        const char *name = SDL_GetDisplayName(displays[i]);
        if (!chosen && name && SDL_strstr(name, wanted)) chosen = displays[i];
    }
    SDL_free(displays);
    return chosen;
}

bool rgds_panel_open(SDL_GPUDevice *device, SDL_Window *main)
{
    const char *wanted = SDL_getenv("SHIP3OUT_PANEL_DISPLAY");
    if (panel.on || !device || !wanted || !*wanted) return false;
    const SDL_DisplayID display = display_named(wanted);
    if (!display) {
        SDL_Log("panel: display %s not found", wanted);
        return false;
    }
    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, "ship3out music");
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X_NUMBER, SDL_WINDOWPOS_CENTERED_DISPLAY(display));
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, SDL_WINDOWPOS_CENTERED_DISPLAY(display));
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, SW);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, SH);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, (Sint64)(SDL_WINDOW_FULLSCREEN | SDL_WINDOW_VULKAN));
    panel.window = SDL_CreateWindowWithProperties(props);
    SDL_DestroyProperties(props);
    if (!panel.window || !SDL_ClaimWindowForGPUDevice(device, panel.window)) {
        SDL_Log("panel: no window: %s", SDL_GetError());
        if (panel.window) SDL_DestroyWindow(panel.window);
        panel.window = NULL;
        return false;
    }
    panel.texture = SDL_CreateGPUTexture(device, &(SDL_GPUTextureCreateInfo){
        .type = SDL_GPU_TEXTURETYPE_2D, .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM,
        .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER, .width = SW, .height = SH, .layer_count_or_depth = 1, .num_levels = 1});
    panel.transfer = SDL_CreateGPUTransferBuffer(device, &(SDL_GPUTransferBufferCreateInfo){
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = SW * SH * 4});
    if (!panel.texture || !panel.transfer) {
        SDL_Log("panel: no texture: %s", SDL_GetError());
        rgds_panel_close();
        return false;
    }
    panel.device = device;
    panel.main = main;
    panel.on = true;
    for (int i = 0; i < SW * SH; ++i) panel.pixels[i] = BLACK;
    panel.dirty_y0 = 0, panel.dirty_y1 = SH;
    /* The new window took the focus; the game's window wants it back (its pad, its pause on focus loss). */
    if (main) SDL_RaiseWindow(main);
    touch_open();
    SDL_Log("panel: on %s, %dx%d", wanted, SW, SH);
    return true;
}

void rgds_panel_close(void)
{
    if (panel.touch_fd >= 0) close(panel.touch_fd);
    panel.touch_fd = -1;
    if (panel.device) {
        SDL_WaitForGPUIdle(panel.device);
        if (panel.texture) SDL_ReleaseGPUTexture(panel.device, panel.texture);
        if (panel.transfer) SDL_ReleaseGPUTransferBuffer(panel.device, panel.transfer);
        if (panel.window) SDL_ReleaseWindowFromGPUDevice(panel.device, panel.window);
    }
    if (panel.window) SDL_DestroyWindow(panel.window);
    panel.window = NULL, panel.texture = NULL, panel.transfer = NULL, panel.device = NULL;
    panel.on = false;
}

bool rgds_panel_event(const SDL_Event *ev)
{
    if (!panel.on) return false;
    /* The touch screen is this panel's: its fingers are not the top picture's. */
    return ev->type == SDL_EVENT_FINGER_DOWN || ev->type == SDL_EVENT_FINGER_UP ||
           ev->type == SDL_EVENT_FINGER_MOTION || ev->type == SDL_EVENT_FINGER_CANCELED;
}

static void page(bool movie)
{
    const ShipMusicPanel *p = &ship_music_panel;
    const unsigned track = movie ? 0 : __atomic_load_n(&p->track, __ATOMIC_ACQUIRE);
    const Shown now = {.track = track, .count = p->count, .seconds = movie || !track ? 0 : p->seconds,
                       .pressed = pressed, .repeat = p->repeat, .movie = movie};
    if (any && now.track == shown.track && now.count == shown.count && now.seconds == shown.seconds &&
        now.pressed == shown.pressed && now.repeat == shown.repeat && now.movie == shown.movie) return;
    const bool whole = !any || now.track != shown.track || now.count != shown.count || now.movie != shown.movie;
    if (whole) {
        for (int i = 0; i < SW * SH; ++i) panel.pixels[i] = movie ? BLACK : PAGE;
        panel.dirty_y0 = 0, panel.dirty_y1 = SH;
        if (now.track) {
            char number[24];
            snprintf(number, sizeof number, "%02u/%02u", now.track, now.count);
            text(number, LEFT, 14, 2, INK, true);
            draw_track();
        }
    }
    if (now.track) {
        if (whole || now.seconds != shown.seconds) draw_time(&now);
        if (whole || now.pressed != shown.pressed || now.repeat != shown.repeat) draw_plates(&now);
    }
    shown = now, any = true;
}

/* Tests: with SHIP3OUT_PANEL_SHOT=<path>, the page is saved as <path>.ppm when the file <path> appears. */
static void shot(void)
{
    static const char *path;
    static bool checked;
    if (!checked) checked = true, path = SDL_getenv("SHIP3OUT_PANEL_SHOT");
    if (!path || access(path, F_OK) != 0) return;
    unlink(path);
    char name[256];
    SDL_snprintf(name, sizeof name, "%s.ppm", path);
    FILE *f = fopen(name, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", SW, SH);
    for (int i = 0; i < SW * SH; ++i) {
        const uint8_t rgb[3] = {(uint8_t)panel.pixels[i], (uint8_t)(panel.pixels[i] >> 8), (uint8_t)(panel.pixels[i] >> 16)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

void rgds_panel_frame(bool movie)
{
    if (!panel.on) return;
    touch_poll();
    if (ship_music_panel.fonts || movie) page(movie);
    shot();
    if (panel.dirty_y1 <= panel.dirty_y0 && !panel.show) return;
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(panel.device);
    if (!cmd) return;
    if (panel.dirty_y1 > panel.dirty_y0) {
        const int y0 = panel.dirty_y0, rows = panel.dirty_y1 - panel.dirty_y0;
        uint8_t *to = SDL_MapGPUTransferBuffer(panel.device, panel.transfer, true);
        if (!to) {
            SDL_CancelGPUCommandBuffer(cmd);
            return;
        }
        memcpy(to, panel.pixels + y0 * SW, (size_t)rows * SW * 4);
        SDL_UnmapGPUTransferBuffer(panel.device, panel.transfer);
        SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
        SDL_UploadToGPUTexture(copy, &(SDL_GPUTextureTransferInfo){.transfer_buffer = panel.transfer, .pixels_per_row = SW},
                               &(SDL_GPUTextureRegion){.texture = panel.texture, .y = (Uint32)y0, .w = SW,
                                                       .h = (Uint32)rows, .d = 1}, true);
        SDL_EndGPUCopyPass(copy);
        panel.dirty_y0 = panel.dirty_y1 = 0;
        panel.show = true;
    }
    /* Never waits: with no screen buffer free now, the picture goes up at a later frame. */
    SDL_GPUTexture *target = NULL;
    Uint32 w = 0, h = 0;
    if (SDL_AcquireGPUSwapchainTexture(cmd, panel.window, &target, &w, &h) && target) {
        SDL_BlitGPUTexture(cmd, &(SDL_GPUBlitInfo){.source = {.texture = panel.texture, .w = SW, .h = SH},
            .destination = {.texture = target, .w = w, .h = h}, .load_op = SDL_GPU_LOADOP_DONT_CARE});
        panel.show = false;
    }
    SDL_SubmitGPUCommandBuffer(cmd);
}

bool rgds_panel_on(void) { return panel.on; }
#endif

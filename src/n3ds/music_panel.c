/* The bottom screen: the music, as one of WipEout 3's menu pages (its font, taken from VRAM, its colours and its
 * notched plates). Tap a plate: the track before, random or repeat, the track after. Drawn by the CPU into the
 * screen's memory, only what changed, so the race's pictures lose nothing to it. */
#include <3ds.h>
#include <stdio.h>
#include <string.h>

#include "n3ds.h"
#include "wipe/music_panel.h"

enum { W = 320, H = 240, LEFT = 16, RIGHT = 304, PLATE_Y = 184, PLATE_H = 36, TAP_Y = 160 };
/* The menus' colours (their grey: 107, 97, 90), each part times 95/107, 97/97 and 101/90: the lower screen shows a
 * colour warmer than the upper one does, and sent the same values the two greys did not match (by eye, on a New
 * 3DS XL). */
#define RGB(r, g, b) ((uint32_t)(r) << 16 | (g) << 8 | (b))
#define PAGE   RGB(95, 97, 101)
#define INK    RGB(14, 16, 18)
#define CREAM  RGB(190, 215, 231)
#define PLATE  RGB(161, 166, 175)
#define PLATE2 RGB(142, 145, 152)

static const struct { int x, w; uint32_t color; } plates[3] = {
    {LEFT, 92, PLATE}, {LEFT + 98, 92, PLATE2}, {LEFT + 196, 92, PLATE},
};

static uint8_t *fb; /* B, G, R; column by column from the bottom */
static int pressed;      /* SHIP_PANEL_* under the finger */
static bool was_held;

static void fill(int x, int y, int w, int h, uint32_t c)
{
    for (int i = x < 0 ? 0 : x; i < x + w && i < W; ++i)
        for (int j = y < 0 ? 0 : y; j < y + h && j < H; ++j) {
            uint8_t *p = fb + (i * H + H - 1 - j) * 3;
            p[0] = (uint8_t)c, p[1] = (uint8_t)(c >> 8), p[2] = (uint8_t)(c >> 16);
        }
}

/* A string in the menus' font, each texel `scale` pixels; returns its width (with draw false, only that). */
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
}

static void draw_plates(const Shown *n)
{
    static const char *const names[3] = {"PREV", NULL, "NEXT"};
    for (int i = 0; i < 3; ++i) {
        const char *name = names[i] ? names[i] : n->repeat ? "REPEAT" : "RANDOM";
        plate(plates[i].x, PLATE_Y, plates[i].w, PLATE_H, n->pressed == i + 1 ? CREAM : plates[i].color);
        text(name, plates[i].x + 8, PLATE_Y + 10, 1, INK, true);
    }
}

static void draw_track(void)
{
    const ShipMusicPanel *p = &ship_music_panel;
    char line[2][sizeof p->title] = {"", ""};
    memcpy(line[0], p->title, sizeof line[0]);
    /* A long title goes on two lines, broken at the last space that fits. */
    if (text(line[0], 0, 0, 2, 0, false) > RIGHT - LEFT) {
        for (int i = (int)strlen(line[0]) - 1; i > 0; --i) {
            if (p->title[i] != ' ') continue;
            line[0][i] = 0;
            memcpy(line[1], p->title + i + 1, strlen(p->title + i + 1) + 1);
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

/* A touch counts where it began. */
void n3ds_panel_touch(bool held, int x, int y)
{
    if (!held) pressed = SHIP_PANEL_NONE;
    else if (!was_held && shown.track && !shown.movie && y >= TAP_Y) {
        pressed = x < plates[1].x - 3 ? SHIP_PANEL_PREV : x < plates[2].x - 3 ? SHIP_PANEL_MODE : SHIP_PANEL_NEXT;
        ship_music_panel.request = pressed;
    }
    was_held = held;
}

void n3ds_panel_init(void)
{
    gfxSetScreenFormat(GFX_BOTTOM, GSP_BGR8_OES);
    gfxSetDoubleBuffering(GFX_BOTTOM, false);
    fb = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
    memset(fb, 0, W * H * 3);
    GSPGPU_FlushDataCache(fb, W * H * 3);
    gfxScreenSwapBuffers(GFX_BOTTOM, false);
}

void n3ds_panel_frame(bool movie)
{
    const ShipMusicPanel *p = &ship_music_panel;
    if (!p->fonts) return;
    const Shown now = {.track = movie ? 0 : p->track, .count = p->count, .seconds = movie || !p->track ? 0 : p->seconds,
                       .pressed = pressed, .repeat = p->repeat, .movie = movie};
    if (any && now.track == shown.track && now.count == shown.count && now.seconds == shown.seconds &&
        now.pressed == shown.pressed && now.repeat == shown.repeat && now.movie == shown.movie) return;
    const bool page = !any || now.track != shown.track || now.count != shown.count || now.movie != shown.movie;
    fb = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
    if (page) {
        fill(0, 0, W, H, movie ? 0 : PAGE);
        if (now.track) {
            char number[24];
            snprintf(number, sizeof number, "%02u/%02u", now.track, now.count);
            text(number, LEFT, 14, 2, INK, true);
            draw_track();
        }
    }
    if (now.track) {
        if (page || now.seconds != shown.seconds) draw_time(&now);
        if (page || now.pressed != shown.pressed || now.repeat != shown.repeat) draw_plates(&now);
    }
    GSPGPU_FlushDataCache(fb, W * H * 3);
    shown = now, any = true;
}

void n3ds_panel_shot(const char *path)
{
    if (!any) return;
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    static uint8_t row[W * 3];
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const uint8_t *p = fb + (x * H + H - 1 - y) * 3;
            row[x * 3] = p[2], row[x * 3 + 1] = p[1], row[x * 3 + 2] = p[0];
        }
        fwrite(row, 1, sizeof row, f);
    }
    fclose(f);
}

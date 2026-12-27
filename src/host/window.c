#define _GNU_SOURCE
#include "platform.h"
#include "profile.h"
#include "window.h"
#include "wipe/log.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif
#ifdef __EMSCRIPTEN__
#include "../web/window.h"
#endif

MenuInk classic_menu, remastered_menu, renderer_label;

/* ---- the window --------------------------------------------------------- */

void window_size(const Config *cfg, int *w, int *h)
{
    *w = 512 * cfg->scale;
    *h = 384 * cfg->scale;
}

void set_fullscreen(SDL_Window *window, Config *cfg, bool fullscreen)
{
#if defined(__SWITCH__) || defined(__ANDROID__)
    (void)window, (void)cfg, (void)fullscreen; /* the window is the screen */
#elif defined(__EMSCRIPTEN__)
    /* Emscripten restyles and resizes the canvas before the browser decides,
     * and keeps it so when the browser refuses (no recent key press or
     * click). The page asks for the screen itself; cfg follows the outcome. */
    (void)window, (void)cfg;
    ship_web_set_fullscreen(fullscreen);
#else
    if (SDL_SetWindowFullscreen(window, fullscreen))
        cfg->fullscreen = fullscreen;
    else
        log_printf(stderr, LOG_WARNING, "fullscreen: %s\n", SDL_GetError());
#endif
}

void apply_window_size(SDL_Window *window, const Config *cfg)
{
#if defined(__SWITCH__) || defined(__ANDROID__)
    (void)window, (void)cfg;
#else
    int w, h;
    window_size(cfg, &w, &h);
    SDL_SetWindowSize(window, w, h);
#endif
}

uint64_t refresh_period(SDL_Window *window)
{
    const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
    if (mode && mode->refresh_rate_numerator > 0 && mode->refresh_rate_denominator > 0)
        return SDL_NS_PER_SECOND * (uint64_t)mode->refresh_rate_denominator / mode->refresh_rate_numerator;
    return (uint64_t)(SDL_NS_PER_SECOND / (mode && mode->refresh_rate > 0 ? (double)mode->refresh_rate : 60));
}

uint64_t r_present_period(RFpsMode mode, uint64_t field_period, uint64_t refresh, bool vsync)
{
    switch (mode) {
    case R_FPS_PAL: return 2 * field_period;
    case R_FPS_60: return SDL_NS_PER_SECOND / 60;
    case R_FPS_120: return SDL_NS_PER_SECOND / 120;
    case R_FPS_144: return SDL_NS_PER_SECOND / 144;
    case R_FPS_240: return SDL_NS_PER_SECOND / 240;
    case R_FPS_UNCAPPED: return 0;
    case R_FPS_30: return vsync && refresh ? 2 * refresh : SDL_NS_PER_SECOND / 30;
    default: return vsync ? 0 : refresh;
    }
}

bool r_menu_picture(const LinkFrame *frame)
{
    return frame->pause_picture ||
           (frame->phase == PHASE_MENU && frame->screen != UINT32_MAX && !frame->loading && !frame->rgb24);
}

int r_grid_width(int width, float horizontal, int texture_limit)
{
    return SDL_clamp((int)SDL_roundf(width / horizontal), 1, texture_limit);
}

int r_raster_limit(int width, int height, int texture_limit)
{
    return SDL_clamp(texture_limit / SDL_max(width, height), 1, R_SCALE_MAX);
}

/* SDL GPU can resolve a tiled raster; GL needs a single renderbuffer. */
int r_box_limit(int grid, int height, int texture_limit, bool tiled)
{
    const int scale = r_raster_limit(grid, height, texture_limit);
    return tiled ? SDL_min(R_SCALE_MAX, 2 * scale) : scale;
}

/* -1 shows every cell side by side, the first machine heard on the left;
 * else that cell alone, with its machine's sound. */
Route route_for(const ViewList *view, int focus, int index)
{
    if (focus < 0) return index == 0 ? ROUTE_LEFT : ROUTE_RIGHT;
    return (int)view->cells[focus].machine == index ? ROUTE_STEREO : ROUTE_MUTE;
}

/* The machine with the least advanced seam other than `self`, so a cell knows
 * whether it is waiting for the others. */
const Machine *slowest_other(const Machine *machines, int count, int self)
{
    const Machine *other = NULL;
    for (int i = 0; i < count; i++) {
        if (i == self) continue;
        if (!other || machines[i].seam < other->seam) other = &machines[i];
    }
    return other;
}

const char *scanout_name(const Machine *machine)
{
    return machine->kind == MACHINE_G ? "l" : machine->name;
}

static const char *cell_name(const ViewList *view, const Machine *machines, int cell)
{
    const ViewCell *v = &view->cells[cell];
    return v->r ? "r" : v->classic ? "c" : scanout_name(&machines[v->machine]);
}

char cell_tag(const ViewList *view, const Machine *machines, int cell)
{
    const char *name = cell_name(view, machines, cell);
    return (char)toupper((unsigned char)name[0]);
}

#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__) && !defined(__SWITCH__)
/* The taskbar and dock icon; Windows also gets it from the .exe resource. */
void set_window_icon(SDL_Window *window)
{
    static const unsigned char png[] = {
#include "../icon/ship3out_png.inc"
    };
    SDL_Surface *icon = SDL_LoadPNG_IO(SDL_IOFromConstMem(png, sizeof png), true);
    if (!icon || !SDL_SetWindowIcon(window, icon))
        log_printf(stderr, LOG_DIFFERENCE, "window icon: %s\n", SDL_GetError());
    SDL_DestroySurface(icon);
}
#endif

void set_window_title(SDL_Window *window, const Machine *machines, const ViewList *view, int focus)
{
    char title[256];
    if (focus >= 0)
        snprintf(title, sizeof title, "ship3out - %s", cell_name(view, machines, focus));
    else {
        int at = snprintf(title, sizeof title, "ship3out");
        for (unsigned c = 0; c < view->cell_count && at > 0 && (size_t)at < sizeof title; c++)
            at += snprintf(title + at, sizeof title - (size_t)at, " - %s", cell_name(view, machines, (int)c));
    }
    SDL_SetWindowTitle(window, title);
}

#ifdef SHIP_TOUCH_PAD
int flex_top(int oh)
{
#ifdef __ANDROID__
    const int top = SDL_GetAtomicInt(&android_flex_top);
    return top > oh / 4 && top < oh ? top : 0;
#else
    (void)oh;
    return 0;
#endif
}

/* Height of the game area, easing between full screen and the flex top half
 * so folding/unfolding slides the picture instead of jumping. A resize snaps. */
float flex_game_height(int oh, bool *moving)
{
    static float height;
    static int last_oh;
    static uint64_t last_ns;
    const uint64_t now = SDL_GetTicksNS();
    const float target = flex_top(oh) ? (float)flex_top(oh) : (float)oh;
    if (oh != last_oh) height = target;
    last_oh = oh;
    const float dt = last_ns ? (float)(now - last_ns) / 1e9f : 0;
    last_ns = now;
    const float k = 1 - SDL_expf(-SDL_min(dt, 0.1f) * 14.0f); /* ~0.3 s to settle */
    height += (target - height) * k;
    if (SDL_fabsf(target - height) < 0.75f) height = target;
    if (moving) *moving = height != target;
    return height;
}
#endif

/* Where a picture goes in a cell, which is the whole cell under ASPECT_OFF. */
SDL_FRect fit(SDL_FRect cell, AspectMode aspect)
{
    if (aspect == ASPECT_OFF) return cell;
    float ratio = aspect == ASPECT_4_3 ? 4.0f / 3.0f : 16.0f / 9.0f;
    float fw = cell.w, fh = cell.w / ratio;
    if (fh > cell.h) { fh = cell.h; fw = cell.h * ratio; }
    return (SDL_FRect){ cell.x + (cell.w - fw) / 2, cell.y + (cell.h - fh) / 2, fw, fh };
}

unsigned r_view_box_limit(SDL_Renderer *renderer, AspectMode aspect, int width, int height, int texture_limit,
                                 bool tiled, SDL_FRect *viewport)
{
    int w, h;
    if (!SDL_GetRenderOutputSize(renderer, &w, &h) || w <= 0 || h <= 0) return 1;
    const SDL_FRect at = fit((SDL_FRect){0, 0, w, h}, aspect);
    if (viewport) *viewport = at;
    const int grid = r_grid_width(width, (4 * at.h) / (3 * at.w), texture_limit);
    return r_box_limit(grid, height, texture_limit, tiled);
}

/* GooseStation's FMV Zoom 16:9: center-crop 24-bit scanout in picture
 * pixels, before the window applies the aspect ratio. */
bool movie_crop(const LinkFrame *frame, AspectMode aspect, SDL_FRect *source)
{
    if (aspect != ASPECT_16_9 || !frame->rgb24) return false;
    const uint32_t height = (frame->width * 9 + 8) / 16;
    if (!height || height >= frame->height) return false;
    *source = (SDL_FRect){ 0, (float)((frame->height - height) / 2),
                         (float)frame->width, (float)height };
    return true;
}

/* Screen positioning translates the finished picture, not the camera or the
 * aspect fit. Clip it to the original fit so it cannot enter another view. */
bool render_picture(SDL_Renderer *renderer, SDL_Texture *picture, const SDL_FRect *source,
                           SDL_FRect destination, SDL_FRect area, const LinkFrame *frame, bool responsive)
{
    if ((!frame->screen_offset[0] && !frame->screen_offset[1]) || !frame->width || !frame->height || frame->rgb24)
        return SDL_RenderTexture(renderer, picture, source, &destination);
    const float width = responsive ? (4 * area.h / 3) : area.w;
    destination.x += SDL_clamp(frame->screen_offset[0], -16, 16) * width / frame->width;
    destination.y += SDL_clamp(frame->screen_offset[1], -16, 16) * area.h / frame->height;
    const SDL_Rect clip = {SDL_ceilf(area.x), SDL_ceilf(area.y), SDL_floorf(area.w), SDL_floorf(area.h)};
    SDL_SetRenderClipRect(renderer, &clip);
    const bool drawn = SDL_RenderTexture(renderer, picture, source, &destination);
    SDL_SetRenderClipRect(renderer, NULL);
    return drawn;
}

/* SDL's renderers have no 24-bit texture: SDL stores RGB24 in the renderer's
 * first format and converts with a generic blit on every upload. Where that
 * is BGRA32, write those same bytes directly. */
static SDL_PixelFormat picture_format(SDL_Renderer *renderer)
{
    const SDL_PixelFormat *formats = SDL_GetPointerProperty(SDL_GetRendererProperties(renderer),
                                                            SDL_PROP_RENDERER_TEXTURE_FORMATS_POINTER, NULL);
    if (!formats || formats[0] != SDL_PIXELFORMAT_BGRA32) return SDL_PIXELFORMAT_RGB24;
    for (const SDL_PixelFormat *f = formats; *f != SDL_PIXELFORMAT_UNKNOWN; ++f)
        if (*f == SDL_PIXELFORMAT_RGB24) return SDL_PIXELFORMAT_RGB24;
    return SDL_PIXELFORMAT_BGRA32;
}

/* Packed RGB rows to BGRA32 rows `pitch` bytes apart. */
static void picture_rows(uint8_t *pixels, int pitch, const uint8_t *rgb, int w, int h)
{
    for (int y = 0; y < h; ++y) {
        const uint8_t *src = rgb + (size_t)y * (size_t)w * 3;
        uint8_t *dst = pixels + (size_t)y * (size_t)pitch;
        int x = 0;
#ifdef __ARM_NEON
        /* Sixteen pixels per step, deinterleaved and reinterleaved. */
        const uint8x16_t opaque = vdupq_n_u8(255);
        for (; x + 16 <= w; x += 16, src += 48, dst += 64) {
            const uint8x16x3_t in = vld3q_u8(src);
            const uint8x16x4_t out = { { in.val[2], in.val[1], in.val[0], opaque } };
            vst4q_u8(dst, out);
        }
#endif
        for (; x < w; ++x, src += 3, dst += 4) {
            dst[0] = src[2];
            dst[1] = src[1];
            dst[2] = src[0];
            dst[3] = 255;
        }
    }
}

static bool upload_picture(SDL_Texture *texture, const uint8_t *rgb, int w, int h)
{
    if (texture->format != SDL_PIXELFORMAT_BGRA32)
        return SDL_UpdateTexture(texture, NULL, rgb, w * 3);
    void *pixels;
    int pitch;
    if (!SDL_LockTexture(texture, NULL, &pixels, &pitch)) return false;
    picture_rows(pixels, pitch, rgb, w, h);
    SDL_UnlockTexture(texture);
    return true;
}

bool draw(SDL_Renderer *renderer, Machine *m, SDL_FRect cell, AspectMode aspect,
                 MenuTouchPicture *touch, bool upload, uint32_t display)
{
    const unsigned scale = m->classic_rgb ? m->classic_rgb->scale : 1;
    const int w = (int)(m->last.width * scale), h = (int)(m->last.height * scale);
    if (!w || !h || !m->rgb) return false;
    if (!m->texture || w != m->tex_w || h != m->tex_h) {
        if (m->texture) SDL_DestroyTexture(m->texture);
        m->texture = SDL_CreateTexture(renderer, picture_format(renderer), SDL_TEXTUREACCESS_STREAMING, w, h);
        if (!m->texture) return false;
        SDL_SetTextureScaleMode(m->texture, SDL_SCALEMODE_NEAREST);
        /* RGB24's default: the picture replaces what is under it. */
        SDL_SetTextureBlendMode(m->texture, SDL_BLENDMODE_NONE);
        m->tex_w = w;
        m->tex_h = h;
        upload = true;
    }
    if (upload) {
        m->tex_display = 0;
        if (!upload_picture(m->texture, m->rgb, w, h)) return false;
        m->tex_display = display;
    }
    SDL_FRect source;
    if (!render_picture(renderer, m->texture, movie_crop(&m->last, aspect, &source) ? &source : NULL,
                        cell, cell, &m->last, false)) return false;
    if (m->kind == MACHINE_G) {
        SDL_FRect layout = cell;
        layout.x += SDL_clamp(m->last.screen_offset[0], -16, 16) * cell.w / m->last.width;
        layout.y += SDL_clamp(m->last.screen_offset[1], -16, 16) * cell.h / m->last.height;
        menu_ink_draw(&classic_menu, renderer, m->texture, cell, layout, &m->last, m->menu);
        if (touch) menu_touch_picture(touch, cell, layout, &m->last, m->menu);
    }
    return true;
}

typedef enum { AT_TOP_LEFT, AT_TOP_RIGHT, AT_BOTTOM } TextAt;

/* SDL's debug font is 8x8 render units, unreadable in a half-window cell
 * unless scaled up for the text and put back afterwards.  Bottom bars stack
 * upwards by row. */
static void text_box(SDL_Renderer *renderer, SDL_FRect cell, TextAt at, int row, const char *text)
{
    const float zoom = 1.5f, glyph = SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE * zoom;
    const float pad = 1.5f * zoom; /* the 3 units of border the 2x text carried */
    float w = at == AT_BOTTOM ? cell.w
                              : (float)SDL_utf8strlen(text) * glyph + 2.0f * pad,
          h = glyph + 2.0f * pad;
    SDL_FRect bar = { at == AT_TOP_RIGHT ? cell.x + cell.w - w : cell.x,
                      at == AT_BOTTOM ? cell.y + cell.h - h * (float)(row + 1) : cell.y, w, h };
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 170);
    SDL_RenderFillRect(renderer, &bar);
    SDL_SetRenderDrawColor(renderer, 255, 220, 80, 255);
    SDL_SetRenderScale(renderer, zoom, zoom);
    SDL_RenderDebugText(renderer, (bar.x + pad) / zoom, (bar.y + pad) / zoom, text);
    SDL_SetRenderScale(renderer, 1.0f, 1.0f);
}

/* Top left: new pictures and measured game physics steps per second.
 * Top right: machine and its frame, counted from the line once reached.
 * Bottom: pause/hold and desync diagnostics. */
void overlay(SDL_Renderer *renderer, SDL_FRect cell, const Machine *m, double fps,
                    char tag, const char *const *lines, int n)
{
    uint64_t now = SDL_GetTicksNS();
    char text[64];
    osd_rate_text(text, sizeof text, fps, m->kind == MACHINE_G ? rate_hz(&m->physics, now) : -1);
    text_box(renderer, cell, AT_TOP_LEFT, 0, text);
    if (m->part == DEMO_RACE)
        snprintf(text, sizeof text, "%c·%u/%u", tag, m->last.frame - m->line_frame, m->last.frame);
    else
        snprintf(text, sizeof text, "%c·%u", tag, m->last.frame);
    text_box(renderer, cell, AT_TOP_RIGHT, 0, text);
    for (int i = 0, row = 0; i < n; i++)
        if (lines[i] && *lines[i]) text_box(renderer, cell, AT_BOTTOM, row++, lines[i]);
}

void cell_note(char *out, size_t n, const Machine *m, const Machine *other, bool paused, bool turbo)
{
    const char *where = NULL;
    if (m->part == DEMO_BOOT) where = "BOOTING";
    else if (other && m->seam > other->seam)
        where = m->part == DEMO_RACE ? "HOLDING AT THE LINE" : "AT THE MENU - WAITING";
    else if (m->part == DEMO_MENU) where = "IN THE MENU";
    const char *parts[] = { paused ? "PAUSED" : NULL, turbo && !paused ? "TURBO" : NULL, where };
    size_t at = 0;
    out[0] = 0;
    for (size_t i = 0; i < sizeof parts / sizeof *parts && at < n; i++)
        if (parts[i] && *parts[i]) at += (size_t)snprintf(out + at, n - at, "%s%s", at ? " - " : "", parts[i]);
}

/* A comparison can render the endpoint before the window needs it. Keep
 * the RGB result and texture upload state separate, including across F7. */
bool render_classic(ClassicCache *cache, Machine *out, const DecodedScene *scene, double blend,
                           bool pal, ColourMode color, unsigned requested, int texture_limit)
{
    const uint32_t w = out->last.width, h = out->last.height;
    if (!w || !h) return false;
    const unsigned limit = texture_limit > 0 ? texture_limit / SDL_max(w, h) : CLASSIC_SCALE_MAX;
    const unsigned scale = SDL_min(requested, limit);
    if (!scale) return false;
    if (scale < requested && (cache->requested != requested || cache->scale != scale))
        log_printf(stderr, LOG_WARNING, "[C] %ux raster limited to %ux by GPU texture size\n", requested, scale);
    if (cache->serial == scene->held && cache->epoch == scene->resource_epoch &&
        cache->motion == scene->motion_version && cache->texture == scene->texture_version &&
        cache->blend == blend && cache->pal == pal && cache->color == color &&
        cache->width == w && cache->height == h && cache->scale == scale) {
        cache->requested = requested;
        out->classic_rgb = cache;
        return true;
    }
    const size_t bytes = (size_t)w * h * 3 * scale * scale;
    if (out->rgb_cap < bytes) {
        uint8_t *rgb = realloc(out->rgb, bytes);
        if (!rgb) return false;
        out->rgb = rgb;
        out->rgb_cap = bytes;
    }
    if (!classic_present_picture(&cache->renderer, scene, blend, pal, color, out->rgb, w, h, scale)) return false;
    *cache = (ClassicCache){.renderer = cache->renderer, .serial = scene->held, .epoch = scene->resource_epoch,
                       .native = cache->native, .native_cap = cache->native_cap,
                       .requested = requested, .scale = scale,
                       .motion = scene->motion_version, .texture = scene->texture_version,
                       .blend = blend, .pal = pal, .color = color, .width = w, .height = h, .dirty = true};
    out->classic_rgb = cache;
    return true;
}

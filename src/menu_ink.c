#include "menu_ink.h"
#include "shot_png.h"
#include <stddef.h>
#include <string.h>

/* Keep the coverage samples from the 1x presentation, even when the window
 * or R's scene raster grows. The texture is enlarged with nearest sampling. */
enum { MENU_INK_W = 512, MENU_INK_H = 384 };

void menu_ink_clear(MenuInk *ink)
{
    SDL_DestroyTexture(ink->texture);
    ink->texture = NULL;
    ink->picture = NULL;
}

static bool contains(const LinkMenuShape *shape, float u, float v)
{
    /* The outline is the half-coverage contour between adjacent texel centres.
     * Sample the inside/outside of that contour, not the interpolated grey. */
    const int x = (int)SDL_floorf(u), y = (int)SDL_floorf(v);
    const float a = u - x, b = v - y;
    const uint32_t top = y >= 0 && y < LINK_MENU_ROWS ? shape->row[y] : 0;
    const uint32_t bottom = y + 1 >= 0 && y + 1 < LINK_MENU_ROWS ? shape->row[y + 1] : 0;
    const uint32_t left = x >= 0 && x < shape->width ? 1u << x : 0;
    const uint32_t right = x + 1 >= 0 && x + 1 < shape->width ? 1u << (x + 1) : 0;
    const unsigned corners = (top & left ? 1 : 0) | (top & right ? 2 : 0) |
                             (bottom & left ? 4 : 0) | (bottom & right ? 8 : 0);
    /* Connect diagonally adjacent ink at saddles so thin strokes stay joined. */
    switch (corners) {
    case 0: return false;
    case 1: return a + b <= .5f;
    case 2: return b - a <= -.5f;
    case 3: return b <= .5f;
    case 4: return a - b <= -.5f;
    case 5: return a <= .5f;
    case 6: return a + b >= .5f && a + b <= 1.5f;
    case 7: return a + b <= 1.5f;
    case 8: return a + b >= 1.5f;
    case 9: return a - b <= .5f && b - a <= .5f;
    case 10: return a >= .5f;
    case 11: return a - b >= -.5f;
    case 12: return b >= .5f;
    case 13: return b - a >= -.5f;
    case 14: return a + b >= .5f;
    default: return true;
    }
}

/* Map an offset into a glyph, in ink pixels, to shape texels whose edges sit on
 * whole pixels. With a texel 1.25 pixels wide, a straight 1-texel stroke would
 * otherwise straddle pixels and read as grey instead of the ink colour. */
static float texel(float offset, float size)
{
    if (size < 1) return offset / size;
    int c = (int)SDL_floorf(offset / size);
    float start = SDL_roundf(c * size), end = SDL_roundf((c + 1) * size);
    if (offset < start) end = start, start = SDL_roundf(--c * size);
    else if (offset >= end) start = end, end = SDL_roundf(++c * size + size);
    return c + (offset - start) / (end - start);
}

static void rasterize(uint8_t *pixels, int pitch, int w, int h, const MenuInk *ink,
                      const LinkMenu *menu, unsigned count, float sx, float sy)
{
    enum { SAMPLES = 4 };
    for (int y = 0; y < h; ++y) memset(pixels + (size_t)y * pitch, 0, (size_t)w * 4);
    for (unsigned i = 0; i < count; ++i) {
        const LinkMenuGlyph *g = &menu->glyphs[i];
        const LinkMenuShape *shape = &menu->shapes[g->shape];
        /* Start each glyph on a whole ink pixel, like its texel edges. */
        const float left = SDL_floorf(g->x * sx) - ink->ink.x, top = SDL_floorf(g->y * sy) - ink->ink.y;
        const float gw = g->w * sx, gh = g->h * sy;
        const float tw = gw / shape->width, th = gh / LINK_MENU_ROWS;
        const int x0 = SDL_max(0, (int)SDL_floorf(left)), x1 = SDL_min(w, (int)SDL_ceilf(left + gw));
        const int y0 = SDL_max(0, (int)SDL_floorf(top)), y1 = SDL_min(h, (int)SDL_ceilf(top + gh));
        for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) {
            unsigned coverage = 0;
            for (int j = 0; j < SAMPLES; ++j) for (int k = 0; k < SAMPLES; ++k) {
                const float u = texel(x + (k + .5f) / SAMPLES - left, tw) - .5f;
                const float v = texel(y + (j + .5f) / SAMPLES - top, th) - .5f;
                coverage += contains(shape, u, v);
            }
            if (!coverage) continue;
            uint8_t *p = pixels + (size_t)y * pitch + (size_t)x * 4;
            static const uint8_t colors[LINK_MENU_STYLES][3] = {
                [LINK_MENU_NORMAL] = {239, 237, 224},
                [LINK_MENU_SELECTED] = {255, 180, 32},
                [LINK_MENU_MUTED] = {157, 155, 147},
                [LINK_MENU_FRONT_NORMAL] = {16, 16, 16},
                [LINK_MENU_FRONT_SELECTED] = {214, 214, 206},
                [LINK_MENU_FRONT_MUTED] = {66, 58, 49},
            };
            memcpy(p, colors[g->style], 3);
            p[3] = (coverage * 255 + SAMPLES * SAMPLES / 2) / (SAMPLES * SAMPLES);
        }
    }
}

void menu_ink_renderer_label(MenuInk *ink, SDL_Renderer *renderer, SDL_FRect area,
                             bool remastered, bool pending, Uint8 alpha)
{
    LinkMenu *menu = &ink->cached;
    const char *name = remastered ? "REMASTERED" : "CLASSIC";
    /* Intro movies precede the game's font upload. Use a single mode initial
     * until the window receives the menu alphabet. */
    if (!menu->shapes[0].width) {
        const unsigned initial = *name - 'A';
        menu->shapes[initial] = remastered
            ? (LinkMenuShape){.width = 7, .row = {31,63,99,99,99,99,63,31,27,51,51,99,99,99}}
            : (LinkMenuShape){.width = 7, .row = {62,127,99,3,3,3,3,3,3,3,3,99,127,62}};
        name = remastered ? "R" : "C";
    }
    if (!ink->texture || menu->glyphs[0].shape != *name - 'A') {
        unsigned count = 0, width = 0;
        for (; *name; ++name) {
            const unsigned code = *name - 'A', advance = menu->shapes[code].width * 2;
            menu->glyphs[count++] = (LinkMenuGlyph){width, 0, advance - 1, LINK_MENU_ROWS, code, LINK_MENU_NORMAL};
            width += advance;
        }
        menu_ink_clear(ink);
        ink->ink = (SDL_FRect){0, 0, width, LINK_MENU_ROWS};
        ink->texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, width, LINK_MENU_ROWS);
        if (!ink->texture) return;
        uint8_t *pixels;
        int pitch;
        if (!SDL_LockTexture(ink->texture, NULL, (void **)&pixels, &pitch)) {
            menu_ink_clear(ink);
            return;
        }
        rasterize(pixels, pitch, width, LINK_MENU_ROWS, ink, menu, count, 1, 1);
        SDL_UnlockTexture(ink->texture);
        SDL_SetTextureBlendMode(ink->texture, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(ink->texture, SDL_SCALEMODE_NEAREST);
    }
    const float scale = SDL_max(1, SDL_roundf(area.h / 540));
    const float width = ink->ink.w * scale;
    const SDL_FRect label = {area.x + area.w - width - 8 * scale, area.y + 5 * scale, width, LINK_MENU_ROWS * scale};
    const float inset = (pending ? 24 : 8) * scale;
    const SDL_FRect bar = {label.x - inset, area.y, width + inset + 8 * scale, 24 * scale};
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 16, 16, 16, alpha * 4 / 5);
    SDL_RenderFillRect(renderer, &bar);
    if (pending) {
        const SDL_FColor amber = {1, 180 / 255.f, 32 / 255.f, alpha / 255.f};
        const SDL_Vertex arrow[] = {
            {{bar.x + 8 * scale, bar.y + 6 * scale}, amber, {0, 0}},
            {{bar.x + 16 * scale, bar.y + 12 * scale}, amber, {0, 0}},
            {{bar.x + 8 * scale, bar.y + 18 * scale}, amber, {0, 0}},
        };
        SDL_RenderGeometry(renderer, NULL, arrow, 3, NULL, 0);
    }
    SDL_SetTextureAlphaMod(ink->texture, alpha);
    SDL_RenderTexture(renderer, ink->texture, NULL, &label);
}

static void composite(const MenuInk *ink, SDL_Renderer *renderer, float ox, float oy)
{
    const float sx = ink->layout.w / MENU_INK_W, sy = ink->layout.h / MENU_INK_H;
    SDL_FRect at = {ink->layout.x + ink->ink.x * sx - ox, ink->layout.y + ink->ink.y * sy - oy,
                    ink->ink.w * sx, ink->ink.h * sy};
    SDL_RenderTexture(renderer, ink->texture, NULL, &at);
}

void menu_ink_draw(MenuInk *ink, SDL_Renderer *renderer, SDL_Texture *picture, SDL_FRect area, SDL_FRect layout,
                   const LinkFrame *frame, const LinkMenu *menu)
{
    ink->picture = NULL;
    if (!frame->menu_glyphs || !frame->width || !frame->height || layout.w < 1 || layout.h < 1) return;
    const unsigned count = frame->menu_glyphs;
    const size_t bytes = sizeof menu->shapes + count * sizeof(LinkMenuGlyph);
    if (!ink->texture || ink->count != count ||
        ink->source_w != (int)frame->width || ink->source_h != (int)frame->height ||
        memcmp(ink->cached.shapes, menu->shapes, bytes)) {
        const float sx = (float)MENU_INK_W / frame->width, sy = (float)MENU_INK_H / frame->height;
        unsigned x0 = frame->width, y0 = frame->height, x1 = 0, y1 = 0;
        for (unsigned i = 0; i < count; ++i) {
            const LinkMenuGlyph *g = &menu->glyphs[i];
            x0 = SDL_min(x0, g->x); y0 = SDL_min(y0, g->y);
            x1 = SDL_max(x1, (unsigned)g->x + g->w); y1 = SDL_max(y1, (unsigned)g->y + g->h);
        }
        const int x = (int)SDL_floorf(x0 * sx), y = (int)SDL_floorf(y0 * sy);
        const int w = (int)SDL_ceilf(x1 * sx) - x, h = (int)SDL_ceilf(y1 * sy) - y;
        if (!ink->texture || ink->ink.w != w || ink->ink.h != h) {
            SDL_DestroyTexture(ink->texture);
            ink->texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, w, h);
            if (!ink->texture) return;
            SDL_SetTextureBlendMode(ink->texture, SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(ink->texture, SDL_SCALEMODE_NEAREST);
        }
        uint8_t *pixels;
        int pitch;
        ink->ink = (SDL_FRect){x, y, w, h};
        if (!SDL_LockTexture(ink->texture, NULL, (void **)&pixels, &pitch)) {
            ink->count = 0;
            return;
        }
        rasterize(pixels, pitch, w, h, ink, menu, count, sx, sy);
        SDL_UnlockTexture(ink->texture);
        memcpy(ink->cached.shapes, menu->shapes, bytes);
        ink->count = count;
        ink->source_w = (int)frame->width;
        ink->source_h = (int)frame->height;
    }
    ink->picture = picture;
    ink->frame = frame->frame;
    ink->area = area;
    ink->layout = layout;
    const SDL_Rect clip = { SDL_ceilf(area.x), SDL_ceilf(area.y), (int)area.w, (int)area.h };
    SDL_SetRenderClipRect(renderer, &clip);
    composite(ink, renderer, 0, 0);
    SDL_SetRenderClipRect(renderer, NULL);
}

bool menu_ink_shot(const MenuInk *ink, const char *path, uint32_t frame)
{
    if (!ink->picture || ink->frame != frame) return false;
    SDL_Renderer *renderer = SDL_GetRendererFromTexture(ink->picture);
    const int w = (int)ink->area.w, h = (int)ink->area.h;
    SDL_Texture *target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, w, h);
    if (!target) return false;
    SDL_Texture *previous = SDL_GetRenderTarget(renderer);
    SDL_Surface *surface = NULL;
    if (SDL_SetRenderTarget(renderer, target)) {
        const SDL_FRect dst = {0, 0, w, h};
        if (SDL_RenderTexture(renderer, ink->picture, NULL, &dst)) {
            composite(ink, renderer, ink->area.x, ink->area.y);
            surface = SDL_RenderReadPixels(renderer, NULL);
        }
        SDL_SetRenderTarget(renderer, previous);
    }
    SDL_DestroyTexture(target);
    if (!surface) return false;
    SDL_Surface *rgba = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(surface);
    if (!rgba) return false;
    /* SDL may pad surface rows; the PNG input is packed. */
    if (rgba->pitch != w * 4) {
        for (int y = 1; y < h; ++y)
            memmove((uint8_t *)rgba->pixels + (size_t)y * w * 4,
                    (uint8_t *)rgba->pixels + (size_t)y * rgba->pitch, (size_t)w * 4);
    }
    const bool ok = ship_shot_png(path, w, h, 4, rgba->pixels);
    SDL_DestroySurface(rgba);
    return ok;
}

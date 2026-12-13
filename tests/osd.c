#include "osd.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

int main(void)
{
    const OsdMode cycle[] = {OSD_OFF, OSD_FPS, OSD_GRAPH, OSD_FULL};
    const unsigned count = SDL_arraysize(cycle);
    for (unsigned i = 0; i < count; ++i) {
        assert(osd_cycle(cycle[i], 1) == cycle[(i + 1) % count]);
        assert(osd_cycle(cycle[i], -1) == cycle[(i + count - 1) % count]);
    }
    assert(osd_cycle(OSD_CURRENT, 1) == OSD_FPS);
    assert(osd_cycle(OSD_CURRENT, -1) == OSD_OFF);

    Osd osd = {0};
    const uint64_t start = 1000000000;
    osd_add(&osd, 0, 900000000); /* startup before the first completed frame */
    osd_present(&osd, start);
    assert(osd.count == 0 && osd.fps == 0);
    for (unsigned i = 1; i <= 16; ++i) {
        /* Several simulation turns and a presentation share one denominator. */
        osd_add(&osd, 0, 1000000);
        osd_add(&osd, 0, 2000000);
        if (i % 4 == 0) osd_sample(&osd, 2, 1500000);
        osd_add(&osd, 1, 500000);
        osd_present(&osd, start + i * 16666667ull);
    }
    assert(fabs(osd.ms[0] - 3) < 1e-6);
    assert(fabs(osd.ms[2] - 1.5) < 1e-6); /* delayed GPU samples have their own denominator */
    assert(fabs(osd.ms[1] - 0.5) < 1e-6);
    assert(fabs(osd.fps - 60) < 1e-4);
    assert(fabs(osd.frame_ms - 16.666667) < 1e-6);
    assert(osd_interval(&osd, 0) == 16666667);

    osd = (Osd){0};
    uint64_t now = start;
    osd_present(&osd, now);
    for (unsigned i = 1; i <= OSD_HISTORY + 17; ++i) {
        now += i * 1000000ull;
        osd_present(&osd, now);
    }
    assert(osd.count == OSD_HISTORY);
    assert(osd_interval(&osd, 0) == 18000000);
    assert(osd_interval(&osd, OSD_HISTORY - 1) == (OSD_HISTORY + 17) * 1000000ull);
    assert(osd_interval(&osd, OSD_HISTORY) == 0);
    /* An intentional stall remains visible, not silently clipped out. */
    now += 2000000000;
    osd_present(&osd, now);
    assert(osd_interval(&osd, osd.count - 1) == 2000000000);
    assert(osd.peak_ms == 2000);

    assert(SDL_Init(0));
    SDL_Surface *surface = SDL_CreateSurface(960, 720, SDL_PIXELFORMAT_RGBA32);
    SDL_FillSurfaceRect(surface, NULL, 0);
    SDL_Renderer *renderer = SDL_CreateSoftwareRenderer(surface);
    assert(renderer);
    SDL_SetRenderScale(renderer, 1.25f, 1.25f);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
    SDL_SetRenderDrawColor(renderer, 23, 45, 67, 89);
    const OsdRow rows[] = {{"CPU host", 3.25, OSD_CPU, true}, {"Input / events", 0.1, OSD_CPU, false}};
    const OsdInfo info = {.tag = "MR", .fps = 399.9, .fields = 800, .physics_hz = 400, .budget_ms = 16.667,
                         .rows = rows, .row_count = SDL_arraysize(rows), .vsync = true,
                         .detail = "Resolution Auto  Box 1x\n1018x512 -> 509x256\nTiles 1  Passes 5  Depth 1"};
    for (OsdMode draw = OSD_CURRENT; draw < OSD_MODES; ++draw) {
        osd_draw(renderer, (SDL_FRect){0, 0, 960, 720}, draw, &osd, &info);
        float x, y;
        SDL_GetRenderScale(renderer, &x, &y);
        SDL_BlendMode blend;
        SDL_GetRenderDrawBlendMode(renderer, &blend);
        SDL_Color color;
        SDL_GetRenderDrawColor(renderer, &color.r, &color.g, &color.b, &color.a);
        assert(x == 1.25f && y == 1.25f && blend == SDL_BLENDMODE_ADD);
        assert(color.r == 23 && color.g == 45 && color.b == 67 && color.a == 89);
    }
    SDL_RenderPresent(renderer);
    /* Multiline work counters must stay inside the painted panel. */
    const uint32_t *pixels = surface->pixels;
    const int stride = surface->pitch / (int)sizeof *pixels;
    int right = surface->w;
    while (right && !pixels[10 * stride + right - 1]) --right;
    assert(right > 0);
    for (int y = 0; y < surface->h; ++y)
        for (int x = right; x < surface->w; ++x) assert(!pixels[y * stride + x]);
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
    SDL_Quit();
    puts("OSD: four-mode cycle, timing, ring wrap, stalls, renderer state and footer containment pass");
    return 0;
}

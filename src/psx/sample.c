#include "psx.h"
#include "game_state.h"
#include "frame_internal.h"
#include "transform_object.h"
#include "ship_abort.h"
#include <string.h>

/* Only the first picture visits the game. Additional pictures retain
 * the PAL layers and replace the world and moving objects beneath them. */
enum { BUCKETS = 1074 };
static struct {
    unsigned phase;
    int index;
    MATRIX previous, basis;
    ShipCameraBinding binding;
    unsigned weight;
    ShipWorldView world;
    uint32_t seen[(INT16_MAX + 1) / 32];
    ShipOrderingTag base[BUCKETS], early[BUCKETS], late[BUCKETS];
#ifdef SHIP_PSX_DYNAMIC
    ShipOrderingTag seed[BUCKETS];
#endif
    PsxPacketPage *endpoint;
} sample __attribute__((section(".bss.psx_low.sample")));

void psx_reset_samples(void)
{
    sample.phase = 0;
    sample.index = -1;
    psx_deferred = 0;
}

void psx_begin_samples(void)
{
    psx_reset_samples();
    /* The next PAL tick can start before endpoint DMA retires. Keep its
     * page independent, in the loading window released after course setup. */
    if (!race_split_screen) {
        sample.endpoint = ship_heap_alloc_front(ship_temp_heap, sizeof *sample.endpoint);
        if (!sample.endpoint) abort();
    }
}

/* The second picture precedes the next world visit, so both can use
 * the same ordered selection. Freeze triangle membership as well: the
 * second pass must neither read nor update the gameplay visibility tags. */
static void retain_world(ShipGameRenderer *render, const ShipWorldView *world)
{
    sample.world = *world;
    sample.world.eye = NULL;
    size_t count = render->circuit->object_count;
    if (count > INT16_MAX + 1u) count = INT16_MAX + 1u;
    memset(sample.seen, 0, ((count + 31) / 32) * sizeof *sample.seen);
    for (size_t i = 0; i < world->object_count; ++i) {
        const unsigned id = world->objects[i].index;
        sample.seen[id / 32] |= 1u << (id % 32);
    }
    sample.world.seen = sample.seen;
}

#ifdef SHIP_PSX_DYNAMIC
/* The controller clock owns whole fields, counter 1 only the fraction
 * since the last VBlank. A 16-bit subtraction survives counter wrap.
 * Sample one simulation interval behind, never extrapolate a late tick. */
static unsigned remaining_weight(ShipFrame *frame)
{
    ship_frame_enter(frame);
    const uint32_t elapsed = (uint32_t)game.poll.clock - psx_tick_ms;
    const uint16_t lines = (uint16_t)GetRCnt(RCntCNT1) - frame->flip_line;
    ship_frame_leave(frame);
    if (elapsed >= 40) return 0;
    const unsigned remaining = elapsed ? 2048 : 4096;
    if (frame->period) return remaining;
    enum { per_line = ((2048u << 16) + 157) / 314 };
    const unsigned fraction = (lines * per_line + 32768u) >> 16;
    return fraction < remaining ? remaining - fraction : 0;
}
#endif

static ViewCamera *sample_camera(const ShipCameraFrame *frame, unsigned phase)
{
    const MATRIX *eye = &frame->local, *basis = &frame->basis;
    ViewCamera *view = ship_camera_bind(&sample.binding, frame, &game.race.circuit.circuit);
    /* Do not sweep through a camera cut or a teleport. */
    bool blend = phase != 0;
    for (unsigned i = 0; i < 3; ++i)
        if ((uint32_t)eye->t[i] - (uint32_t)sample.previous.t[i] + 8192 >= 16384) blend = false;
    if (blend) {
        MATRIX *mixed = view->object->rotation;
        for (unsigned i = 0; i < 3; ++i) {
            for (unsigned j = 0; j < 3; ++j) {
                const int old = sample.basis.m[i][j], now = basis->m[i][j];
                if ((unsigned)(old - now + 2048) > 4096) blend = false;
                mixed->m[i][j] = psx_blend(old, now, phase);
            }
        }
        if (blend) {
            view->object->x = psx_blend(sample.previous.t[0], eye->t[0], phase);
            view->object->y = psx_blend(sample.previous.t[1], eye->t[1], phase);
            view->object->z = psx_blend(sample.previous.t[2], eye->t[2], phase);
        } else *mixed = *basis;
    }
    sample.weight = blend ? phase : 0;
    return view;
}

static void remember_camera(const ShipCameraFrame *frame)
{
    sample.previous = frame->local;
    sample.basis = frame->basis;
}

void psx_sample_world(ShipGame *source, int index, ShipWorldView *world, bool running)
{
    ShipGameRenderer *render = &source->host->game_renderer;
    const ShipCameraFrame *frame = &source->race.visual->published[0];
#ifdef SHIP_PSX_DYNAMIC
    unsigned phase = running && sample.phase ? remaining_weight(&source->host->frame) : 0;
    sample.phase = running;
#else
    unsigned phase = running ? sample.phase : 0;
    sample.phase = sample.phase == 5 ? 1 : sample.phase + 1;
#endif
    world->eye = sample_camera(frame, phase)->object;
    psx_deferred = psx_layers & PSX_ALL;
#ifdef SHIP_PSX_DYNAMIC
    const bool pair = sample.weight != 0;
#else
    const bool pair = phase == 5 && sample.weight;
#endif
    if (pair) {
        /* Both sets of world chains end at the same original OT links. */
        memcpy(sample.late, render->renderer->ot, sizeof sample.late);
        sample.index = index;
        retain_world(render, world);
    }
    ship_game_render_world.draw(render, world);
    if (pair) memcpy(sample.early, render->renderer->ot, sizeof sample.early);
    else remember_camera(frame);
}

/* Retain the later layer (HUD, sky, particles) at its original depth. */
static void replace_world(ShipOrderingTag *ot, const ShipOrderingTag *heads,
                          const ShipOrderingTag *from, const ShipOrderingTag *to)
{
    for (unsigned i = 0; i < BUCKETS; ++i) {
        /* Restore the endpoint's dynamic head while visiting this bucket.
         * No second walk over the 4 KiB table after DMA retires. */
        ot[i] = heads[i];
        if (from[i].tag == to[i].tag) continue;
        ShipOrderingTag *tail = &ot[i];
        while (tail->tag != from[i].tag) tail = nextPrim(tail);
        tail->tag = to[i].tag;
    }
}

void psx_finish_sample(void)
{
    /* The endpoint prepends to private heads. Shared packets below
     * them are read-only until the first DMA releases the buffer. */
    if (sample.index >= 0) memcpy(sample.base, game.host->renderer.ot, sizeof sample.base);
    psx_draw_motion(&sample.binding.camera, sample.weight, false);
    if (sample.index < 0) psx_deferred = 0;
}

static void claim_page(ShipFrame *frame, ShipFrameBuffer *buffer)
{
    /* Never edit a link still owned by DMA. In VSync mode only the
     * interrupt is allowed to retire the display barrier. */
    for (;;) {
        ship_frame_enter(frame);
        if (!frame->period) ship_frame_try_flip(frame);
        if (!buffer->claimed) break;
        ship_frame_leave(frame);
    }
    buffer->claimed = 1;
    ship_frame_leave(frame);
}

static void draw_extra(int index, unsigned weight, bool reuse)
{
    ShipGameHost *host = game.host;
    ShipFrame *frame = &host->frame;
    ShipFrameBuffer *buffer = &frame->buffers[frame->index];
    /* The first extra page can overlap the driving DMA. Subsequent
     * samples have to reclaim that same page before writing packets. */
    if (reuse) claim_page(frame, buffer);
    ShipGameRenderer *render = &host->game_renderer;
    ShipRenderer extra = host->renderer;
    extra.ot = sample.late;
    extra.packets = sample.endpoint->packets;
    extra.quads = sample.endpoint->quads;
    extra.split = sample.endpoint->triangles;
    const ShipCameraFrame *camera = &game.race.visual->published[0];
    ViewCamera *view = sample_camera(camera, weight);
    sample.world.eye = view->object;
    SetGeomOffset(camera->geometry[0], camera->geometry[1]);
    render->renderer = &extra;
    ship_game_render_world.draw(render, &sample.world);
#ifdef SHIP_PSX_DYNAMIC
    if (!reuse) claim_page(frame, buffer);
    /* Splice the new world under retained HUD/effect chains. Save these
     * heads before prepending the new moving layers: none of the latter
     * may survive reuse of the packet page. */
    if (!psx_deferred && !reuse) {
        /* A world-only profile bypasses psx_finish_sample. */
        memcpy(sample.base, buffer->ot, sizeof sample.base);
        sample.base[BUCKETS - 1].tag = getaddr(&frame->masks[frame->index]);
    }
    replace_world(buffer->ot, sample.base, sample.early, sample.late);
    memcpy(sample.base, buffer->ot, sizeof sample.base);
    memcpy(sample.early, sample.late, sizeof sample.early);
    extra.ot = buffer->ot;
    if (psx_deferred) psx_draw_motion(view, weight, true);
#else
    if (psx_deferred) {
        extra.ot = sample.base;
        psx_draw_motion(view, 0, true);
    }
    claim_page(frame, buffer);
    ShipOrderingTag *target = buffer->ot;
    /* Drop the previous draw environment and mask. Each bucket now has
     * zero or more dynamic packets followed by its recorded world head. */
    if (!psx_deferred) target[BUCKETS - 1].tag = getaddr(&frame->masks[frame->index]);
    replace_world(target, psx_deferred ? sample.base : target, sample.early, sample.late);
#endif
    render->renderer = &host->renderer;
    ShipOrderingTag *ot = buffer->ot;
    const unsigned page = host->presentation.page;
    DR_ENV *old = &host->display.overlay[page ^ 1].dr_env;
    DR_ENV *next = &host->display.overlay[page].dr_env;
    ShipOrderingTag *link = ot;
    while (!isendprim(link) && nextPrim(link) != old) link = nextPrim(link);
    if (!isendprim(link)) {
        setaddr(next, getaddr(old));
        setaddr(link, next);
    }
    ship_frame_draw(&host->presentation, index);
    ship_frame_flip(&host->presentation, &host->resources.loading, true);
}

void psx_present_sample(void)
{
    if (sample.index < 0) return;
    const int index = sample.index;
    sample.index = -1;
#ifdef SHIP_PSX_DYNAMIC
    ShipFrame *frame = &game.host->frame;
    bool reuse = false;
    for (;;) {
        unsigned weight = remaining_weight(frame);
        if (!weight) break;
        /* The next queued VSync page is at least one field later. */
        if (frame->period && sample.weight == 4096) weight = 2048;
        if (weight >= sample.weight) break;
        if (reuse) memcpy(sample.late, sample.seed, sizeof sample.late);
        else memcpy(sample.seed, sample.late, sizeof sample.seed);
        draw_extra(index, weight, reuse);
        reuse = true;
    }
#else
    draw_extra(index, 0, false);
#endif
    remember_camera(&game.race.visual->published[0]);
    psx_deferred = 0;
}

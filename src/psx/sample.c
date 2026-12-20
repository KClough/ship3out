#include "psx.h"
#include "game_state.h"
#include "frame_internal.h"
#include "transform_object.h"
#include "ship_abort.h"
#include <string.h>

/* Five PAL intervals contain six display samples. Only the last interval
 * needs two worlds. Each layer is either sampled with the world or
 * retained above it; gameplay and HUD updates run once per PAL tick. */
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
    uint8_t *packets;
    POLY_FT4 quads[750];
    POLY_FT3 triangles[190];
} sample __attribute__((section(".bss.psx_low")));

void psx_reset_samples(void)
{
    sample.phase = 0;
    sample.index = -1;
    psx_deferred = 0;
}

void psx_begin_samples(void)
{
    psx_reset_samples();
    /* Reuse the load window's end of the arena. Split play already
     * reserves a third page and never submits an interpolated view. */
    if (!race_split_screen) {
        sample.packets = ship_heap_alloc_front(ship_temp_heap, SHIP_FRAME_PACKET_BYTES);
        if (!sample.packets) abort();
    }
}

static int32_t interpolate(int32_t previous, int32_t current, int phase)
{
    return current + (previous - current) * phase / 6;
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

void psx_sample_world(ShipGame *source, int index, ShipWorldView *world, bool running)
{
    ShipGameRace *race = &source->race;
    ShipGameRenderer *render = &source->host->game_renderer;
    const ShipCameraFrame *frame = &race->visual->published[0];
    const MATRIX *eye = &frame->local, *basis = &frame->basis;
    const int phase = sample.phase;
    ViewCamera *view = ship_camera_bind(&sample.binding, frame, &race->circuit.circuit);
    /* Do not sweep through a camera cut or a teleport. */
    bool blend = phase && running;
    for (unsigned i = 0; i < 3; ++i)
        if ((uint32_t)eye->t[i] - (uint32_t)sample.previous.t[i] + 8192 >= 16384) blend = false;
    if (blend) {
        MATRIX *mixed = view->object->rotation;
        for (unsigned i = 0; i < 3; ++i) {
            for (unsigned j = 0; j < 3; ++j) {
                const int old = sample.basis.m[i][j], now = basis->m[i][j];
                if ((unsigned)(old - now + 2048) > 4096) blend = false;
                mixed->m[i][j] = interpolate(old, now, phase);
            }
        }
        if (blend) {
            view->object->x = interpolate(sample.previous.t[0], eye->t[0], phase);
            view->object->y = interpolate(sample.previous.t[1], eye->t[1], phase);
            view->object->z = interpolate(sample.previous.t[2], eye->t[2], phase);
        } else *mixed = *basis;
    }
    sample.previous = *eye;
    sample.basis = *basis;
    sample.phase = phase == 5 ? 1 : phase + 1;
    psx_deferred = psx_layers & PSX_ALL;
    sample.weight = blend ? phase : 0;
    world->eye = view->object;
    const bool pair = phase == 5 && blend;
    if (pair) {
        /* Both sets of world chains end at the same original OT links. */
        memcpy(sample.late, render->renderer->ot, sizeof sample.late);
        sample.index = index;
        retain_world(render, world);
    }
    ship_game_render_world.draw(render, world);
    if (pair) memcpy(sample.early, render->renderer->ot, sizeof sample.early);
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

void psx_present_sample(void)
{
    if (sample.index < 0) return;
    const int index = sample.index;
    sample.index = -1;
    ShipGameHost *host = game.host;
    ShipFrame *frame = &host->frame;
    ShipFrameBuffer *buffer = &frame->buffers[frame->index];
    /* Build the endpoint while the GPU consumes the first picture. Only
     * the driving pass may stamp circuit objects. No second sim visit. */
    ShipGameRenderer *render = &host->game_renderer;
    ShipRenderer extra = host->renderer;
    extra.ot = sample.late;
    extra.packets = sample.packets;
    extra.quads = sample.quads;
    extra.split = sample.triangles;
    const ShipCameraFrame *camera = &game.race.visual->published[0];
    ViewCamera *view = ship_camera_bind(&sample.binding, camera, &game.race.circuit.circuit);
    sample.world.eye = view->object;
    SetGeomOffset(camera->geometry[0], camera->geometry[1]);
    render->renderer = &extra;
    ship_game_render_world.draw(render, &sample.world);
    if (psx_deferred) {
        extra.ot = sample.base;
        psx_draw_motion(view, 0, true);
    }
    render->renderer = &host->renderer;

    /* The first DMA owns every link until its completion callback. */
    for (;;) {
        ship_frame_enter(frame);
        ship_frame_try_flip(frame);
        if (!buffer->claimed) break;
        ship_frame_leave(frame);
    }
    buffer->claimed = 1;
    ship_frame_leave(frame);

    ShipOrderingTag *ot = buffer->ot;
    /* Drop the previous draw environment and mask. Each bucket now has
     * zero or more dynamic packets followed by its recorded world head. */
    if (!psx_deferred) ot[BUCKETS - 1].tag = getaddr(&frame->masks[frame->index]);
    replace_world(ot, psx_deferred ? sample.base : ot, sample.early, sample.late);
    psx_deferred = 0;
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

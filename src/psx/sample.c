#include "psx.h"
#include "game_state.h"
#include "frame_internal.h"
#include "transform_object.h"
#include "ship_abort.h"
#include <string.h>

/* Only the first picture visits the game. Additional pictures retain
 * the PAL layers and replace the world and moving objects beneath them. */
enum { BUCKETS = 1074 };
volatile uint16_t psx_field_line;

/* Course lifetime only. Allocate after the loader returns its space;
 * keep the membership bitmap proportional to the actual object count. */
typedef struct {
#ifndef SHIP_PSX_2MB
    PsxPacketPage endpoint;
#endif
    ShipOrderingTag overlay;
    uint32_t seen[];
} SampleWorkspace;

static struct {
    unsigned phase;
    int index;
    MATRIX previous, basis;
    ShipCameraBinding binding;
    unsigned weight;
    ShipWorldView world;
    SampleWorkspace *workspace;
    size_t seen_bytes;
    ShipOrderingTag base[BUCKETS], early[BUCKETS];
#ifdef SHIP_PSX_2MB
    ShipFrameBuffer *owner;
    bool clean_start;
    uint8_t *retained;
    size_t retained_bytes;
#endif
} sample __attribute__((section(".bss.psx_low.sample")));

/* Keep one table in the globals bank, freeing its resident image space
 * without taking any memory from the course or the race heap. */
static ShipOrderingTag late_ot[BUCKETS];

void psx_reset_samples(void)
{
    sample.phase = 0;
    sample.index = -1;
    psx_deferred = 0;
}

void psx_begin_samples(void)
{
    psx_reset_samples();
#ifdef SHIP_PSX_2MB
    sample.owner = NULL;
#endif
    if (race_split_screen || psx_fps == PSX_FPS_PAL) return;
    size_t count = game.race.circuit.object_count;
    if (count > INT16_MAX + 1u) count = INT16_MAX + 1u;
    sample.seen_bytes = ((count + 31) / 32) * sizeof *sample.workspace->seen;
    sample.workspace = ship_heap_alloc_front(ship_temp_heap, sizeof *sample.workspace + sample.seen_bytes);
    if (!sample.workspace) abort();
}

/* The second picture precedes the next world visit, so both can use
 * the same ordered selection. Freeze triangle membership as well: the
 * second pass must neither read nor update the gameplay visibility tags. */
static void retain_world(const ShipWorldView *world)
{
    sample.world = *world;
    sample.world.eye = NULL;
    uint32_t *seen = sample.workspace->seen;
    memset(seen, 0, sample.seen_bytes);
    for (size_t i = 0; i < world->object_count; ++i) {
        const unsigned id = world->objects[i].index;
        seen[id / 32] |= 1u << (id % 32);
    }
    sample.world.seen = seen;
}

/* The controller clock owns whole fields, counter 1 only the fraction
 * since the last VBlank. A 16-bit subtraction survives counter wrap.
 * Sample one simulation interval behind, never extrapolate a late tick. */
static unsigned remaining_weight(ShipFrame *frame)
{
    ship_frame_enter(frame);
    const uint32_t elapsed = (uint32_t)game.poll.clock - psx_tick_ms;
    const uint16_t lines = (uint16_t)GetRCnt(RCntCNT1) - psx_field_line;
    ship_frame_leave(frame);
    if (elapsed >= 40) return 0;
    const unsigned remaining = elapsed ? 2048 : 4096;
    if (frame->period) return remaining;
    const unsigned per_line = psx_ntsc ? ((2048u << 16) + 157) / 315 : ((2048u << 16) + 157) / 314;
    const unsigned fraction = (lines * per_line + 32768u) >> 16;
    return fraction < remaining ? remaining - fraction : 0;
}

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

/* DMA can retire between VBlanks, before a paced flip is due. Service
 * the display while recording the next page, not just at submission. */
void psx_service_display(void)
{
    ShipFrame *frame = &game.host->frame;
    if (psx_fps != PSX_FPS_30 || frame->period || !frame->busy) return;
    ship_frame_enter(frame);
    ship_frame_try_flip(frame);
    ship_frame_leave(frame);
}

void psx_sample_world(ShipGame *source, int index, ShipWorldView *world, bool running)
{
    ShipGameRenderer *render = &source->host->game_renderer;
    const ShipCameraFrame *frame = &source->race.visual->published[0];
    if (psx_fps == PSX_FPS_PAL) {
        ship_game_render_world.draw(render, world);
        return;
    }
    unsigned phase;
    bool pair;
    if (psx_fps == PSX_FPS_30) {
        /* Six pictures across five PAL ticks. The last tick also draws
         * its exact endpoint. Convert sixths to Q12 once per picture. */
        static const uint16_t sixths[] = {0, 683, 1365, 2048, 2731, 3413};
        phase = running ? sixths[sample.phase] : 0;
        pair = sample.phase == 5;
        sample.phase = pair ? 1 : sample.phase + 1;
    } else {
        phase = running && sample.phase ? remaining_weight(&source->host->frame) : 0;
        sample.phase = running;
        pair = true;
    }
    world->eye = sample_camera(frame, phase)->object;
    psx_deferred = psx_layers & PSX_ALL;
    pair = pair && sample.weight;
    if (pair) {
        /* Both sets of world chains end at the same original OT links. */
#ifdef SHIP_PSX_2MB
        ShipFrame *queue = &source->host->frame;
        ShipFrameBuffer *page = &queue->buffers[queue->index];
        sample.clean_start = render->renderer->packets == page->packets &&
            render->renderer->quads == page->quads && render->renderer->split == page->triangles;
#endif
        /* Before the world, only bucket zero has received packets
         * (menu, fade, text and the view's overlay environment). */
        sample.workspace->overlay = render->renderer->ot[0];
        sample.index = index;
        retain_world(world);
    }
    ship_game_render_world.draw(render, world);
    psx_service_display();
    if (pair) {
        memcpy(sample.early, render->renderer->ot, sizeof sample.early);
#ifdef SHIP_PSX_2MB
        sample.retained = render->renderer->packets;
#endif
    } else remember_camera(frame);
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
    if (sample.index >= 0) {
        memcpy(sample.base, game.host->renderer.ot, sizeof sample.base);
#ifdef SHIP_PSX_2MB
        sample.retained_bytes = game.host->renderer.packets - sample.retained;
#endif
    }
    psx_service_display();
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

#ifdef SHIP_PSX_2MB
/* The retained commands occupy a contiguous slice between world and
 * motion. Copy it in one transfer; relocate only links into that slice.
 * If it won't fit, keep both pages pinned through the endpoint DMA. */
static void detach_endpoint(ShipFrameBuffer *first, ShipFrameBuffer *world, uint8_t *out)
{
    const uintptr_t start = (uintptr_t)sample.retained;
    const size_t size = sample.retained_bytes;
    const bool shared = size > SHIP_FRAME_PACKET_BYTES - (out - world->packets);
    if (!shared) memcpy(out, sample.retained, size);
    ShipOrderingTag *ot = first->ot;
    const ShipOrderingTag *base = sample.base, *early = sample.early, *late = late_ot;
    for (; base != sample.base + BUCKETS; ++base, ++early, ++late, ++ot) {
        const unsigned end = early->tag;
        if (base->tag == end) {
            *ot = *late;
            continue;
        }
        ShipOrderingTag *link = ot;
        *link = *base;
        do {
            ShipOrderingTag *packet = nextPrim(link);
            const uintptr_t offset = (uintptr_t)packet - start;
            if (!shared && offset < size) {
                setaddr(link, out + offset);
                packet = (ShipOrderingTag *)(out + offset);
            }
            link = packet;
        } while (link->tag != end);
        link->tag = late->tag;
    }
    if (shared) return;
    PsxPacketPage *old = (PsxPacketPage *)first->packets;
    first->packets = world->packets;
    first->quads = world->quads;
    first->triangles = world->triangles;
    world->packets = old->packets;
    world->quads = old->quads;
    world->triangles = old->triangles;
    world->claimed = 0;
    sample.owner = NULL;
}

/* An extra draw chains the original HUD and effects to world packets
 * from the other page. Its DMA completion releases the original OT.
 * Let the next simulation tick run before waiting for that completion. */
void psx_release_sample(void)
{
    if (!sample.owner) return;
    ShipFrame *frame = &game.host->frame;
    claim_page(frame, sample.owner);
    sample.owner->claimed = 0;
    frame->buffers[frame->index ^ 1].claimed = 0;
    sample.owner = NULL;
}
#endif

static void draw_extra(int index, unsigned weight, bool reuse)
{
    ShipGameHost *host = game.host;
    ShipFrame *frame = &host->frame;
    ShipFrameBuffer *buffer = &frame->buffers[frame->index];
#ifdef SHIP_PSX_2MB
    ShipFrameBuffer *world = &frame->buffers[frame->index ^ 1];
#else
    PsxPacketPage *world = &sample.workspace->endpoint;
#endif
    /* Build the first extra world alongside the driving DMA. Later
     * draws reuse both pages and must wait before writing either. */
    if (reuse) claim_page(frame, buffer);
#ifdef SHIP_PSX_2MB
    else {
        claim_page(frame, world);
        sample.owner = buffer;
    }
#endif
    ShipGameRenderer *render = &host->game_renderer;
    ShipRenderer extra = host->renderer;
    extra.ot = late_ot;
    /* Only build a second table if we actually draw another picture.
     * The links must lead back into the driving OT, not into late_ot. */
    late_ot[0] = sample.workspace->overlay;
    uint32_t address = (uintptr_t)buffer->ot & 0xffffffu;
    for (unsigned i = 1; i < BUCKETS; ++i, address += 4) late_ot[i].tag = address;
    extra.packets = world->packets;
    extra.quads = world->quads;
    extra.split = world->triangles;
    const ShipCameraFrame *camera = &game.race.visual->published[0];
    ViewCamera *view = sample_camera(camera, weight);
    sample.world.eye = view->object;
    SetGeomOffset(camera->geometry[0], camera->geometry[1]);
    render->renderer = &extra;
    ship_game_render_world.draw(render, &sample.world);
    if (!reuse) claim_page(frame, buffer);
    /* Splice the new world under retained HUD/effect chains. Save these
     * heads before prepending the new moving layers: none of the latter
     * may survive reuse of the packet page. */
    if (!psx_deferred && !reuse) {
        /* A world-only profile bypasses psx_finish_sample. */
        memcpy(sample.base, buffer->ot, sizeof sample.base);
        sample.base[BUCKETS - 1].tag = getaddr(&frame->masks[frame->index]);
    }
    psx_service_display();
#ifdef SHIP_PSX_2MB
    /* A fixed endpoint or an expired tick cannot need another sample.
     * Retire the spare page now instead of blocking the next world on
     * both pages. Repeated samples still share the earlier OT chains. */
    const bool last = !weight || (uint32_t)game.poll.clock - psx_tick_ms >= 40;
    if (!reuse && last && sample.clean_start && psx_deferred) {
        extra.ot = sample.base;
        psx_draw_motion(view, weight, true);
        detach_endpoint(buffer, world, extra.packets);
    } else
#endif
    {
        replace_world(buffer->ot, sample.base, sample.early, late_ot);
        if (weight && !frame->period) {
            memcpy(sample.base, buffer->ot, sizeof sample.base);
            memcpy(sample.early, late_ot, sizeof sample.early);
        }
        extra.ot = buffer->ot;
        if (psx_deferred) psx_draw_motion(view, weight, true);
    }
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
        /* Another unlimited sample can replace the world again. The page
         * swap above updates the live chain, but any saved bucket-zero
         * head pointing directly at the environment is a separate copy.
         * Keep the splice boundary reachable even when this world had
         * no packets in bucket zero and the next one does. */
        if (weight && !frame->period) {
            if (nextPrim(&sample.workspace->overlay) == old) setaddr(&sample.workspace->overlay, next);
            if (nextPrim(sample.early) == old) setaddr(sample.early, next);
            if (nextPrim(sample.base) == old) setaddr(sample.base, next);
        }
    }
    ship_frame_draw(&host->presentation, index);
    ship_frame_flip(&host->presentation, &host->resources.loading, true);
}

void psx_present_sample(void)
{
    if (sample.index < 0) return;
    const int index = sample.index;
    sample.index = -1;
    if (psx_fps == PSX_FPS_30) {
        draw_extra(index, 0, false);
    } else {
        ShipFrame *frame = &game.host->frame;
        bool reuse = false;
        for (;;) {
            unsigned weight = remaining_weight(frame);
            if (!weight) break;
            /* The next queued VSync page is at least one field later. */
            if (frame->period && sample.weight == 4096) weight = 2048;
            if (weight >= sample.weight) break;
            draw_extra(index, weight, reuse);
            reuse = true;
        }
    }
    remember_camera(&game.race.visual->published[0]);
    psx_deferred = 0;
}

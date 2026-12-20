#include "psx.h"
#include "game_state.h"
#include "frame_internal.h"
#include "transform_object.h"
#include <string.h>

/* Five PAL intervals contain six display samples. Only the last interval
 * needs two worlds. Each layer is either sampled with the world or
 * retained above it; gameplay and HUD updates run once per PAL tick. */
enum { BUCKETS = 1074 };
static struct {
    unsigned phase;
    int index;
    ViewObject eye;
    MATRIX basis;
    ViewCamera view;
    ViewObject position;
    MATRIX rotation;
    unsigned weight;
    ShipWatchVisibility visibility;
    ShipOrderingTag base[BUCKETS], early[BUCKETS], late[BUCKETS];
    _Alignas(4) uint8_t packets[SHIP_FRAME_PACKET_BYTES];
    POLY_FT4 quads[750];
    POLY_FT3 triangles[190];
} sample;

void psx_reset_samples(void)
{
    sample.phase = 0;
    sample.index = -1;
    psx_deferred = 0;
}

static int32_t interpolate(int32_t previous, int32_t current, int phase)
{
    return current + (previous - current) * phase / 6;
}

void psx_sample_world(ShipGame *source, int index)
{
    ShipGameRace *race = &source->race;
    ShipGameRenderer *render = &source->host->game_renderer;
    const ViewCamera *camera = race_racers[index].camera;
    const ViewObject *eye = camera->object;
    const TransformObject *root = (const TransformObject *)eye->rotation;
    while (root->parent) root = root->parent;
    const MATRIX *basis = (const MATRIX *)root;
    const int phase = sample.phase;
    ViewCamera view = *camera;
    ViewObject pose = *eye;
    TransformObject rotation = {0};
    /* Do not sweep through a camera cut or a teleport. */
    bool blend = phase && !race_countdown_state.halt &&
        (uint32_t)(eye->x - sample.eye.x + 8192) < 16384 &&
        (uint32_t)(eye->y - sample.eye.y + 8192) < 16384 &&
        (uint32_t)(eye->z - sample.eye.z + 8192) < 16384;
    if (blend) {
        MATRIX *mixed = (MATRIX *)&rotation;
        for (unsigned i = 0; i < 3; ++i) {
            for (unsigned j = 0; j < 3; ++j) {
                const int old = sample.basis.m[i][j], now = basis->m[i][j];
                if ((unsigned)(old - now + 2048) > 4096) blend = false;
                mixed->m[i][j] = interpolate(old, now, phase);
            }
        }
        pose.x = interpolate(sample.eye.x, eye->x, phase);
        pose.y = interpolate(sample.eye.y, eye->y, phase);
        pose.z = interpolate(sample.eye.z, eye->z, phase);
        pose.rotation = mixed;
        if (blend) view.object = &pose;
    }
    sample.eye = *eye;
    sample.basis = *basis;
    sample.phase = phase == 5 ? 1 : phase + 1;
    psx_deferred = psx_layers & PSX_ALL;
    if (psx_deferred) {
        psx_begin_motion();
        sample.weight = blend ? phase : 0;
        sample.view = view;
        sample.position = *view.object;
        sample.rotation = blend ? *(const MATRIX *)&rotation : *basis;
        sample.view.object = &sample.position;
        sample.position.rotation = &sample.rotation;
    }
    ShipGameVisibility visible = race->visibility;
    visible.cameras[0] = &view;
    const bool pair = phase == 5 && blend;
    if (pair) {
        /* Both sets of world chains end at the same original OT links. */
        memcpy(sample.late, render->renderer->ot, sizeof sample.late);
        sample.index = index;
    }
    ship_game_visit_world(&race->circuit, &visible, &view, &ship_game_render_world, render);
    if (pair) memcpy(sample.early, render->renderer->ot, sizeof sample.early);
}

/* Retain the later layer (HUD, sky, particles) at its original depth. */
static void replace_world(ShipOrderingTag *ot, const ShipOrderingTag *from, const ShipOrderingTag *to)
{
    for (unsigned i = 0; i < BUCKETS; ++i) {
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
    psx_draw_motion(&sample.view, sample.weight, false);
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
    sample.visibility.view = game.race.visibility;
    memset(sample.visibility.seen[0], 0, sizeof sample.visibility.seen[0]);
    const Racer *racer = &race_racers[index];
    SetGeomOffset(racer->geom_offset_x, racer->geom_offset_y);
    render->renderer = &extra;
    ship_game_visit_watch_world(&game.race.circuit, &sample.visibility, racer->camera,
                                &ship_game_render_world, render);
    if (psx_deferred) {
        extra.ot = sample.base;
        psx_draw_motion(racer->camera, 0, true);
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
    if (psx_deferred) {
        memcpy(ot, sample.base, sizeof sample.base);
        psx_deferred = 0;
    } else ot[BUCKETS - 1].tag = getaddr(&frame->masks[frame->index]);
    replace_world(ot, sample.early, sample.late);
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

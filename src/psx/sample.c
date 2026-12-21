#include "psx.h"
#include "game_state.h"
#include "frame_internal.h"
#include "transform_object.h"
#include "ship_abort.h"
#include <string.h>

volatile uint16_t psx_field_line;
bool psx_sampling;

/* A picture owns a normal DMA page, including the OT, sky, glyphs and
 * effect banks. Only the menu preceding the view can contain retained
 * screen-space packets. No world-space packet survives a camera change. */
static struct {
    unsigned phase;
    int index;
    MATRIX previous, basis;
    int16_t angles[3];
    ShipCameraBinding binding;
    unsigned weight;
    ShipWorldView world;
    uint32_t *seen;
    size_t seen_bytes;
    const ObjectHeader **scenery;
    unsigned scenery_count;
    ShipOrderingTag menu;
    unsigned text_index;
    uint8_t *cursor;
} sample __attribute__((section(".bss.psx_low.sample")));

void psx_reset_samples(void)
{
    sample.phase = 0;
    sample.index = -1;
    psx_reset_hud();
    psx_begin_motion();
}

void psx_begin_samples(void)
{
    psx_reset_samples();
    psx_sampling = !race_split_screen && psx_fps != PSX_FPS_PAL;
    if (!psx_sampling) return;
    size_t count = game.race.circuit.object_count;
    if (count > INT16_MAX + 1u) count = INT16_MAX + 1u;
    sample.seen_bytes = ((count + 31) / 32) * sizeof *sample.seen;
    size_t bytes = sample.seen_bytes + game.race.animations.count * sizeof *sample.scenery;
    sample.seen = ship_heap_alloc_front(ship_temp_heap, bytes ? bytes : sizeof *sample.seen);
    if (!sample.seen) abort();
    sample.scenery = (const ObjectHeader **)((uint8_t *)sample.seen + sample.seen_bytes);
}

/* Each script owns a model until the next PAL update. Retain visibility
 * in script order, not projected packets or another copy of the poses. */
void psx_keep_scenery(const ObjectHeader *model)
{
    sample.scenery[sample.scenery_count++] = model;
}

void psx_queue_scenery(ShipGameRenderer *renderer, ShipModelQueue *queue)
{
    for (unsigned i = 0; i < sample.scenery_count; ++i)
        ship_model_queue_push(renderer, queue, sample.scenery[i], 2, 0, 0);
}

/* Additional pictures precede the next visit. Freeze triangle membership
 * so they neither read nor update the gameplay visibility tags. */
static void retain_world(const ShipWorldView *world)
{
    sample.world = *world;
    memset(sample.seen, 0, sample.seen_bytes);
    for (size_t i = 0; i < world->object_count; ++i) {
        const unsigned id = world->objects[i].index;
        sample.seen[id / 32] |= 1u << (id % 32);
    }
    sample.world.seen = sample.seen;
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
            /* Sky strips and sprite roll consume angles, not the matrix. */
            for (unsigned i = 0; i < 3; ++i) {
                const int delta = ((sample.angles[i] - frame->rot[i] + 2048) & 4095) - 2048;
                view->rot[i] += (delta * (int)phase) >> 12;
            }
        } else *mixed = *basis;
    }
    sample.weight = blend ? phase : 0;
    return view;
}

static void remember_camera(const ShipCameraFrame *frame)
{
    sample.previous = frame->local;
    sample.basis = frame->basis;
    memcpy(sample.angles, frame->rot, sizeof sample.angles);
}

void psx_service_display(void)
{
    ShipFrame *frame = &game.host->frame;
    if (psx_fps != PSX_FPS_30 || frame->period || !frame->busy) return;
    ship_frame_enter(frame);
    ship_frame_try_flip(frame);
    ship_frame_leave(frame);
}

static void draw_world(ShipWorldView *world, ViewCamera *view)
{
    ShipGameHost *host = game.host;
    psx_draw_overlay(sample.weight);
    ship_renderer_link(host->renderer.ot, &host->display.overlay[host->presentation.page].dr_env);
    if (world) world->eye = view->object;
    ship_game_render_world.draw(&host->game_renderer, world);
    psx_service_display();
}

void psx_sample_world(ShipGame *source, int index, ShipWorldView *world, bool running)
{
    const ShipCameraFrame *frame = &source->race.visual->published[0];
    unsigned phase;
    bool pair;
    if (psx_fps == PSX_FPS_30) {
        /* Six pictures across five PAL ticks. The last tick also draws
         * its exact endpoint. Convert sixths to Q12 once per picture. */
        static const uint16_t sixths[] = {0, 683, 1365, 2048, 2731, 3413};
        phase = running ? sixths[sample.phase] : 0;
        pair = sample.phase == 5;
        sample.phase = pair ? 1 : sample.phase + 1;
        /* If an entire update has elapsed already, sample its endpoint
         * directly. A redundant intermediate picture here would force
         * the next driving view to be dropped during catch-up. */
        if (pair && (uint32_t)source->poll.clock - psx_tick_ms >= 40) phase = 0;
    } else {
        phase = running && sample.phase ? remaining_weight(&source->host->frame) : 0;
        sample.phase = running;
        pair = true;
    }
    ViewCamera *view = sample_camera(frame, phase);
    sample.scenery_count = 0;
    psx_begin_motion();
    if (pair && sample.weight && world) {
        sample.menu = source->host->renderer.ot[0];
        sample.cursor = source->host->renderer.packets;
        sample.text_index = source->race.visual->text_index;
        sample.index = index;
        retain_world(world);
    } else remember_camera(frame);
    draw_world(world, view);
}

void psx_finish_sample(void)
{
    psx_service_display();
    psx_draw_motion(&sample.binding.camera, sample.weight, false);
}

static void draw_extra(int index, unsigned weight)
{
    ShipGameHost *host = game.host;
    ShipFrame *frame = &host->frame;
    ShipRaceVisual *visual = game.race.visual;
    /* Menu packets and extended text belong to their original page. In a
     * normal race use the other page and overlap CPU work with the DMA. */
    const bool menu = !isendprim(&sample.menu);
    if (!menu) frame->index ^= 1;
    ShipFrameBuffer *buffer = &frame->buffers[frame->index];
    for (;;) {
        ship_frame_enter(frame);
        if (!frame->period) ship_frame_try_flip(frame);
        if (!buffer->claimed) break;
        ship_frame_leave(frame);
    }
    buffer->claimed = 1;
    ship_frame_leave(frame);
    buffer->sky.pending = false;
    ClearOTagR(buffer->ot, 1074);
    buffer->ot[0] = sample.menu;
    host->renderer.ot = buffer->ot;
    host->renderer.packets = menu ? sample.cursor : buffer->packets;
    host->renderer.quads = buffer->quads;
    host->renderer.split = buffer->triangles;
    frame->primitive_count = 0;
    frame->primitive_base = frame->index * 300;
    visual->text_index = menu ? sample.text_index : frame->primitive_base;
    visual->hud_packets.buffer = frame->index;
    visual->hud_packets.point_count = 0;
    ship_effect_banks(&visual->effect_banks, 0, game.entry.track_id, frame->index,
                      &game.race.weather.state, &game.race.backdrop.state);
    const ShipCameraFrame *camera = &visual->published[0];
    ViewCamera *view = sample_camera(camera, weight);
    SetGeomOffset(camera->geometry[0], camera->geometry[1]);
    draw_world(&sample.world, view);
    psx_draw_motion(view, sample.weight, true);
    ship_frame_draw(&host->presentation, index);
    ship_frame_flip(&host->presentation, &host->resources.loading, true);
}

void psx_present_sample(void)
{
    if (sample.index < 0) return;
    const int index = sample.index;
    sample.index = -1;
    if (psx_fps == PSX_FPS_30) {
        draw_extra(index, 0);
    } else {
        ShipFrame *frame = &game.host->frame;
        for (;;) {
            unsigned weight = remaining_weight(frame);
            if (!weight) break;
            if (frame->period && sample.weight == 4096) weight = 2048;
            if (weight >= sample.weight) break;
            draw_extra(index, weight);
        }
    }
    remember_camera(&game.race.visual->published[0]);
}

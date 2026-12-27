/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "game_visibility.h"
#include "ship_abort.h"
#include <string.h>

static void stamp_view(ShipGameVisibility *visibility, const Circuit *circuit, unsigned slot,
                       s32 mode, const ViewCamera *camera, u32 *stamps)
{
    visibility->cameras[slot] = camera;
    if (!camera) return;
    const s32 direction = mode == 0 ? ship_game_camera_direction(circuit, camera) : 2;
    visibility->directions[slot] = (s16)direction;
    const Section *view = camera->section;
    const u32 frame = visibility->frame;
    for (s16 i = 0; i < view->visibility_counts[direction]; ++i) {
        const u16 word = view->visibility_lists[direction][i];
        const unsigned start = word & 0x3ff, end = start + ((word >> 10) & 7) + 1;
        if (end > (u32)circuit->section_count) abort();
        for (unsigned j = start; j < end; ++j) {
            u32 *stamp = stamps ? &stamps[j] : &circuit->sections[j].visibility_stamp;
            *stamp = frame | (slot == 0 ? 1 : *stamp == (frame | 1) ? 3 : 2);
        }
    }
}

void ship_game_visibility(ShipGameVisibility *visibility, Circuit *circuit,
                          s32 first_mode, const ViewCamera *first, s32 second_mode, const ViewCamera *second)
{
    visibility->frame += 4;
    stamp_view(visibility, circuit, 0, first_mode, first, NULL);
    stamp_view(visibility, circuit, 1, second_mode, second, NULL);
}

void ship_game_watch_visibility(ShipWatchVisibility *watch, const Circuit *circuit,
                                const ShipGameVisibility *players, const ViewCamera *first, const ViewCamera *second)
{
    watch->view = (ShipGameVisibility){.frame = players->frame};
    watch->sections = circuit->sections;
    memset(watch->stamps, 0, sizeof watch->stamps);
    memset(watch->seen, 0, sizeof watch->seen);
    stamp_view(&watch->view, circuit, 0, 0, first, watch->stamps);
    stamp_view(&watch->view, circuit, 1, 0, second, watch->stamps);
}

void ship_game_visible_objects(const ShipCircuitResources *resources, const Section *view,
                               unsigned direction, ShipVisibleObject *visit, const void *context)
{
    const Circuit *circuit = &resources->circuit;
    const size_t object_count = resources->object_count;
    for (s16 i = 0; i < view->visibility_counts[direction]; ++i) {
        const u16 word = view->visibility_lists[direction][i];
        const unsigned start = word & 0x3ff, end = start + ((word >> 10) & 7) + 1;
        if (end > (u32)circuit->section_count) abort();
        if (!(word >> 13)) continue;
        for (unsigned j = start; j < end; ++j) {
            const Section *section = &circuit->sections[j];
            const s16 *indices = section->objects;
            for (s32 k = section->object_count - 1; k >= 0; --k) {
                const s16 index = indices[k];
                if ((size_t)index >= object_count) abort();
                visit(context, (unsigned)index);
            }
        }
    }
}

typedef struct {
    ShipWorldView *view;
    TrackObject *const *objects;
    u32 *seen;
    const ShipWorldSink *sink;
} WorldVisit;

static void visit_object(const void *opaque, unsigned index)
{
    const WorldVisit *visit = opaque;
    TrackObject *object = visit->objects[index];
    ShipWorldView *view = visit->view;
    u32 *seen = visit->seen;
    const bool fresh = seen ? !ship_circuit_object_seen(seen, index) : ship_track_object_stamp(object) != view->stamp;
    if (fresh) {
        if (seen) {
            seen[index / 32] |= 1u << (index % 32);
        } else {
            ViewObject *origin = object->view;
            origin->x = object->x;
            origin->y = object->y;
            origin->z = object->z;
            ship_track_object_set_stamp(object, view->stamp);
        }
    }
    const ShipWorldSink *sink = visit->sink;
    if (!sink || (!fresh && !sink->repeats)) return;
    if (view->object_count == sink->capacity) abort();
    sink->storage[view->object_count++] = (ShipWorldObject){
#ifndef SHIP_PSX
        .origin = {object->x, object->y, object->z},
#endif
        .index = index, .fresh = fresh};
}

static void visit_world(const ShipCircuitResources *resources, const ShipGameVisibility *visibility,
                        ShipWatchVisibility *watch, const ViewCamera *camera, const ShipWorldSink *sink, ShipWorldView *result)
{
    /* Retail tests both slots; the second wins when cameras alias. */
    const unsigned slot = camera == visibility->cameras[1];
    if (!slot && camera != visibility->cameras[0]) {
        if (result) *result = (ShipWorldView){0};
        return;
    }
    const unsigned direction = visibility->directions[slot];
    if (direction >= 3) abort();
    u32 *seen = watch ? watch->seen[slot] : NULL;
    ShipWorldView view = {
        .eye = camera->object, .section = camera->section, .direction = direction,
        .stamp = visibility->frame | slot, .seen = seen, .objects = sink ? sink->storage : NULL,
    };
    const WorldVisit visit = {.view = &view, .objects = resources->objects, .seen = seen, .sink = sink};
    ship_game_visible_objects(resources, camera->section, direction, visit_object, &visit);
    if (result) *result = view;
}

void ship_game_visit_world(ShipCircuitResources *resources, const ShipGameVisibility *visibility,
                           const ViewCamera *camera, const ShipWorldSink *sink, ShipWorldView *result)
{
    visit_world(resources, visibility, NULL, camera, sink, result);
}

void ship_game_visit_watch_world(const ShipCircuitResources *resources, ShipWatchVisibility *watch,
                                 const ViewCamera *camera, const ShipWorldSink *sink, ShipWorldView *result)
{
    visit_world(resources, &watch->view, watch, camera, sink, result);
}

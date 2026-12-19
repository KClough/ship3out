/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "game_visibility.h"
#include "ship_abort.h"
#include <string.h>

static void stamp_view(ShipGameVisibility *visibility, const Circuit *circuit, unsigned slot,
                       s32 mode, ViewCamera *camera, ShipWatchVisibility *watch)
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
            Section *section = &circuit->sections[j];
            if (watch) {
                /* Runs may overlap, both within a list and between players. */
                const u32 bit = 1u << (j & 31);
                if (!(watch->changed[j >> 5] & bit)) {
                    watch->changed[j >> 5] |= bit;
                    watch->saved[j] = section->visibility_stamp;
                }
            }
            section->visibility_stamp = frame | (slot == 0 ? 1 : section->visibility_stamp == (frame | 1) ? 3 : 2);
        }
    }
}

void ship_game_visibility(ShipGameVisibility *visibility, const Circuit *circuit,
                          s32 first_mode, ViewCamera *first, s32 second_mode, ViewCamera *second)
{
    visibility->frame += 4;
    stamp_view(visibility, circuit, 0, first_mode, first, NULL);
    stamp_view(visibility, circuit, 1, second_mode, second, NULL);
}

void ship_game_watch_visibility(ShipWatchVisibility *watch, const Circuit *circuit,
                                const ShipGameVisibility *players, ViewCamera *first, ViewCamera *second)
{
    watch->view = *players;
    watch->view.frame = (players->frame & ~3u) ^ 0x40000000u;
    memset(watch->changed, 0, sizeof watch->changed);
    stamp_view(&watch->view, circuit, 0, 0, first, watch);
    stamp_view(&watch->view, circuit, 1, 0, second, watch);
}

void ship_game_watch_restore(ShipWatchVisibility *watch, const Circuit *circuit)
{
    for (unsigned i = 0; i < sizeof watch->changed / sizeof *watch->changed; ++i) {
        for (u32 bits = watch->changed[i]; bits; bits &= bits - 1) {
            const unsigned j = i * 32 + __builtin_ctz(bits);
            circuit->sections[j].visibility_stamp = watch->saved[j];
        }
    }
}

void ship_game_visible_objects(const ShipCircuitResources *resources, const Section *view,
                               unsigned direction, ShipVisibleObject *visit, void *context)
{
    const Circuit *circuit = &resources->circuit;
    for (s16 i = 0; i < view->visibility_counts[direction]; ++i) {
        const u16 word = view->visibility_lists[direction][i];
        const unsigned start = word & 0x3ff, end = start + ((word >> 10) & 7) + 1;
        if (end > (u32)circuit->section_count) abort();
        if (!(word >> 13)) continue;
        for (unsigned j = start; j < end; ++j) {
            const Section *section = &circuit->sections[j];
            for (s32 k = section->object_count - 1; k >= 0; --k) {
                const s16 index = section->objects[k];
                if ((size_t)index >= resources->object_count) abort();
                visit(context, resources->objects[index], (unsigned)index);
            }
        }
    }
}

typedef struct {
    ShipWorldView view;
    const ShipWorldSink *sink;
    void *context;
    bool repeats;
} WorldVisit;

static void visit_object(void *opaque, TrackObject *object, unsigned index)
{
    const WorldVisit *visit = opaque;
    const u32 stamp = visit->view.stamp;
    const bool fresh = ship_track_object_stamp(object) != stamp;
    if (fresh) {
        object->view->x = object->x;
        object->view->y = object->y;
        object->view->z = object->z;
    }
    if (visit->sink && (fresh || visit->repeats))
        visit->sink->object(visit->context, &visit->view, object, index, fresh);
    if (fresh) ship_track_object_set_stamp(object, stamp);
}

void ship_game_visit_world(const ShipCircuitResources *resources, const ShipGameVisibility *visibility,
                           ViewCamera *camera, const ShipWorldSink *sink, void *context)
{
    /* Retail tests both slots; the second wins when cameras alias. */
    const unsigned slot = camera == visibility->cameras[1];
    if (!slot && camera != visibility->cameras[0]) {
        if (sink) sink->begin(context, NULL);
        return;
    }
    const unsigned direction = visibility->directions[slot];
    if (direction >= 3) abort();
    WorldVisit visit = {.view = {camera, direction, visibility->frame | slot}, .sink = sink, .context = context};
    if (sink) visit.repeats = sink->begin(context, &visit.view);
    ship_game_visible_objects(resources, camera->section, direction, visit_object, &visit);
    if (sink) sink->end(context, &visit.view);
}

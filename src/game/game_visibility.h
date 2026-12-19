/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_VISIBILITY_H
#define SHIP_GAME_VISIBILITY_H
#include "view.h"
#include "circuit_resources.h"

/* 801762cc advances once per PAL update. Its low bits belong to the two
 * viewers in Section.visibility_stamp, not to the camera update itself. */
typedef struct {
    const ViewCamera *cameras[2];
    s16 directions[2];
    u32 frame;
} ShipGameVisibility;

/* Authored object indices in retail order, including repeats. Only the
 * driving visit needs write access to the objects behind these indices. */
typedef void ShipVisibleObject(const void *context, unsigned index);
void ship_game_visible_objects(const ShipCircuitResources *, const Section *view, unsigned direction,
                               ShipVisibleObject *visit, const void *context);

typedef struct {
    const ViewObject *eye;
    const Section *section;
    unsigned direction;
    u32 stamp;
    const u32 *seen; /* Director only: this camera's object bits, independent of model names. */
} ShipWorldView;

/* begin receives NULL for an unregistered camera (no further callbacks).
 * Return true to also see entries already tagged, e.g. a repeated camera.
 * Driving visits install poses before object and tag afterwards. Director
 * visits only set seen bits. Tags are final by end, before triangle batches. */
typedef struct {
    bool (*begin)(void *, const ShipWorldView *);
    void (*object)(void *, const ShipWorldView *, const TrackObject *, unsigned index, bool fresh);
    void (*end)(void *, const ShipWorldView *);
} ShipWorldSink;

void ship_game_visit_world(ShipCircuitResources *, const ShipGameVisibility *, const ViewCamera *,
                           const ShipWorldSink *sink, void *context);

s32 ship_game_camera_direction(const Circuit *circuit, const ViewCamera *camera);
void ship_game_visibility(ShipGameVisibility *visibility, Circuit *circuit,
                          s32 first_mode, const ViewCamera *first, s32 second_mode, const ViewCamera *second);

/* A visibility word contains a 10-bit start and a run of 1..8 sections.
 * Object indices are nonnegative signed halfwords. */
enum { SHIP_VISIBILITY_SECTIONS = 0x3ff + 8 };
typedef struct ShipWatchVisibility {
    ShipGameVisibility view;
    const Section *sections;
    u32 stamps[SHIP_VISIBILITY_SECTIONS];
    u32 seen[2][(INT16_MAX + 1) / 32];
} ShipWatchVisibility;

void ship_game_watch_visibility(ShipWatchVisibility *watch, const Circuit *circuit,
                                const ShipGameVisibility *players, const ViewCamera *first, const ViewCamera *second);
void ship_game_visit_watch_world(const ShipCircuitResources *, ShipWatchVisibility *, const ViewCamera *,
                                 const ShipWorldSink *sink, void *context);

static inline u32 ship_game_watch_stamp(const ShipWatchVisibility *watch, const Section *section)
{
    if (!watch) return section->visibility_stamp;
    const size_t index = section - watch->sections;
    return index < SHIP_VISIBILITY_SECTIONS ? watch->stamps[index] : 0;
}

typedef struct {
    int32_t screen, aspect, distance;
} ShipViewProjection;
/* Retail 80135b8c: width uses its signed low half; division faults are fatal. */
ShipViewProjection ship_game_view_projection(s16 left, s16 right, s32 width,
                                             s16 height, s16 horizontal_scale, s16 vertical_scale);
#endif

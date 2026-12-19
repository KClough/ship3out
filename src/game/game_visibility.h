/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_VISIBILITY_H
#define SHIP_GAME_VISIBILITY_H
#include "view.h"
#include "circuit_resources.h"

/* 801762cc advances once per PAL update. Its low bits belong to the two
 * viewers in Section.visibility_stamp, not to the camera update itself. */
typedef struct {
    ViewCamera *cameras[2];
    s16 directions[2];
    u32 frame;
} ShipGameVisibility;

/* Raw authored order, including repeats. Frozen presentation samples can
 * read the same lists without advancing the live view's object tags. */
typedef void ShipVisibleObject(void *, TrackObject *, unsigned);
void ship_game_visible_objects(const ShipCircuitResources *, const Section *view, unsigned direction,
                               ShipVisibleObject *visit, void *context);

typedef struct {
    const ViewCamera *camera;
    unsigned direction;
    u32 stamp;
} ShipWorldView;

/* begin receives NULL for an unregistered camera (no further callbacks).
 * Return true to also see entries already tagged, e.g. a repeated camera.
 * Fresh entries have their pose installed but are not tagged until object
 * returns. All tags are final by end, before dependent triangle batches. */
typedef struct {
    bool (*begin)(void *, const ShipWorldView *);
    void (*object)(void *, const ShipWorldView *, const TrackObject *, unsigned index, bool fresh);
    void (*end)(void *, const ShipWorldView *);
} ShipWorldSink;

void ship_game_visit_world(const ShipCircuitResources *, const ShipGameVisibility *, ViewCamera *,
                           const ShipWorldSink *sink, void *context);

s32 ship_game_camera_direction(const Circuit *circuit, const ViewCamera *camera);
void ship_game_visibility(ShipGameVisibility *visibility, const Circuit *circuit,
                          s32 first_mode, ViewCamera *first, s32 second_mode, ViewCamera *second);

/* Legacy culling reads stamps directly from the track. Save only sections
 * touched by the spectator, including those outside both driving views.
 * A visibility word contains a 10-bit start and a run of 1..8 sections. */
enum { SHIP_VISIBILITY_SECTIONS = 0x3ff + 8 };
typedef struct {
    ShipGameVisibility view;
    u32 saved[SHIP_VISIBILITY_SECTIONS];
    u32 changed[(SHIP_VISIBILITY_SECTIONS + 31) / 32];
} ShipWatchVisibility;

void ship_game_watch_visibility(ShipWatchVisibility *watch, const Circuit *circuit,
                                const ShipGameVisibility *players, ViewCamera *first, ViewCamera *second);
void ship_game_watch_restore(ShipWatchVisibility *watch, const Circuit *circuit);

typedef struct {
    int32_t screen, aspect, distance;
} ShipViewProjection;
/* Retail 80135b8c: width uses its signed low half; division faults are fatal. */
ShipViewProjection ship_game_view_projection(s16 left, s16 right, s32 width,
                                             s16 height, s16 horizontal_scale, s16 vertical_scale);
#endif

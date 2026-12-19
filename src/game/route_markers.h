/* Native route marker draw (retail 80126bf4/801268bc). 800f29e8 builds the
 * markers DAT_801d736c (entries 0..2, via 80124bc4); their nodes are
 * DAT_801d7548. */
#ifndef SHIP_GAME_ROUTE_MARKERS_H
#define SHIP_GAME_ROUTE_MARKERS_H
#include "game_renderer.h"
#include "roster_entry.h"
#include "billboards.h"
#include "types/route_marker.h"
#include "quad_texture.h"
#include "heap_blk.h"

typedef struct {
    Section *section;
    int16_t kind;
    uint8_t unused[2];
    int32_t value, timer;
} ShipSectionMarker;

typedef struct {
    Gte *gte;
    Circuit *circuit;
    RouteMarker *markers;
    TrackFace **glow_faces;
    int32_t *glow_count;
    int32_t game_mode;
    uint8_t strip_glow, white_pads, challenge_kind;
    const RosterEntry *bonus_options, *setup;
} ShipSectionMarkers;

typedef struct {
    const QuadTextureResource *texture;
    uint16_t texture_base;
    const int16_t *levels; /* Seven rows. */
    const uint8_t (*palette)[4]; /* Seven RGBA rows; alpha is retained. */
    const char *name;
} ShipRouteMarkerMaterial;

/* 8011290c: main/fork traversal, route numbering and live marker counts.
 * Native absent branches are NULL. */
void ship_circuit_markers_build(const ShipSectionMarkers *,ShipSectionMarker *,
    int32_t *count,uint16_t *counter,const int16_t routes[3][3],int32_t *main_count,int32_t *route_count);
/* 800f29e8: two road faces, ordered bonus/glow lists and three route gates. */
int32_t ship_section_markers_build(const ShipSectionMarkers *, Section *,
    ShipSectionMarker *out, int32_t count, uint16_t *counter, const int16_t routes[3][3]);
/* 80124bc4: two adjacent faces, with all point indices backed. */
void ship_route_marker_initialize(Gte *, RouteMarker *, const Circuit *, TrackFace *, Section *);
/* 8012583c: 42 packed vertices in a caller-owned 252-byte table. */
void ship_route_marker_vertices(const RouteMarker *, VariableRecordList *, int16_t angle, int16_t scale);
/* 80125ef0: rear-heap table, mixed records and native-width transform. */
void ship_route_marker_model(const RouteMarker *, ObjectHeader *, heap_blk *,
    TransformObject *parent, const ShipRouteMarkerMaterial *);
/* 8012640c: face[-1..2] and the reached variable records must be backed. */
void ship_route_marker_animate(RouteMarker *, VariableRecordList *, const ShipRouteMarkerMaterial *);

typedef struct {
    ShipBillboards *billboards; /* 80141458 */
    TransformObject *parent;    /* *DAT_80194b94: the camera's view object */
    int32_t control;            /* DAT_80173ae8 */
    int32_t disabled;           /* countdown 801d1b3e */
    uint8_t route_option;       /* setup byte 0x87 (DAT_801d1b7c) */
    int32_t game_mode;          /* DAT_80194b90 */
} ShipRouteMarkerDraw;

static inline bool ship_route_markers_enabled(uint8_t option, int32_t mode)
{
    return (option || mode == 8) && mode != 7;
}

static inline bool ship_route_marker_visible(int32_t mode, uint32_t frame, uint32_t stamp)
{
    const uint32_t slot = mode == 1 ? 1u : 2u;
    return (stamp & ~(3u ^ slot)) == (frame | slot);
}

/* 801268bc: mode 1 makes the slot bit 1 and ignores bit 2; any other mode
 * makes it 2 and ignores bit 1. A marker whose section word, without the
 * ignored bit, equals game->frame | slot bit takes draw->parent as its node's
 * transform parent and is queued in mode 0. Unless draw->disabled is nonzero
 * it then inserts two billboards (flags 1, angle 0, texture 1): 220x512 in
 * 7/21/64 with state bit 0, else 270x622 in 4/12/46. With phase
 * (control << 5) & 4095, the first is edge + phase * (next - edge) / 8000 and
 * the second next + phase * (edge - next) / 8000, per axis in wrapping 32-bit
 * arithmetic with truncating division. */
void ship_route_marker_draw(ShipGameRenderer *game, ShipModelQueue *queue, int32_t mode,
                            const RouteMarker *marker, ObjectHeader *node,
                            const ShipRouteMarkerDraw *draw, unsigned slot_index);
/* 80126bf4: with route_option set or game mode 8, and a game mode other than
 * 7, draws markers 0..count-1 with their nodes in order. mode is the viewed
 * racer's byte 2. A count above 3 aborts once drawing is enabled: 800f29e8
 * builds only markers 0..2, so retail would read markers no data produced. */
void ship_route_markers_draw(ShipGameRenderer *game, ShipModelQueue *queue, int32_t mode,
                             int32_t count, const RouteMarker markers[3], ObjectHeader nodes[3],
                             const ShipRouteMarkerDraw *draw);
#endif

#ifndef SHIP_GAME_CIRCUIT_RESOURCES_H
#define SHIP_GAME_CIRCUIT_RESOURCES_H
#include "resources.h"
#include "scene_models.h"
#include "track.h"
#include "track_object.h"
#include "renderer.h"
#include "face_slot.h"
#include "lap_slot.h"
#include "circuit_config.h"
#include "wipe/scene.h"

#ifndef SHIP_PSX
typedef struct {
    ShipRenderTriangle triangle;
    const u32 *owner_frame; /* NULL is the wire FFFFFFFF always-visible marker. */
    u32 owner_offset; /* Original packed object identifier; never a host pointer. */
    u16 owner_index; /* Bound once after the object table exists. */
} ShipCircuitTriangle;
#ifdef SHIP_DS_PACKED
typedef struct {
    const u16 *triangles;
    const struct ShipCircuitResources *resources;
    u16 count;
    bool has_owners;
} ShipCircuitBatch;
const ShipCircuitTriangle *ship_circuit_triangle(const ShipCircuitBatch *batch, unsigned index,
                                                ShipCircuitTriangle *scratch);
#else
typedef struct { ShipCircuitTriangle *triangles; u16 count; } ShipCircuitBatch;
static inline const ShipCircuitTriangle *ship_circuit_triangle(const ShipCircuitBatch *batch,
                                                               unsigned index, ShipCircuitTriangle *scratch)
{
    (void)scratch;
    return &batch->triangles[index];
}
#endif
#endif
typedef struct ShipCircuitResources {
    Circuit circuit;
    u16 *visibility; size_t visibility_count;
    u8 *triangle_source; u32 triangle_bytes;
#ifndef SHIP_PSX
    ShipCircuitBatch *batches;
#endif
    TrackObject **objects; size_t object_count;
    Section *axis_section; s32 axis_x,axis_z;
    s16 lap_length; s32 origin_route;
    s32 route_count,main_route_count;
    u8 face_animation;
} ShipCircuitResources;
void ship_circuit_load_visibility(ShipCircuitResources *resources);
void ship_circuit_load_points(ShipCircuitResources *resources, bool mirror);
void ship_circuit_load_faces(ShipCircuitResources *resources, bool mirror);
void ship_circuit_load_sections(ShipCircuitResources *resources, bool mirror);
void ship_circuit_load_triangles(ShipCircuitResources *resources);
void ship_circuit_fix_visibility(ShipCircuitResources *resources);
void ship_circuit_fix_triangles(ShipCircuitResources *resources,const ShipSceneModels *scene,s16 texture_base);
void ship_circuit_objects(ShipCircuitResources *resources,TrackObject *head);
/* Unlisted owners get object_count, a bit that no section can set. */
static inline u16 ship_circuit_object_index(const ShipCircuitResources *resources, const void *owner)
{
    size_t i = 0;
    while (i < resources->object_count && resources->objects[i] != owner) ++i;
    return (u16)i;
}
static inline bool ship_circuit_object_seen(const u32 *seen, unsigned index)
{
    return (seen[index / 32] & (1u << (index % 32))) != 0;
}
s32 ship_circuit_overlap(ShipCircuitResources *resources,Section *section,TrackObject *object);
void ship_circuit_face_slots(ShipCircuitResources *resources,FaceSlot slots[24],s32 selected);
Section *ship_circuit_nearest_section(const ShipCircuitResources *resources,
    Gte *gte, const s32 position[3]);
/* The first backing index must be readable and valid even when the signed
 * section object count is nonpositive: retail selects that fallback first. */
TrackObject *ship_circuit_nearest_object(const ShipCircuitResources *resources,
    const s32 position[3], const Section *section);
s32 ship_circuit_number_routes(ShipCircuitResources *resources);
void ship_circuit_laps(ShipCircuitResources *resources,LapSlot *slots,size_t capacity,s32 count,u16 origin);
#ifdef SHIP_PSX
void ship_circuit_draw_batches(const ShipCircuitResources *resources, unsigned first, unsigned count,
                               ShipRenderer *renderer, u32 frame, unsigned selector, const u32 *seen);
#else
void ship_circuit_draw_batch(const ShipCircuitBatch *batch, ShipRenderer *renderer, u32 frame,
                             unsigned selector, const u32 *seen);
SceneDraw ship_circuit_triangle_material(const ShipRenderTriangle *triangle);
#endif

enum {
    SHIP_CIRCUIT_CONFIG_BYTES = sizeof(CircuitConfigWire),
    SHIP_CIRCUIT_ENTRIES_BYTES = CIRCUIT_ENTRY_COUNT * sizeof(CircuitEntry)
};
/* 800f4838: load/unwind one resource; mirror is read after unwind. Entries
 * are little-endian bytes at the resident stride (compact on PSX and DS). */
void ship_circuit_config_load(u8 config[SHIP_CIRCUIT_CONFIG_BYTES],
                              u8 entries[SHIP_CIRCUIT_ENTRIES_BYTES], const u8 *mirror);

/* 800f4908's serialized configuration remains bytes. Native pointer slots are
 * separate owners, not four-byte fields reused as pointers. Scalar edits are
 * written back at their original offsets for later fixed-width decoding.
 * Every one of the 32 view modes (+0x68 + view*0x30) must be 0 or 1; any
 * other mode aborts before mutation (see ship_camera_blend). */
typedef struct {
    u8 *wire; size_t bytes;
    const u8 *entries; size_t entry_count;
    u8 *entry_index; const u8 *entry;
    Section *routes[CIRCUIT_ROUTE_COUNT][2],*start,*current;
} ShipCircuitRoutes;
s32 ship_circuit_routes(ShipCircuitRoutes *routes,Circuit *circuit,s32 mode);
#endif

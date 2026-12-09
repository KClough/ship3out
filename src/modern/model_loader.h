#ifndef SHIP_MODERN_MODEL_LOADER_H
#define SHIP_MODERN_MODEL_LOADER_H
#include "resources.h"
#include "object_header.h"
#include <stdbool.h>

typedef struct {
    ShipFiles *files; /* Required only for a named file. */
    const QuadTextureResource *const *textures;
    size_t texture_count;
    u8 embedded_transform; /* Retail DAT_80175fa4. */
    u8 mirror_x;           /* Retail event_script_flags, bare translation only. */
} ShipModelLoader;

/* Native counterpart of 8012cd44. Sources have retail precedence: named file,
 * then an overriding caller buffer; otherwise consume one archive entry.
 * Returns one rear allocation with real object/transform/table/next pointers.
 * Named/buffer loads belong to the active heap; archive loads belong to the
 * temp heap, as in retail. Free the returned head through its owning heap.
 * length remains the packed object's input byte count, not native allocation size.
 * Bare translations follow each native ObjectHeader as three host s32 values.
 * Primitives remain explicit little-endian byte records for the shared renderer.
 * The admitted primitive kinds and bad-kind restart follow retail; unsupported
 * WAD style and file/allocation failures are fatal, not SDK success fallbacks. */
ObjectHeader *ship_model_load(const ShipModelLoader *loader, const u8 *buffer,
                             u32 buffer_size, s32 wad_style, const char *name,
                             s16 texture_base, s32 *length);
/* The event object dialect swaps both cached/local rotations, ignores the
 * serialized parent and preserves material flags instead of model blending. */
typedef struct {
    TransformObject *parent;
    s32 current_a, current_b;
} ShipEventModelFormat;

/* One fixed-width object, with no allocation. Used for sizing/populating the
 * scene arena. consumed is its packed span, allocation its native span.
 * A NULL event format selects ordinary model records; bad primitive returns
 * false, as in the original check_prim path. */
bool ship_model_decode_object(const ShipModelLoader *loader, const u8 *source,
                              u32 length, s16 texture_base, const ShipEventModelFormat *event,
                              void *destination, size_t *allocation, u32 *consumed);

#endif

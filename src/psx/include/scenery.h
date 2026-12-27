#ifndef SHIP_PSX_SCENERY_H
#define SHIP_PSX_SCENERY_H
#include "scene_models.h"
#include "renderer.h"
#include <string.h>

/* pack.py: the loader replaces each texture selector with GPU addresses.
 * Only immutable world models use these dictionaries, never event models. */
typedef union {
    struct { u16 clut, page, uv[4]; };
    u32 packet[3]; /* UV0/CLUT, UV1/page, UV2/UV3 after placement */
} PsxMaterial;
extern const PsxMaterial *psx_materials;
extern const u32 *psx_colors;
ObjectHeader *psx_load_scenery(ShipSceneModels *scene);

typedef struct {
    int screen, limit;
} PsxSceneryView;
PsxSceneryView psx_scenery_view(const ShipRenderer *renderer, const MATRIX *rotation);
bool psx_scenery_outside(Gte *gte, const PsxSceneryView *view, ShipModelSettings *settings, unsigned units);

enum { PSX_VERTEX_COLORS = 0x80 };

static inline unsigned psx_face_bytes(unsigned kind, unsigned flags)
{
    return kind < 5 ? 12 : flags & PSX_VERTEX_COLORS ? 8 : 16;
}
#endif

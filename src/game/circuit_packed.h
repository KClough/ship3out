/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_CIRCUIT_PACKED_H
#define SHIP_GAME_CIRCUIT_PACKED_H
#include "circuit_resources.h"
#include "asset.h"
#include "ship_abort.h"

/* src/psx/pack.py replaces the group headers with a halfword offset
 * table and a final end offset. Four record kinds stay halfword aligned.
 * Textured records end with page, CLUT and three packed UV pairs. */
static const u8 stride[4] = {7, 12, 10, 15};

typedef struct {
    u16 point[3], owner[2];
    u8 flags, rgb[][3];
} Triangle;
_Static_assert(offsetof(Triangle, rgb) == 11, "packed circuit triangle");

static inline void ship_circuit_fix_packed(ShipCircuitResources *resources, const ShipSceneModels *scene,
                                           s16 texture_base)
{
    u16 *data = (u16 *)(void *)resources->triangle_source;
    if (!data) return;
    const Circuit *c = &resources->circuit;
    const unsigned words = resources->triangle_bytes / 2, sections = c->section_count;
    if ((resources->triangle_bytes & 1) || sections >= words || data[0] != sections + 1 ||
        data[sections] != words) abort();
    const ShipTextureStore *textures = scene->textures;
#ifdef SHIP_DS_PACKED
    resources->batches = ship_heap_alloc_rear(ship_active_heap, sections * sizeof *resources->batches);
    if (!resources->batches) abort();
#endif
    unsigned at = data[0];
    for (unsigned i = 0; i < sections; ++i) {
        const unsigned end = data[i + 1];
        if (end < at || end > words) abort();
#ifdef SHIP_DS_PACKED
        ShipCircuitBatch *batch = &resources->batches[i];
        *batch = (ShipCircuitBatch){.triangles = data + at, .resources = resources};
#endif
        while (at < end) {
            if (end - at < stride[0]) abort();
            Triangle *t = (Triangle *)(void *)(data + at);
            const unsigned kind = t->flags >> 6;
            at += stride[kind];
            if (at > end) abort();
            const u32 owner = ship_asset_u32(t->owner);
            if (owner != UINT32_MAX && owner >= scene->owner_count) abort();
#ifdef SHIP_DS_PACKED
            ++batch->count;
            if (owner != UINT32_MAX) batch->has_owners = true;
#endif
            for (unsigned k = 0; k < 3; ++k)
                if (t->point[k] >= c->point_count) abort();
            if (kind & 1) {
                u16 *material = data + at - 5;
                const s16 index = (s16)(material[0] + texture_base);
                if (index < 0 || index >= textures->count || !textures->textures[index]) abort();
                const QuadTextureResource *tex = textures->textures[index];
                material[0] = (t->flags & 4) ? GetTPage(tex->header.component_0_or_depth, 1, tex->pixel_x, tex->pixel_y)
                                            : tex->header.component_1_or_tpage;
                material[1] = tex->header.component_2_or_clut;
                u8 *uv = (u8 *)(material + 2);
                for (unsigned k = 0; k < 3; ++k) {
                    uv[2*k] += tex->u_top_left[0];
                    uv[2*k+1] += tex->v_top_left[0];
                }
                if (textures->mirror) {
                    u16 tmp = material[2]; material[2] = material[3]; material[3] = tmp;
                }
            }
            if (textures->mirror) {
                u16 tmp = t->point[0]; t->point[0] = t->point[1]; t->point[1] = tmp;
                if (kind & 2) for (unsigned k = 0; k < 3; ++k) {
                    u8 channel = t->rgb[0][k]; t->rgb[0][k] = t->rgb[1][k]; t->rgb[1][k] = channel;
                }
            }
        }
    }
}
#endif

/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "circuit_resources.h"
#include "asset.h"
#include "ship_abort.h"
#include <string.h>

/* The PSX archive replaces the section headers with a halfword offset
 * table and a final end offset. All four record kinds stay halfword aligned.
 * Textured records end with page, CLUT and three packed UV pairs. */
static const u8 stride[4] = {7, 12, 10, 15};

typedef struct {
    u16 point[3], owner[2];
    u8 flags, rgb[][3];
} Triangle;
_Static_assert(offsetof(Triangle, rgb) == 11, "packed circuit triangle");

void ship_circuit_fix_triangles(ShipCircuitResources *resources, const ShipSceneModels *scene, s16 texture_base)
{
    u16 *data = (u16 *)(void *)resources->triangle_source;
    if (!data) return;
    const Circuit *c = &resources->circuit;
    const unsigned words = resources->triangle_bytes / 2, sections = c->section_count;
    if ((resources->triangle_bytes & 1) || sections >= words || data[0] != sections + 1 ||
        data[sections] != words) abort();
    const ShipTextureStore *textures = scene->textures;
    unsigned at = data[0];
    for (unsigned i = 0; i < sections; ++i) {
        const unsigned end = data[i + 1];
        if (end < at || end > words) abort();
        while (at < end) {
            if (end - at < stride[0]) abort();
            Triangle *t = (Triangle *)(void *)(data + at);
            const unsigned kind = t->flags >> 6;
            at += stride[kind];
            if (at > end) abort();
            const u32 owner = ship_asset_u32(t->owner);
            if (owner != UINT32_MAX && owner >= scene->owner_count) abort();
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

void ship_circuit_draw_batches(const ShipCircuitResources *resources, unsigned first, unsigned count,
                               ShipRenderer *renderer, u32 frame, unsigned selector, const u32 *seen)
{
    const u16 *data = (const u16 *)(const void *)resources->triangle_source;
    const u16 *p = data + data[first], *end = data + data[first + count];
    const ShipTrackPoint *points = (const ShipTrackPoint *)resources->circuit.points;
    ShipTriangleVertex *v = renderer->triangle_workspace->vertex;
    const u32 x = renderer->translation[0], y = renderer->translation[1], z = renderer->translation[2];
    while (p < end) {
        const Triangle *t = (const Triangle *)(const void *)p;
        const unsigned kind = t->flags >> 6;
        p += stride[kind];
        /* The packer numbers owners in circuit object-list order. Indices
         * fit a signed halfword; FFFFFFFF is the always-visible marker. */
        const unsigned owner = t->owner[0];
        if (owner != UINT16_MAX && !(seen ? ship_circuit_object_seen(seen, owner)
                                         : ship_track_object_stamp(resources->objects[owner]) == frame)) continue;
        /* Preserve untouched colour and UV bytes for subdivision. */
        for (unsigned k = 0; k < 3; ++k) {
            const ShipTrackPoint *point = points + t->point[k];
            psx_translate_point(point, x, y, z, &v[k].x, &v[k].y, &v[k].z);
        }
        /* LWL/LWR gather the three packed channels; the unused fourth
         * byte belongs to the persistent workspace, not the bank. */
        for (unsigned k = 0; k < ((kind & 2) ? 3u : 1u); ++k) {
            u32 packed;
            memcpy(&packed, (const u8 *)t + offsetof(Triangle, flags) + 3*k, sizeof packed);
            ShipPacketWord *word = (ShipPacketWord *)(void *)&v[k].color;
            word->word = (word->word & 0xff000000u) | (packed >> 8);
        }
        u32 texture = UINT32_MAX;
        if (kind & 1) {
            texture = p[-5] | ((u32)p[-4] << 16);
            v[0].uv = p[-3]; v[1].uv = p[-2]; v[2].uv = p[-1];
        }
        ship_renderer_triangle_project(renderer, t->flags, texture, selector);
    }
}

/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "circuit_resources.h"
#include "asset.h"
#include "ship_abort.h"
#include <string.h>

#include "../game/circuit_packed.h"
void ship_circuit_fix_triangles(ShipCircuitResources *resources, const ShipSceneModels *scene, s16 texture_base)
{
    ship_circuit_fix_packed(resources, scene, texture_base);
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

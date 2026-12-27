#ifndef SHIP_TEXTURE_BANK_INTERNAL_H
#define SHIP_TEXTURE_BANK_INTERNAL_H
#include "render_resources.h"
#include "asset.h"
#include "ship_abort.h"
static inline void ship_texture_bank_write(u8 out[12], const ShipTextureStore *textures,
                                           s16 index, bool mirrored)
{
    if (index < 0 || index >= textures->count) abort();
    const QuadTextureResource *texture = textures->textures[index];
    const u8 *uv = (const u8 *)texture + offsetof(QuadTextureResource, u_top_left);
    ship_asset_put16(out + 2, texture->header.component_2_or_clut);
#ifdef SHIP_PSX
    /* GP0 order: UV0/CLUT, UV1/page, UV2/UV3. Keep the 12-byte tile. */
    ship_asset_put16(out + 6, texture->header.component_1_or_tpage);
    const unsigned left = mirrored ? 4 : 0, right = left ^ 4;
    out[0] = uv[left]; out[1] = uv[left + 2];
    out[4] = uv[right]; out[5] = uv[right + 2];
    out[8] = uv[left + 8]; out[9] = uv[left + 10];
    out[10] = uv[right + 8]; out[11] = uv[right + 10];
#else
    ship_asset_put16(out, texture->header.component_1_or_tpage);
    for (unsigned corner = 0; corner < 4; ++corner) {
        unsigned source = (corner ^ (unsigned)mirrored) * 4;
        unsigned target = 4 + corner * 2;
        out[target] = uv[source];
        out[target + 1] = uv[source + 2];
    }
#endif
}
#endif

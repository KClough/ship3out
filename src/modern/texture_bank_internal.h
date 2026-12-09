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
    ship_asset_put16(out, texture->header.component_1_or_tpage);
    ship_asset_put16(out + 2, texture->header.component_2_or_clut);
    const u8 *uv = (const u8 *)texture + offsetof(QuadTextureResource, u_top_left);
    for (unsigned corner = 0; corner < 4; ++corner) {
        unsigned source = (corner ^ (unsigned)mirrored) * 4;
        out[4 + corner * 2] = uv[source];
        out[5 + corner * 2] = uv[source + 2];
    }
}
#endif

/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "texture_store.h"
#include "asset.h"
QuadTextureResource *ship_texture_opaque(void *data, s16 blend)
{
#ifndef SHIP_NO_DISPLAY
    u8 *bytes = data;
    if (!(ship_asset_u32(bytes + 4) & 7))
        for (unsigned i = 0; i < 16; ++i)
            ship_asset_put16(bytes + 20 + i * 2, ship_asset_u16(bytes + 20 + i * 2) | 0x8000);
#endif
    return ship_texture_upload_indexed(data, blend);
}

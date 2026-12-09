/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "texture_bank_internal.h"
void ship_texture_bank_tiles(u8 bank[252], const ShipTextureStore *textures,
    const s16 indices[21], bool mirrored)
{
    for (unsigned i = 0; i < 16; ++i) {
        unsigned source = mirrored ? (i & 12) + 3 - (i & 3) : i;
        ship_texture_bank_write(bank + (i + 5) * 12, textures, indices[source], mirrored);
    }
}

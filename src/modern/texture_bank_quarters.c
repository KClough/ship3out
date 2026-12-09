/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "texture_bank_internal.h"
void ship_texture_bank_quarters(u8 bank[252], const ShipTextureStore *textures,
    const s16 indices[21], bool mirrored)
{
    for (unsigned i = 0; i < 4; ++i) {
        unsigned source = mirrored ? (i & 2) + 1 - (i & 1) : i;
        ship_texture_bank_write(bank + (i + 1) * 12, textures, indices[16 + source], mirrored);
    }
}

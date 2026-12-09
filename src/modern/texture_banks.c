/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "texture_bank_internal.h"
void ship_texture_banks(ShipRenderResources *resources, const ShipTextureStore *textures,
    const s16 (*indices)[21], s16 count, s16 display_buffer)
{
    if (count < 0 || (size_t)count > resources->bank_capacity ||
        display_buffer < 0 || display_buffer >= 2) abort();
    for (s16 i = 0; i < count; ++i) {
        for (unsigned mirror = 0; mirror < 2; ++mirror) {
            u8 *bank = resources->banks[i][mirror].bytes;
            ship_texture_bank_write(bank, textures, indices[i][20], mirror);
            ship_texture_bank_quarters(bank, textures, indices[i], mirror);
            ship_texture_bank_tiles(bank, textures, indices[i], mirror);
        }
    }
    for (unsigned buffer = 0; buffer < 2; ++buffer) {
        resources->quad_buffers[buffer] = ship_heap_alloc_rear(ship_temp_heap, 750 * sizeof(POLY_FT4));
        resources->split_buffers[buffer] = ship_heap_alloc_rear(ship_temp_heap, 190 * sizeof(POLY_FT3));
        if (!resources->quad_buffers[buffer] || !resources->split_buffers[buffer]) abort();
        for (unsigned i = 0; i < 750; ++i) SetPolyFT4(&resources->quad_buffers[buffer][i]);
        for (unsigned i = 0; i < 190; ++i) SetPolyFT3(&resources->split_buffers[buffer][i]);
    }
    resources->quads = resources->quad_buffers[display_buffer];
    resources->split = resources->split_buffers[display_buffer];
}

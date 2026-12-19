#ifndef SHIP_GAME_RENDER_RESOURCES_H
#define SHIP_GAME_RENDER_RESOURCES_H
#include "resources.h"
#include "texture_store.h"
#include "renderer.h"

/* The renderer reads material tables as LE bytes, including on big-endian
 * hosts. Packet arrays instead use the SDK's native link/alignment ABI. */
typedef struct { _Alignas(uint32_t) u8 bytes[252]; } ShipTextureBank;
typedef struct {
    ShipTextureBank (*banks)[2]; size_t bank_capacity;
    POLY_FT4 *quad_buffers[2], *quads;
    POLY_FT3 *split_buffers[2], *split;
} ShipRenderResources;

s16 (*ship_texture_indices(u16 *count))[21];
void ship_texture_banks(ShipRenderResources *resources, const ShipTextureStore *textures,
    const s16 (*indices)[21], s16 count, s16 display_buffer);
void ship_texture_bank_quarters(u8 bank[252], const ShipTextureStore *textures,
    const s16 indices[21], bool mirrored);
void ship_texture_bank_tiles(u8 bank[252], const ShipTextureStore *textures,
    const s16 indices[21], bool mirrored);
#endif

/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "texture_store.h"
#include "resources.h"
#include "asset.h"
#include "ship_abort.h"
void ship_texture_unpack(ShipTextureBatch *batch, const void *data)
{
    const u8 *bytes = data;
    s16 count = (s16)ship_asset_u16(bytes);
    if (count < 0 || (size_t)count > batch->capacity) abort();
    batch->count = count;
    u32 total = 0;
    for (s32 i = 0; i < count; ++i) {
        u32 length = ship_asset_u32(bytes + 4 + i * 4);
        if (length > UINT32_MAX - total) abort();
        total += length;
    }
#ifdef SHIP_NO_DISPLAY
    batch->bank = bytes;
#else
#if defined(SHIP_PSX) || defined(SHIP_DS)
    /* Upload scratch grows from the front until publication. Resident
     * texture descriptors and course data grow from the other end. */
    batch->storage = ship_heap_alloc_front(ship_temp_heap, total ? total : 1);
#else
    batch->storage = malloc(total ? total : 1);
#endif
    if (!batch->storage) abort();
    u32 offset = 0;
    for (s32 i = 0; i < count; ++i) {
        batch->images[i] = batch->storage + offset;
        offset += ship_asset_u32(bytes + 4 + i * 4);
    }
    ship_lzss_decode(bytes + 4 + (u32)count * 4, batch->storage, total);
#endif
}

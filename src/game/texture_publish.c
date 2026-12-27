/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "texture_store.h"
#include "asset.h"
#include "ship_abort.h"

void ship_texture_publish_bank(ShipTextureStore *store, ShipTextureBatch *batch, ShipTextureMode mode)
{
#ifdef SHIP_NO_DISPLAY
    const u8 *lengths = batch->bank + 4;
    ShipLzss stream = SHIP_LZSS_START(lengths + (u32)batch->count * 4);
    u8 image[0x220]; /* Through the pixel rectangle of an 8bpp TIM. */
#endif
    for (s32 i = 0; i < batch->count; ++i) {
#ifdef SHIP_NO_DISPLAY
        u32 length = ship_asset_u32(lengths + i * 4);
        if (length < 8) abort();
        ship_lzss_read(&stream, image, 8);
        u32 type = ship_asset_u32(image + 4) & 7;
        u32 header = type == 0 ? 0x40 : type == 1 ? 0x220 : 8;
        if (length < header) abort();
        ship_lzss_read(&stream, image + 8, header - 8);
        ship_lzss_read(&stream, NULL, length - header);
#else
        u8 *image = batch->images[i];
#endif
        QuadTextureResource *texture = mode == SHIP_TEXTURE_OPAQUE ? ship_texture_opaque(image, 1)
            : ship_texture_load(store, image, 1, mode == SHIP_TEXTURE_ALTERNATE);
        if (texture) {
            if (store->count < 0 || (size_t)store->count >= store->capacity) abort();
            store->textures[store->count] = texture;
            store->count = (s16)((u16)store->count + 1);
        }
    }
#ifdef SHIP_NO_DISPLAY
    ship_lzss_finish(&stream);
    batch->bank = NULL;
#else
#if defined(SHIP_PSX) || defined(SHIP_DS)
    ship_heap_free(ship_temp_heap, (uintptr_t)batch->storage);
#else
    free(batch->storage);
#endif
    batch->storage = NULL;
#endif
}

void ship_texture_publish(ShipTextureStore *store, ShipTextureBatch *batch)
{
    ship_texture_publish_bank(store, batch, SHIP_TEXTURE_NORMAL);
}

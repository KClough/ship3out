/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "texture_store.h"
#include "ship_abort.h"

void ship_texture_publish_alternate(ShipTextureStore *store, ShipTextureBatch *batch)
{
    for (s32 i = 0; i < batch->count; ++i) {
        QuadTextureResource *texture = ship_texture_load(store, batch->images[i], 1, 1);
        if (texture) {
            if (store->count < 0 || (size_t)store->count >= store->capacity) abort();
            store->textures[store->count] = texture;
            store->count = (s16)((u16)store->count + 1);
        }
    }
    free(batch->storage);
    batch->storage = NULL;
}

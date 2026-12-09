/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "texture_store.h"
#include "ship_abort.h"

void ship_effect_textures_load(ShipTextureStore *store, ShipTextureBatch *batch,
                               const void *const banks[4], ShipEffectTextures *textures)
{
    QuadTextureResource **const targets[4] = {
        textures->frames, textures->fades, textures->sparks, &textures->event
    };
    const unsigned counts[4] = {16, 8, 5, 1};
    for (unsigned bank = 0; bank < 4; ++bank) {
        const s16 start = store->count;
        ship_texture_unpack(batch, banks[bank]);
        ship_texture_publish_opaque(store, batch);
        if (start < 0 || (size_t)start + counts[bank] > store->capacity) abort();
        for (unsigned i = counts[bank]; i-- > 0;)
            targets[bank][i] = store->textures[start + counts[bank] - 1 - i];
    }
}

/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "rescue_droid.h"
#include "asset.h"
#include "heap.h"
#include "ship_abort.h"
#include <string.h>

uint8_t *ship_droid_load(ShipTextureStore *textures, ShipTextureBatch *batch, ShipAnimationAssets *assets,
                         EventScript *script, const void *bank, const uint8_t *model,
                         TransformObject *parent, uint16_t *texture_base)
{
    *texture_base = (uint16_t)textures->count;
    ship_texture_unpack(batch, bank);
    uint8_t *const storage = batch->storage;
    ship_texture_publish(textures, batch);
    const uint32_t size = ship_asset_u32(model);
    u8 *copy = ship_heap_alloc_rear(ship_active_heap, size);
    if (!copy) abort();
    memcpy(copy, model + 4, size);
    EventScript *scripts = assets->scripts;
    const size_t capacity = assets->capacity;
    assets->scripts = script;
    assets->capacity = 1;
    ship_animations_load(assets, textures, ship_active_heap, model + 4, copy, size, parent,
                         (s16)*texture_base, false);
    assets->scripts = scripts;
    assets->capacity = capacity;
    return storage;
}

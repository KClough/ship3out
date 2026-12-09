/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "model_instances.h"
#include "texture_store.h"
#include "asset.h"
#include <libgpu.h>
#include "ship_abort.h"

void ship_model_palette_remap(VariableRecordList *list, int16_t base, int16_t target,
                               const ShipTextureStore *store)
{
    static const uint8_t strides[9] = {0,12,24,12,24,20,28,24,36};
    const int32_t count = list->count;
    uint8_t *record = (uint8_t *)list->records;
    for (int32_t i = 0; i < count; ++i) {
        uint8_t kind = record[0];
        if (kind == 2 || kind == 4) {
            int16_t index = (int16_t)ship_asset_u16(record + 2);
            if (index < 0 || (size_t)index >= store->capacity || !store->textures[index]) abort();
            const QuadTextureResource *texture = store->textures[index];
            ship_asset_put16(record + 6, getTPage(0, 1, (uint16_t)texture->pixel_x,
                                                  (int16_t)(uint16_t)texture->pixel_y));
            int16_t slot = (int16_t)(target + ((uint16_t)index - base));
            if (slot < 0 || (size_t)slot >= store->alternate_capacity) abort();
            const TexturePositionPair *position = &store->alternate_palettes[slot];
            uint32_t packed = ((uint32_t)position->palette_y << 6) |
                              (uint32_t)((int16_t)position->palette_x >> 4);
            ship_asset_put16(record + 4, (uint16_t)packed);
            record[1] |= 4;
        }
        record += kind < sizeof strides ? strides[kind] : 0;
    }
}

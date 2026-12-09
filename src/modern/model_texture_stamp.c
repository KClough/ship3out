/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "model_instances.h"
#include "asset.h"
#include <libgpu.h>
#include "ship_abort.h"

int32_t ship_model_texture_stamp(VariableRecordList *list, int16_t flag, uint32_t control, uint16_t base,
                                 const QuadTextureResource *const *textures, size_t texture_count)
{
    static const uint8_t sizes[9] = {0, 12, 24, 12, 24, 20, 28, 24, 36};
    int32_t selector = ((int32_t)control / 6) & 15;
    if (flag) {
        if (!(control & 4))
            return 0;
        selector = -1;
    }
    const int16_t index = (int16_t)(selector + base);
    uint8_t *record = (uint8_t *)list->records;
    for (int32_t i = 0; i < list->count; ++i) {
        const uint8_t kind = record[0];
        if (kind == 2 || kind == 4) {
            if (index < 0 || (size_t)index >= texture_count || !textures[index])
                abort(); /* retail reads past or through an empty DAT_801a4b90 slot */
            const QuadTextureResource *texture = textures[index];
            ship_asset_put16(record + 2, (uint16_t)index);
            record[1] = 4;
            ship_asset_put16(record + 4, (uint16_t)texture->header.component_2_or_clut);
            ship_asset_put16(record + 6, GetTPage(texture->header.component_0_or_depth, 1, texture->pixel_x,
                                                  texture->pixel_y));
        }
        record += kind < 9 ? sizes[kind] : 0;
    }
    return 1;
}

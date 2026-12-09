/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "model_instances.h"
#include "asset.h"
#include "ship_abort.h"

static const QuadTextureResource *texture_at(const QuadTextureResource *const *textures, size_t count,
                                             int16_t index)
{
    if (index < 0 || (size_t)index >= count || !textures[index])
        abort(); /* retail reads past or through an empty DAT_801a4b90 slot */
    return textures[index];
}

void ship_model_texture_rebase(VariableRecordList *list, int16_t source, int16_t destination,
                               const QuadTextureResource *const *textures, size_t texture_count)
{
    static const uint8_t sizes[9] = {0, 12, 24, 12, 24, 20, 28, 24, 36};
    const int32_t count = list->count;
    uint8_t *record = (uint8_t *)list->records;
    for (int32_t i = 0; i < count; ++i) {
        const uint8_t kind = record[0];
        if (kind == 2 || kind == 4) {
            const QuadTextureResource *from = texture_at(textures, texture_count, source);
            ship_asset_put16(record + 2, (uint16_t)source);
            const uint16_t u = ship_asset_u16(from->u_top_left), v = ship_asset_u16(from->v_top_left);
            ship_asset_put16(record + 4, from->header.component_2_or_clut);
            ship_asset_put16(record + 6, from->header.component_1_or_tpage);
            const QuadTextureResource *to = texture_at(textures, texture_count, destination);
            const uint16_t to_u = ship_asset_u16(to->u_top_left), to_v = ship_asset_u16(to->v_top_left);
            for (unsigned b = 0; b < (kind == 2 ? 6u : 8u); ++b)
                record[8 + b] = (uint8_t)((b & 1 ? v : u) + record[8 + b] - (b & 1 ? to_v : to_u));
        }
        record += kind < 9 ? sizes[kind] : 0;
    }
}

/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "event_retarget.h"
#include "asset.h"

#include <stdint.h>
#include "ship_abort.h"

/* The retail sum is truncated to 16 bits and then used as a table index;
 * valid callers provide a wrapped value that names a real table entry. */
static int32_t retarget_index(uint16_t base, int16_t value)
{
    const uint16_t wrapped = (uint16_t)(base + (uint16_t)value);
    return wrapped <= INT16_MAX ? (int32_t)wrapped : (int32_t)wrapped - 65536;
}

/* Origin halfwords are two independent bytes in the resource, not aligned
 * native u16 fields. Read each coordinate's inputs before storing its byte. */
static void retarget_uv(uint8_t *record, const QuadTextureResource *from,
                        const QuadTextureResource *to, unsigned count)
{
    for (unsigned coordinate = 0; coordinate < count; ++coordinate) {
        const uint8_t *from_origin = (coordinate & 1) ? from->v_top_left : from->u_top_left;
        const uint8_t *to_origin = (coordinate & 1) ? to->v_top_left : to->u_top_left;
        const uint16_t from_value = ship_asset_u16(from_origin);
        const uint8_t source_uv = record[8 + coordinate];
        const uint16_t to_value = ship_asset_u16(to_origin);
        const uint16_t shifted = (uint16_t)(to_value + (uint16_t)(source_uv - from_value));
        record[8 + coordinate] = (uint8_t)shifted;
    }
}

void ship_event_retarget(VariableRecordList *list, const ShipTextureStore *textures,
                         uint16_t texture_base, int16_t source, int16_t destination)
{
    const uint16_t source_bits = (uint16_t)(texture_base + (uint16_t)source);
    const uint16_t destination_bits = (uint16_t)(texture_base + (uint16_t)destination);
    QuadTextureResource *from =
        textures->textures[retarget_index(texture_base, source)];
    QuadTextureResource *to =
        textures->textures[retarget_index(texture_base, destination)];
    uint8_t *record = (uint8_t *)list->records;
    const int32_t count = list->count;

    for (int32_t i = 0; i < count; ++i) {
        switch (record[0]) {
        case 1:
        case 3:
            record += 0xc;
            break;
        case 5:
            record += 0x14;
            break;
        case 2:
            if (ship_asset_u16(record + 2) == source_bits) {
                retarget_uv(record, from, to, 6);
                ship_asset_put16(record + 4, (uint16_t)to->header.component_2_or_clut);
                const uint16_t page = (uint16_t)to->header.component_1_or_tpage;
                ship_asset_put16(record + 2, destination_bits);
                ship_asset_put16(record + 6, page);
            }
            record += 0x18;
            break;
        case 4:
            if (ship_asset_u16(record + 2) == source_bits) {
                retarget_uv(record, from, to, 8);
                ship_asset_put16(record + 4, (uint16_t)to->header.component_2_or_clut);
                const uint16_t page = (uint16_t)to->header.component_1_or_tpage;
                ship_asset_put16(record + 2, destination_bits);
                ship_asset_put16(record + 6, page);
            }
            /* fall through */
        case 7:
            record += 0x18;
            break;
        case 6:
            record += 0x1c;
            break;
        case 8:
            if (ship_asset_u16(record + 2) == source_bits) {
                retarget_uv(record, from, to, 8);
                ship_asset_put16(record + 4, (uint16_t)to->header.component_2_or_clut);
                const uint16_t page = (uint16_t)to->header.component_1_or_tpage;
                ship_asset_put16(record + 2, destination_bits);
                ship_asset_put16(record + 6, page);
            }
            record += 0x24;
            break;
        default:
            abort();
        }
    }
}

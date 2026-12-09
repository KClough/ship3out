/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "event_reroute.h"

#include "ship_abort.h"

#include "asset.h"

/* Retail sentinel: this palette index disables the source/destination side. */
#define REROUTE_INDEX_NONE 0x04d2

/* Retail adds the base as unsigned16 and uses the low 16 bits as signed16. */
static uint16_t reroute_bits(uint16_t texture_base, int16_t index)
{
    return (uint16_t)((uint16_t)index + texture_base);
}

static int16_t reroute_signed(uint16_t bits)
{
    int32_t value = bits;
    if ((bits & 0x8000u) != 0) value -= 0x10000;
    return (int16_t)value;
}

void ship_event_reroute(VariableRecordList *list, const ShipTextureStore *textures,
                        uint16_t texture_base, int16_t source, int16_t destination,
                        int16_t display_page, uint8_t track_kind)
{
    /* Retail computes both wrapped indices before the sentinel branches. */
    const uint16_t from_bits = reroute_bits(texture_base, source);
    const uint16_t to_bits = reroute_bits(texture_base, destination);
    const int16_t from_index = reroute_signed(from_bits);
    const int16_t to_index = reroute_signed(to_bits);
    QuadTextureResource *from = NULL;
    QuadTextureResource *to = NULL;
    const int32_t count = list->count;

    if (source != REROUTE_INDEX_NONE) from = textures->textures[from_index];
    if (destination != REROUTE_INDEX_NONE) to = textures->textures[to_index];

    /* display_page only selects the mirrored bank, not a raw page value. */
    const uint16_t source_page = display_page != 0 ? 0x130u : 0x120u;
    const uint16_t destination_page = display_page != 0 ? 0x134u : 0x124u;

    /* Retail write order matters when table entries share a resource. */
    if (source != REROUTE_INDEX_NONE) from->header.component_1_or_tpage = (int16_t)source_page;
    if (destination != REROUTE_INDEX_NONE) to->header.component_1_or_tpage = (int16_t)destination_page;
    if (textures->current_a != -1) {
        textures->textures[textures->current_a]->header.component_1_or_tpage = (int16_t)source_page;
    }
    if (textures->current_b != -1) {
        textures->textures[textures->current_b]->header.component_1_or_tpage =
            (int16_t)destination_page;
    }

    uint8_t *record = (uint8_t *)list->records;
    if (count > 0) {
        for (int32_t i = 0; i < count; ++i) {
            const uint8_t type = record[0];
            switch (type) {
            case 1:
            case 3:
                record += 12;
                break;
            case 5:
                record += 20;
                break;
            case 2:
            case 4:
                if (source != REROUTE_INDEX_NONE && ship_asset_u16(record + 2) == from_bits) {
                    ship_asset_put16(record + 6, (uint16_t)from->header.component_1_or_tpage);
                } else if (destination != REROUTE_INDEX_NONE
                           && ship_asset_u16(record + 2) == to_bits) {
                    ship_asset_put16(record + 6, (uint16_t)to->header.component_1_or_tpage);
                }
                record += 24;
                break;
            case 7:
                record += 24;
                break;
            case 6:
                if (source != REROUTE_INDEX_NONE && record[15] == 0x43) {
                    ship_asset_put16(record + 2, (uint16_t)from->header.component_1_or_tpage);
                } else if (destination != REROUTE_INDEX_NONE && record[15] == 0x84) {
                    ship_asset_put16(record + 2, (uint16_t)to->header.component_1_or_tpage);
                }
                record += 28;
                break;
            case 8: {
                const uint16_t raw_index = ship_asset_u16(record + 2);
                const int16_t record_index = reroute_signed(raw_index);
                if (source != REROUTE_INDEX_NONE && raw_index == from_bits) {
                    ship_asset_put16(record + 6, (uint16_t)from->header.component_1_or_tpage);
                } else if (destination != REROUTE_INDEX_NONE && raw_index == to_bits) {
                    ship_asset_put16(record + 6, (uint16_t)to->header.component_1_or_tpage);
                } else if (record_index == textures->current_b && track_kind == 6) {
                    ship_asset_put16(record + 6,
                                     (uint16_t)textures->textures[record_index]
                                         ->header.component_1_or_tpage);
                } else if (record_index == textures->current_a && track_kind == 6) {
                    ship_asset_put16(record + 6,
                                     (uint16_t)textures->textures[record_index]
                                         ->header.component_1_or_tpage);
                }
                record += 36;
                break;
            }
            default:
                /* Retail reports a bad polygon and continues; the native
                 * contract accepts only types 1..8, so fail visibly instead
                 * of inventing a success path or a partial-list result. */
                abort();
            }
        }
    }
}

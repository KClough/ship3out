/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "circuit_resources.h"
#include "asset.h"
#include "ship_abort.h"
#include <string.h>

void ship_circuit_config_load(u8 config[SHIP_CIRCUIT_CONFIG_BYTES],
                              u8 entries[SHIP_CIRCUIT_ENTRIES_BYTES], const u8 *mirror)
{
    const u32 selector = ship_asset_u32(config + offsetof(CircuitConfigWire, fixup_word_index));
    if (selector > (SHIP_CIRCUIT_CONFIG_BYTES - 16) / 4) abort();
    ship_asset_put32(config + offsetof(CircuitConfigWire, retail_entry_index), 0);
    ship_asset_put32(config + offsetof(CircuitConfigWire, retail_entry), 0);
    ship_asset_put32(config + 12 + selector * 4, 4);
    ship_asset_put32(config + offsetof(CircuitConfigWire, entry_b_mode), 0);
    ship_asset_put32(config + offsetof(CircuitConfigWire, route_camera_gate), 0);

    const u8 *source = ship_archive_entry(0);
    memcpy(config, source, SHIP_CIRCUIT_CONFIG_BYTES);
    memcpy(entries, source + SHIP_CIRCUIT_CONFIG_BYTES, SHIP_CIRCUIT_ENTRIES_BYTES);
    ship_archive_next();
    if (*mirror) {
        for (unsigned i = 0; i < 128; ++i) {
            u8 *entry = entries + i * 0xe8;
            ship_asset_put32(entry + 0x0c, 0u - ship_asset_u32(entry + 0x0c));
            ship_asset_put32(entry + 0x1c, 0u - ship_asset_u32(entry + 0x1c));
        }
    }
}

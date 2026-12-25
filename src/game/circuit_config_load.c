/* Game-code notice: src/game/UPSTREAM_NOTICE. */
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
    source += SHIP_CIRCUIT_CONFIG_BYTES;
#if defined(SHIP_PSX) || defined(SHIP_DS)
    /* Skip unused fields while the archive is live; never stage the full table. */
    for (unsigned i = 0; i < CIRCUIT_ENTRY_COUNT; ++i, source += CIRCUIT_ENTRY_WIRE_BYTES) {
        u8 *entry = entries + i * sizeof(CircuitEntry);
        memcpy(entry + offsetof(CircuitEntry, position_mode), source + 0x08, 16);
        memcpy(entry + offsetof(CircuitEntry, unknown_1c), source + 0x1c, 4);
        memcpy(entry + offsetof(CircuitEntry, blend), source + 0x2c, 24);
        memcpy(entry + offsetof(CircuitEntry, duration), source + 0xe0, 8);
    }
#else
    memcpy(entries, source, SHIP_CIRCUIT_ENTRIES_BYTES);
#endif
    ship_archive_next();
    if (*mirror) {
        for (unsigned i = 0; i < CIRCUIT_ENTRY_COUNT; ++i) {
            u8 *entry = entries + i * sizeof(CircuitEntry);
            u8 *x = entry + offsetof(CircuitEntry, position_x);
            u8 *other = entry + offsetof(CircuitEntry, unknown_1c);
            ship_asset_put32(x, 0u - ship_asset_u32(x));
            ship_asset_put32(other, 0u - ship_asset_u32(other));
        }
    }
}

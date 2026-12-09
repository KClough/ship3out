/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "event_core.h"
#include "asset.h"

uint32_t ship_event_operation(const uint8_t *stream, int16_t index, uint32_t words[4])
{
    const uint32_t op = stream[index];
    const uint8_t *payload = stream + (int16_t)(index + 1);
    for (unsigned i = 0; i < 4; ++i)
        words[i] = ship_asset_u32(payload + i * 4);
    return op;
}

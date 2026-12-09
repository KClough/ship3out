#ifndef SHIP_MODERN_ASSET_H
#define SHIP_MODERN_ASSET_H
#include <stdint.h>

/* Fixed-width asset/GP0 words, including the mixed-endian model dialects.
 * These operations neither require
 * alignment nor reinterpret serialized pointers as host objects. Native game
 * scalars and struct fields remain host-endian outside these boundaries. */
static inline uint16_t ship_asset_u16(const void *data)
{
    const uint8_t *bytes = data;
    uint16_t value = bytes[0];
    value |= (uint16_t)bytes[1] << 8;
    return value;
}
static inline uint32_t ship_asset_u32(const void *data)
{
    const uint8_t *bytes = data;
    uint32_t value = bytes[0] | ((uint32_t)bytes[1] << 8);
    value |= (uint32_t)bytes[2] << 16;
    value |= (uint32_t)bytes[3] << 24;
    return value;
}
static inline uint16_t ship_asset_be16(const void *data)
{
    const uint8_t *bytes = data;
    return ((uint16_t)bytes[0] << 8) | bytes[1];
}
static inline uint32_t ship_asset_be32(const void *data)
{
    const uint8_t *bytes = data;
    return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) |
           ((uint32_t)bytes[2] << 8) | bytes[3];
}
static inline void ship_asset_put16(void *data, uint16_t value)
{
    uint8_t *bytes = data;
    bytes[0] = value;
    bytes[1] = value >> 8;
}
static inline void ship_asset_put32(void *data, uint32_t value)
{
    uint8_t *bytes = data;
    bytes[0] = value;
    bytes[1] = value >> 8;
    bytes[2] = value >> 16;
    bytes[3] = value >> 24;
}
#endif

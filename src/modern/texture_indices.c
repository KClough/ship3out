/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "render_resources.h"
#include "asset.h"
#include "ship_abort.h"
s16 (*ship_texture_indices(u16 *count))[21]
{
    u8 *source = ship_archive_entry(1);
    u32 bytes = ship_archive_entry_size();
    ship_archive_next();
    if (!source || bytes % 42 || bytes / 42 > (u32)UINT16_MAX - *count) abort();
    s16 (*out)[21] = (s16 (*)[21])source;
    for (u32 row = 0; row < bytes / 42; ++row)
        for (unsigned col = 0; col < 21; ++col)
            out[row][col] = (s16)ship_asset_be16(source + row * 42 + col * 2);
    *count += bytes / 42;
    return out;
}

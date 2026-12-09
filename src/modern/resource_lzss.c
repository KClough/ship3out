/* Derived from ag3-decomp (80115b1c); game-code notice: src/modern/UPSTREAM_NOTICE.
 * Flag bit 1: an 8-bit literal. Flag bit 0: a 13-bit window offset (0 ends
 * the stream) and a 4-bit length, copying length + 3 bytes. Bits are read
 * most significant first; window writes start at 1. Retail took the window
 * from the temp heap and wrote without bounds. */
#include "resources.h"
#include "ship_abort.h"

typedef struct {
    const u8 *src;
    u32 byte, mask;
} Bits;

static u32 bits(Bits *in, u32 count)
{
    u32 value = 0;
    while (count--) {
        if (in->mask == 0x80) in->byte = *in->src++;
        value = value << 1 | ((in->byte & in->mask) != 0);
        in->mask = in->mask == 1 ? 0x80 : in->mask >> 1;
    }
    return value;
}

void ship_lzss_decode(const u8 *src, u8 *dst, size_t size)
{
    u8 window[0x2000] = {0};
    Bits in = {src, 0, 0x80};
    size_t out = 0;
    u32 pos = 1;
    for (;;) {
        if (bits(&in, 1)) {
            if (out == size) abort();
            dst[out++] = window[pos] = (u8)bits(&in, 8);
            pos = (pos + 1) & 0x1fff;
            continue;
        }
        const u32 offset = bits(&in, 13);
        if (offset == 0) break;
        const u32 length = bits(&in, 4) + 3;
        if (length > size - out) abort();
        for (u32 i = 0; i < length; ++i) {
            dst[out++] = window[pos] = window[(offset + i) & 0x1fff];
            pos = (pos + 1) & 0x1fff;
        }
    }
    if (out != size) abort();
}

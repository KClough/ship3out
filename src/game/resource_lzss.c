/* Derived from ag3-decomp (80115b1c); game-code notice: src/game/UPSTREAM_NOTICE.
 * Flag bit 1: an 8-bit literal. Flag bit 0: a 13-bit window offset (0 ends
 * the stream) and a 4-bit length, copying length + 3 bytes. Bits are read
 * most significant first; window writes start at 1. Retail took the window
 * from the temp heap and wrote without bounds. */
#include "resources.h"
#include "ship_abort.h"

static u32 bits(ShipLzss *in, u32 count)
{
    u32 value = 0;
    while (count--) {
        if (in->mask == 0x80) {
#ifdef SHIP_DS
            if (in->src == in->end) {
                const u32 n = in->unread < SHIP_ARCHIVE_CHUNK ? in->unread : SHIP_ARCHIVE_CHUNK;
                if (!n || fread(in->input, 1, n, in->file) != n) abort();
                in->unread -= n;
                in->src = in->input;
                in->end = in->input + n;
            }
#endif
            in->byte = *in->src++;
        }
        value = value << 1 | ((in->byte & in->mask) != 0);
        in->mask = in->mask == 1 ? 0x80 : in->mask >> 1;
    }
    return value;
}

void ship_lzss_read(ShipLzss *in, u8 *dst, size_t size)
{
    while (size) {
        if (!in->remaining) {
            if (bits(in, 1)) {
                u8 literal = (u8)bits(in, 8);
                in->window[in->pos] = literal;
                in->pos = (in->pos + 1) & 0x1fff;
                if (dst) *dst++ = literal;
                --size;
                continue;
            }
            in->offset = bits(in, 13);
            if (!in->offset) abort();
            in->remaining = bits(in, 4) + 3;
        }
        /* A read can end in the middle of an overlapping copy. */
        u32 n = size < in->remaining ? (u32)size : in->remaining;
        for (u32 i = 0; i < n; ++i) {
            u8 byte = in->window[(in->offset + i) & 0x1fff];
            in->window[in->pos] = byte;
            in->pos = (in->pos + 1) & 0x1fff;
            if (dst) *dst++ = byte;
        }
        in->offset += n;
        in->remaining -= n;
        size -= n;
    }
}

void ship_lzss_finish(ShipLzss *in)
{
    if (in->remaining || bits(in, 1) || bits(in, 13)) abort();
}

void ship_lzss_decode(const u8 *src, u8 *dst, size_t size)
{
    ShipLzss in = SHIP_LZSS_START(src);
    ship_lzss_read(&in, dst, size);
    ship_lzss_finish(&in);
}

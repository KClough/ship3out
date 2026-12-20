/* Disc archives are consumed backwards. Group adjacent small entries into
 * one CD command; stream larger LZSS inputs forwards through the same window. */
#include "archive_psx.h"
#include "asset.h"
#include "ship_abort.h"
#include <string.h>

enum { GROUP = 16 * SHIP_FILE_SECTOR, PREFIX = 4 };
static ShipFile *disc;
static u8 *window;
static u32 first, limit, capacity;

void ship_archive_open(ShipFiles *files, const char *path)
{
    ship_archive_close();
    disc = ship_file_open(files, path, NULL);
    if (!disc || disc->size < 0x58) abort();
    u8 *header = malloc(SHIP_FILE_SECTOR);
    if (!header || !ship_file_read(disc, header, 1)) abort();
    const u32 count = ship_asset_u32(header + 0x50);
    if (!count || count > (disc->size - 0x58) / 12) abort();
    const u32 sectors = (0x58 + count * 12 - 1) / SHIP_FILE_SECTOR + 1;
    if (sectors > 1) {
        header = realloc(header, sectors * SHIP_FILE_SECTOR);
        if (!header || !ship_file_read(disc, header + SHIP_FILE_SECTOR, sectors - 1)) abort();
    }
    for (u32 i = 0; i < count; ++i) {
        const u8 *entry = header + 0x58 + i * 12;
        const u32 offset = ship_asset_u32(entry), packed = ship_asset_u32(entry + 8);
        if (offset > disc->size || packed > disc->size - offset) abort();
    }
    ship_archive = (ShipArchive){.file = header, .toc = header + 0x58, .count = count, .next = count - 1};
}

void psx_archive_release(void)
{
    if (disc) ship_file_close(disc);
    disc = NULL;
    if (window) ship_heap_free(ship_temp_heap, (uintptr_t)window);
    window = NULL;
    first = limit = capacity = 0;
}

void psx_archive_advance(void)
{
    if (!ship_archive.next) {
        psx_archive_release();
        return;
    }
    /* Texture banks (including repeated class uploads), images, SPU
     * samples and wire records are all consumed before advance. */
    while (ship_archive.owned_count)
        free(ship_archive.owned[--ship_archive.owned_count]);
    if (capacity > GROUP) {
        ship_heap_free(ship_temp_heap, (uintptr_t)window);
        window = NULL;
        capacity = 0;
    }
}

static void read_window(u32 start, u32 bytes)
{
    disc->offset = start;
    const u32 sectors = bytes / SHIP_FILE_SECTOR;
    if (ship_file_read(disc, window + PREFIX, sectors) != sectors) abort();
    first = start;
    limit = start + bytes;
}

static void decode(u8 *source, u32 end, u8 *dst, u32 size)
{
    ShipLzss stream = SHIP_LZSS_START(source);
    while (limit < end) {
        const u32 left = window + PREFIX + GROUP - stream.src;
        /* A literal spends 9 bits per output byte. A copy spends 18 for
         * at least three bytes, except the last token can straddle a call.
         * Reserve two bytes for that token; carry at most three unread
         * bytes before the aligned DMA area. The bit cursor stays live. */
        if (left > 3) {
            const u32 n = (left - 2) * 8 / 9;
            if (n >= size) break;
            ship_lzss_read(&stream, dst, n);
            dst += n;
            size -= n;
        } else {
            memcpy(window + PREFIX - left, stream.src, left);
            stream.src = window + PREFIX - left;
            read_window(limit, end - limit < GROUP ? end - limit : GROUP);
        }
    }
    ship_lzss_read(&stream, dst, size);
    ship_lzss_finish(&stream);
}

void *psx_archive_entry(const u8 *entry, u8 *destination)
{
    const u32 offset = ship_asset_u32(entry), size = ship_asset_u32(entry + 4);
    const u32 packed = ship_asset_u32(entry + 8);
    const u32 start = offset / SHIP_FILE_SECTOR * SHIP_FILE_SECTOR;
    const u32 end = (offset + packed + SHIP_FILE_SECTOR - 1) / SHIP_FILE_SECTOR * SHIP_FILE_SECTOR;
    if (!window || start < first || end > limit) {
        /* Only stored entries need a contiguous source (e.g. texture banks
         * unpacked several times before advance). Never grow via realloc:
         * the previous window's bytes are dead. */
        const u32 bytes = size == packed && end - start > GROUP ? end - start : GROUP;
        if (capacity != bytes) {
            if (window) ship_heap_free(ship_temp_heap, (uintptr_t)window);
            window = ship_heap_alloc_front(ship_temp_heap, PREFIX + bytes);
            if (!window) abort();
            capacity = bytes;
        }
        if (end - start > bytes) read_window(start, bytes);
        else if (end > bytes) read_window(end - bytes, bytes);
        else read_window(0, end);
    }
    u8 *source = window + PREFIX + (offset - first);
    if (packed != size) decode(source, end, destination, size);
    else if (!destination) return source;
    else memcpy(destination, source, size);
    return destination;
}

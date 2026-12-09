/* Native archive reader. Replaces retail's temp-heap resource cursor:
 * 8014b830 (entry), 8014bc30 (size), 8014b96c/8014bb94 (advance and
 * release) and 8014bb7c (count). See resources.h. */
#include "resources.h"
#include "asset.h"
#include "ship_abort.h"
#include <stdbool.h>
#include <string.h>

ShipArchive ship_archive;

static void *own(size_t bytes)
{
    ShipArchive *a = &ship_archive;
    if (a->owned_count == a->owned_capacity) {
        a->owned_capacity = a->owned_capacity ? a->owned_capacity * 2 : 64;
        a->owned = realloc(a->owned, a->owned_capacity * sizeof *a->owned);
        if (!a->owned) abort();
    }
    void *block = calloc(1, bytes ? bytes : 1);
    if (!block) abort();
    return a->owned[a->owned_count++] = block;
}

void ship_archive_close(void)
{
    ShipArchive *a = &ship_archive;
    for (size_t i = 0; i < a->owned_count; ++i) free(a->owned[i]);
    free(a->owned);
    free(a->file);
    *a = (ShipArchive){0};
}

void ship_archive_view(const void *base, const void *toc, u32 count, u32 next)
{
    ship_archive_close();
    ship_archive.base = base;
    ship_archive.toc = toc;
    ship_archive.count = count;
    ship_archive.next = next;
}

u32 ship_archive_count(void)
{
    return ship_archive.count;
}

u32 ship_archive_entry_size(void)
{
    if (!ship_archive.toc) abort();
    if (ship_archive.next == UINT32_MAX) return 0;
    return ship_asset_u32(ship_archive.toc + ship_archive.next * 12 + 4);
}

void *ship_archive_entry_capacity(s32 mode, u32 capacity)
{
    const ShipArchive *a = &ship_archive;
    if (!a->toc) abort();
    if (a->next == UINT32_MAX) return NULL;
    const u8 *entry = a->toc + a->next * 12;
    const u8 *source = a->base + ship_asset_u32(entry);
    const u32 size = ship_asset_u32(entry + 4);
    const bool packed = size != ship_asset_u32(entry + 8);
    const u32 bytes = size > capacity ? size : capacity;
    u8 *buffer;
    if (mode != 0) {
        buffer = ship_heap_alloc_rear(ship_temp_heap, bytes);
        if (!buffer) abort();
    } else if (packed || capacity > size) {
        buffer = own(bytes);
    } else {
        return (void *)source;
    }
    if (packed) ship_lzss_decode(source, buffer, size);
    else memcpy(buffer, source, size);
    return buffer;
}

void *ship_archive_entry(s32 mode)
{
    return ship_archive_entry_capacity(mode, 0);
}

void ship_archive_next(void)
{
    if (!ship_archive.toc) abort();
    if (ship_archive.next != UINT32_MAX) --ship_archive.next;
}

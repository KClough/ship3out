/* Native archive reader. Replaces retail's temp-heap resource cursor:
 * 8014b830 (entry), 8014bc30 (size), 8014b96c/8014bb94 (advance and
 * release) and 8014bb7c (count). See resources.h. */
#include "resources.h"
#include "asset.h"
#include "ship_abort.h"
#include <stdbool.h>
#include <string.h>
#ifdef SHIP_PSX
#include "archive_psx.h"
#endif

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

#ifdef SHIP_DS
static void release_entry(ShipArchive *a, bool closing)
{
    if (a->borrowed) {
        ship_heap_free(ship_temp_heap, (uintptr_t)a->borrowed);
        a->borrowed = NULL;
    }
    if (closing || !a->next) {
        ship_file_close(a->reader);
        a->reader = NULL;
    }
}

static void read_entry(FILE *file, const u8 *entry, u8 *dst, u32 size)
{
    const u32 packed = ship_asset_u32(entry + 8);
    if (fseek(file, ship_asset_u32(entry), SEEK_SET)) abort();
    if (packed == size) {
        if (fread(dst, 1, size, file) != size) abort();
        return;
    }
    /* Decode directly into the final allocation, not a second copy of
     * the scenery bank alongside its compressed input. */
    ShipLzss stream = SHIP_LZSS_START(NULL);
    stream.file = file;
    stream.unread = packed;
    stream.input = ship_heap_alloc_front(ship_temp_heap, packed < SHIP_ARCHIVE_CHUNK ? packed : SHIP_ARCHIVE_CHUNK);
    if (!stream.input) abort();
    ship_lzss_read(&stream, dst, size);
    ship_lzss_finish(&stream);
    ship_heap_free(ship_temp_heap, (uintptr_t)stream.input);
}
#endif

void ship_archive_close(void)
{
    ShipArchive *a = &ship_archive;
#ifdef SHIP_PSX
    if (a->file) psx_archive_release();
#elif defined(SHIP_DS)
    if (a->reader) release_entry(a, true);
#endif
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
    ShipArchive *a = &ship_archive;
    if (!a->toc) abort();
    if (a->next == UINT32_MAX) return NULL;
    const u8 *entry = a->toc + a->next * 12;
    const u32 size = ship_asset_u32(entry + 4);
    const bool packed = size != ship_asset_u32(entry + 8);
    const u32 bytes = size > capacity ? size : capacity;
    u8 *buffer;
    if (mode != 0) {
        buffer = ship_heap_alloc_rear(ship_temp_heap, bytes);
        if (!buffer) abort();
#ifdef SHIP_PSX
    } else if (a->file) {
        /* Stored entries borrow the CD window until advance. Keep the last
         * entry independently: NFE's text lines point into it in the menu. */
        buffer = packed || capacity > size || !a->next ? own(bytes) : NULL;
#elif defined(SHIP_DS)
    } else if (a->reader) {
        /* The last entry backs menu lines after the cursor is exhausted. */
        if (!a->next || capacity > size) buffer = own(bytes);
        else {
            if (a->borrowed) return a->borrowed;
            buffer = ship_heap_alloc_front(ship_temp_heap, bytes);
            if (!buffer) abort();
            a->borrowed = buffer;
        }
#endif
    } else if (packed || capacity > size) {
        buffer = own(bytes);
    } else {
        return (void *)(a->base + ship_asset_u32(entry));
    }
#ifdef SHIP_PSX
    if (a->file) return psx_archive_entry(entry, buffer);
#elif defined(SHIP_DS)
    if (a->reader) {
        read_entry(a->reader->stream, entry, buffer, size);
        return buffer;
    }
#endif
    const u8 *source = a->base + ship_asset_u32(entry);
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
#ifdef SHIP_PSX
    if (ship_archive.file && ship_archive.next != UINT32_MAX) psx_archive_advance();
#elif defined(SHIP_DS)
    if (ship_archive.reader) release_entry(&ship_archive, false);
#endif
    if (ship_archive.next != UINT32_MAX) --ship_archive.next;
}

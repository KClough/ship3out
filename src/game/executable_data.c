#include "executable_data.h"
#include "asset.h"
#include "ship_abort.h"
#include <string.h>
#ifdef SHIP_PSX
#include "psx_language.h"
#endif

/* PS-X EXE: 2048-byte header, "PS-X EXE" magic, text address at 0x18 and
 * text size (a whole number of sectors) at 0x1c. */
#ifdef SHIP_DS
#include "heap.h"
#include <stdio.h>
/* The DS keeps only the spans of the image that are ever read (measured on a
 * PC through the menus and a race: embedded assets and the data tables); the
 * code between them is never data. A read outside them aborts loudly. */
/* Language selectors can run again in the menu. Keep their bounded source
 * (including the alternate table's trailing bytes) independently of the
 * startup banks, whose original contiguous views expire after upload. */
enum { DS_BOOT = 2, DS_BANKS, DS_SPANS };
static const uint32_t ds_span_start[DS_SPANS] = {0x80048004u, 0x8016c000u, 0x80053ddcu, 0x80033000u};
static uint32_t ds_span_end[DS_SPANS] = {0x80053ddcu, 0, 0x800d1000u, 0x80053ddcu};
static uint8_t *ds_span[DS_SPANS];

bool ship_executable_load(ShipExecutableData *data, ShipFiles *files, const char *path)
{
    *data = (ShipExecutableData){0};
    ShipFile *file = ship_file_open(files, path, NULL);
    if (!file) return false;
    uint8_t sector[SHIP_FILE_SECTOR];
    bool ok = ship_file_read(file, sector, 1) == 1 && !memcmp(sector, "PS-X EXE", 8);
    const uint32_t base = ok ? ship_asset_u32(sector + 0x18) : 0;
    const uint32_t size = ok ? ship_asset_u32(sector + 0x1c) : 0;
    ok = ok && size && size % SHIP_FILE_SECTOR == 0 && size <= UINT32_MAX - base &&
         file->size >= SHIP_FILE_SECTOR && size <= file->size - SHIP_FILE_SECTOR &&
         base <= ds_span_start[DS_BANKS] && base + size > ds_span_start[1];
    ds_span_end[1] = base + size;
    for (unsigned i = 0; ok && i < DS_BOOT; ++i) {
        ok = (ds_span[i] = malloc(ds_span_end[i] - ds_span_start[i])) != NULL;
    }
    for (unsigned i = DS_BOOT; ok && i < DS_SPANS; ++i) {
        ds_span[i] = ship_heap_alloc_front(ship_temp_heap, ds_span_end[i] - ds_span_start[i]);
        ok = ds_span[i] != NULL;
    }
    for (uint32_t at = 0; ok && at < size; at += SHIP_FILE_SECTOR) {
        ok = ship_file_read(file, sector, 1) == 1;
        for (unsigned i = 0; ok && i < DS_SPANS; ++i) {
            const uint32_t address = base + at;
            const uint32_t first = address > ds_span_start[i] ? address : ds_span_start[i];
            const uint32_t last = address + SHIP_FILE_SECTOR < ds_span_end[i] ?
                                  address + SHIP_FILE_SECTOR : ds_span_end[i];
            if (first < last)
                memcpy(ds_span[i] + (first - ds_span_start[i]), sector + (first - address), last - first);
        }
    }
    ship_file_close(file);
    if (!ok) {
        ship_executable_free(data);
        return false;
    }
    *data = (ShipExecutableData){ds_span[0], base, size};
    return true;
}

void ship_executable_release_boot(void)
{
    if (ds_span[DS_BOOT]) ship_heap_free(ship_temp_heap, (uintptr_t)ds_span[DS_BOOT]);
    ds_span[DS_BOOT] = NULL;
}

void ship_executable_release_banks(void)
{
    if (ds_span[DS_BANKS]) ship_heap_free(ship_temp_heap, (uintptr_t)ds_span[DS_BANKS]);
    ds_span[DS_BANKS] = NULL;
}

static unsigned ds_find(uint32_t address, uint32_t bytes)
{
    for (unsigned i = 0; i < DS_SPANS; ++i)
        if (ds_span[i] && address >= ds_span_start[i] && address < ds_span_end[i] &&
            bytes <= ds_span_end[i] - address) return i;
    fprintf(stderr, "[G] executable read outside the DS spans: %08lx (%lu bytes)\n",
            (unsigned long)address, (unsigned long)bytes);
    abort();
}

uint8_t *ship_executable_at(const ShipExecutableData *data, uint32_t address, uint32_t bytes)
{
    (void)data;
    const unsigned i = ds_find(address, bytes);
    return ds_span[i] + (address - ds_span_start[i]);
}

uint32_t ship_executable_word(const ShipExecutableData *data, uint32_t address)
{
    return ship_asset_u32(ship_executable_at(data, address, 4));
}

char *ship_executable_string(const ShipExecutableData *data, uint32_t address)
{
    (void)data;
    const unsigned i = ds_find(address, 1);
    const uint8_t *s = ds_span[i] + (address - ds_span_start[i]);
    if (!memchr(s, 0, ds_span_end[i] - address)) abort();
    return (char *)s;
}

void ship_executable_free(ShipExecutableData *data)
{
    ship_executable_release_boot();
    ship_executable_release_banks();
    for (unsigned i = 0; i < DS_BOOT; ++i) free(ds_span[i]), ds_span[i] = NULL;
    *data = (ShipExecutableData){0};
}
#else
bool ship_executable_load(ShipExecutableData *data, ShipFiles *files, const char *path)
{
    *data = (ShipExecutableData){0};
    bool missing;
    ShipFile *file = ship_file_open(files, path, &missing);
    if (!file) return false;
    uint8_t header[SHIP_FILE_SECTOR];
    bool ok = ship_file_read(file, header, 1) == 1 && !memcmp(header, "PS-X EXE", 8);
    uint32_t base = ok ? ship_asset_u32(header + 0x18) : 0;
    uint32_t size = ok ? ship_asset_u32(header + 0x1c) : 0;
    ok = ok && size && size % SHIP_FILE_SECTOR == 0 && file->size >= SHIP_FILE_SECTOR + size &&
         (uint64_t)base + size <= UINT32_MAX;
    uint8_t *image = ok ? malloc(size) : NULL;
    ok = image && ship_file_read(file, image, size / SHIP_FILE_SECTOR) == size / SHIP_FILE_SECTOR;
    ship_file_close(file);
    if (!ok) {
        free(image);
        return false;
    }
    *data = (ShipExecutableData){image, base, size};
    return true;
}

uint8_t *ship_executable_at(const ShipExecutableData *data, uint32_t address, uint32_t bytes)
{
#ifdef SHIP_PSX
    if (address >= 0x8016cc00 && address < 0x8017c000 && bytes <= 0x8017c000 - address)
        return (uint8_t *)address;
    if (address < PSX_LANGUAGE_BEGIN) {
        if (bytes > PSX_LANGUAGE_BEGIN - address) abort();
    } else {
        if (address < PSX_LANGUAGE_BEGIN + PSX_LANGUAGE_BYTES) abort();
        address -= PSX_LANGUAGE_BYTES;
    }
#endif
    if (address < data->base || bytes > data->size || address - data->base > data->size - bytes) abort();
    return data->image + (address - data->base);
}

uint32_t ship_executable_word(const ShipExecutableData *data, uint32_t address)
{
    return ship_asset_u32(ship_executable_at(data, address, 4));
}

/* A NUL-terminated string in the image; one that runs off its end aborts. */
char *ship_executable_string(const ShipExecutableData *data, uint32_t address)
{
    const uint8_t *s = ship_executable_at(data, address, 1);
    uint32_t end = data->base + data->size;
#ifdef SHIP_PSX
    if (address >= 0x8016cc00) end = 0x8017c000;
    else if (address < PSX_LANGUAGE_BEGIN) end = PSX_LANGUAGE_BEGIN;
    else end += PSX_LANGUAGE_BYTES;
#endif
    if (!memchr(s, 0, end - address)) abort();
    return (char *)s;
}

void ship_executable_free(ShipExecutableData *data)
{
    free(data->image);
    *data = (ShipExecutableData){0};
}
#endif

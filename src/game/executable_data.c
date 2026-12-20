#include "executable_data.h"
#include "asset.h"
#include "ship_abort.h"
#include <string.h>
#ifdef SHIP_PSX
#include "psx_language.h"
#endif

/* PS-X EXE: 2048-byte header, "PS-X EXE" magic, text address at 0x18 and
 * text size (a whole number of sectors) at 0x1c. */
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

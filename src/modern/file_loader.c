/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "file_io.h"
#include <string.h>

uint32_t ship_read_file(ShipFiles *files, const char *path, void *buffer)
{
    uint8_t sector[SHIP_FILE_SECTOR];
    ShipFile *handle = ship_file_open(files, path, NULL);
    if (!handle) return 0;
    uint32_t size = handle->size;
    uint32_t sectors = size >> 11;
    uint32_t count = ship_file_read(handle, buffer, sectors);
    if (count != sectors || ship_file_read(handle, sector, 1) != 1) {
        ship_file_close(handle);
        return 0;
    }
    uint32_t bytes = (size - (count << 11) + 3) & ~UINT32_C(3);
    memcpy((uint8_t *)buffer + (count << 11), sector, bytes);
    ship_file_close(handle);
    return size;
}

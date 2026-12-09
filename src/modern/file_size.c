/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "file_io.h"

uint32_t ship_file_size(const ShipFiles *files, const char *path)
{
    uint32_t length;
    return ship_files_length(files, path, &length) ? length : 0;
}

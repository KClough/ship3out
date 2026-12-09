#ifndef SHIP_MODERN_FILE_IO_H
#define SHIP_MODERN_FILE_IO_H
#include "files.h"

/* Game-level file length (800f832c) and complete load (800f8358).
 * Output capacity is file length rounded up to four bytes, not sectors.
 * A sector beyond the full-sector prefix is still read for exact multiples.
 * Missing/open failure returns zero. Files/context/root are native objects;
 * no emulated memory, SDK file success stub or 32-bit pointer token is used. */
uint32_t ship_file_size(const ShipFiles *files, const char *path);
uint32_t ship_read_file(ShipFiles *files, const char *path, void *buffer);
#endif

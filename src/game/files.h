/* G's disc-file backend. The caller owns the context and its source. */
#ifndef WIPE_FILES_H
#define WIPE_FILES_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

enum { SHIP_FILE_HANDLES = 16, SHIP_FILE_SECTOR = 2048 };
struct ShipDisc;

typedef struct {
    FILE *stream;
    const struct ShipDisc *disc;
    uint32_t size, lba, offset;
    bool mode2;
} ShipFile;
typedef struct {
    const char *root;
    ShipFile handles[SHIP_FILE_HANDLES];
    const struct ShipDisc *image_disc; /* Optional; takes precedence over root. */
} ShipFiles;

/* A zero-initialized context has no open files. Only the file API owns the
 * handles; close them before destroying the context or its source.
 * missing distinguishes resolution failure from handle exhaustion/fopen failure.
 * Disc paths retain the existing drive/slash/case/version normalization. */
ShipFile *ship_file_open(ShipFiles *files, const char *path, bool *missing);
ShipFile *ship_file_handle(ShipFiles *files, uint32_t descriptor);
bool ship_files_length(const ShipFiles *files, const char *path, uint32_t *length);
/* Destination holds sectors*2048 bytes. A short read zero-pads the rest and
 * returns the requested sector count, including reads past EOF. An image I/O
 * failure returns zero. */
uint32_t ship_file_read(ShipFile *file, void *destination, uint32_t sectors);
void ship_file_close(ShipFile *file);
#endif

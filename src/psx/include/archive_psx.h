#ifndef SHIP_PSX_ARCHIVE_H
#define SHIP_PSX_ARCHIVE_H

#include "resources.h"

/* Disc archives only. Borrowed views retain the native reader's lifetime. */
void psx_archive_release(void);
void psx_archive_advance(void);
void *psx_archive_entry(const u8 *entry, u8 *destination);

#endif

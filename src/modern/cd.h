/* The disc, served from extracted files.  The manifest is one
 * "LBA SECTORS SIZE KIND PATH" line per file; KIND is data, audio (a CD-DA
 * track) or stream (a movie kept as raw Mode 2 sectors). */
#ifndef WIPE_CD_H
#define WIPE_CD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define CD_SECTOR 2048u
/* Mode 2 sector minus sync and header: 8-byte subheader, 2324 bytes of
 * Form 2 data, 4 bytes of EDC. */
#define CD_MODE2_SECTOR 2336u
#define CD_SUBHEADER    8u

/* 75 sectors a second, doubled by CdlSetmode's speed bit. */
#define CD_SECTORS_PER_SECOND 75u
#define CDL_MODE_SPEED        0x80u

/* Streams are stored raw and must be read with cd_read_mode2. */
bool cd_is_stream(uint32_t lba);
bool cd_read_mode2(uint32_t lba, uint32_t count, uint8_t *out);

#endif /* WIPE_CD_H */

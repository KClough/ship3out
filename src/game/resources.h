#ifndef SHIP_GAME_RESOURCES_H
#define SHIP_GAME_RESOURCES_H

#include "heap.h"
#include "quad_texture.h"
#include "files.h"

#ifdef SHIP_PSX
QuadTextureResource *psx_alloc_texture(void);
#endif

/* Archives (.PB/.PBP): u32 entry count at 0x50, then {offset, size, packed}
 * u32 triples at 0x58, offsets from the archive start; packed != size marks
 * an LZSS entry. Loaders take entries last to first through one cursor.
 * Desktop builds keep the whole file until close. Console file readers
 * keep the TOC and fetch only requested entries. With no archive the
 * state is zero; the entry calls then abort. */
typedef struct {
    const u8 *base; /* entry offsets are relative to base */
    const u8 *toc;  /* NULL when no archive is open */
    u32 count;
    u32 next;       /* current entry; UINT32_MAX when exhausted */
    u8 *file;       /* owned file or TOC allocation; NULL for a borrowed view */
#ifdef SHIP_DS
    ShipFile *reader;
    u8 *borrowed;   /* front of temp heap, released at advance */
#endif
    void **owned;   /* decoded/copied mode-zero entries */
    size_t owned_count, owned_capacity;
} ShipArchive;
extern ShipArchive ship_archive;
/* Positions the cursor on the last entry. Aborts on a missing file or a
 * TOC entry outside it. */
void ship_archive_open(ShipFiles *files, const char *path);
/* Borrowed archive bytes (base) and TOC; no bounds are checked. */
void ship_archive_view(const void *base, const void *toc, u32 count, u32 next);
void ship_archive_close(void);
u32 ship_archive_count(void);
/* Expanded size of the current entry, 0 when exhausted. */
u32 ship_archive_entry_size(void);
/* Current entry, NULL when exhausted. Mode zero borrows archive data.
 * Console file reads expire at advance, except the final entry (menu text)
 * which survives until close. Desktop and memory views retain all entries.
 * Nonzero mode returns a caller-owned temp-heap allocation, valid across
 * advances. Allocations hold max(size, capacity) bytes. */
void *ship_archive_entry(s32 mode);
void *ship_archive_entry_capacity(s32 mode, u32 capacity);
/* Move to the previous entry, skipping the current one if not fetched. */
void ship_archive_next(void);
#ifdef SHIP_DS
enum { SHIP_ARCHIVE_CHUNK = 16 * 1024 };
#endif
/* LZSS stream (8 KiB window): must expand to exactly `size` bytes. */
void ship_lzss_decode(const u8 *src, u8 *dst, size_t size);
/* A bank is one stream, including backreferences across image boundaries.
 * Start at offset 1 with an empty window. A NULL destination discards bytes
 * without discarding the dictionary; finish requires the end marker next. */
typedef struct {
    const u8 *src;
    u32 byte, mask, pos, offset, remaining;
    u8 window[0x2000];
#ifdef SHIP_DS
    /* Optional bounded NitroFS input. In-memory banks use src alone. */
    FILE *file;
    u8 *input;
    const u8 *end;
    u32 unread;
#endif
} ShipLzss;
#define SHIP_LZSS_START(input) { .src = (input), .mask = 0x80, .pos = 1 }
void ship_lzss_read(ShipLzss *stream, u8 *dst, size_t size);
void ship_lzss_finish(ShipLzss *stream);
QuadTextureResource *ship_texture_upload_indexed(void *image, s16 blend); /* Retail: FUN_8014195c. */
#ifdef SHIP_DS3D
void ship_texture_ds_cutout(u8 *image, bool magenta);
#endif
void ship_texture_geometry(QuadTextureResource *texture, const u16 palette[4],
                           const u16 pixels[4], s32 scale);

/* Palette and 4bpp image placement cursors, configured by the resource owner.
 * Rectangles already embedded in an image take precedence over these cursors. */
extern u16 texture_palette_cursor_x, texture_palette_cursor_y; /* Retail: DAT_801cd944, DAT_801cd948. */
extern u16 texture_pixels_cursor_x, texture_pixels_cursor_y; /* Retail: DAT_801a4b78, DAT_801a4b8c. */

/* Retail 80110894: consumes indexed texture then 8x64 RGB colors from the
 * live resource stack, uploads the image planes to a bound frame, and builds
 * all three native grid/strip records. The track ID is the scene mode. The retail
 * saved-register return is indeterminate; G exposes no invented status. */
void ship_scene_load_resources(u8 track_id);

#endif

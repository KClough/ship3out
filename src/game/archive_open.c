/* Open an archive and validate its table before the first entry read. */
#include "resources.h"
#include "file_io.h"
#include "asset.h"
#include <stdio.h>
#include "ship_abort.h"

void ship_archive_open(ShipFiles *files, const char *path)
{
#ifdef SHIP_DS
    ship_archive_close();
    ShipFile *reader = ship_file_open(files, path, NULL);
    const u32 size = reader ? reader->size : 0;
#else
    const u32 size = ship_file_size(files, path);
#endif
    if (size < 0x58) {
        fprintf(stderr,
                "[G] required archive '%s' missing or too small under '%s' (%u bytes). "
                "Extract your game disc with: ship3out <assets-dir> --import <disc.cue|disc.chd>\n",
                path, files->root ? files->root : "(no assets root)", size);
        abort();
    }
#ifdef SHIP_DS
    u8 header[0x58];
    if (!reader->stream || fread(header, 1, sizeof header, reader->stream) != sizeof header) abort();
    const u32 count = ship_asset_u32(header + 0x50);
    if (!count || count > (size - sizeof header) / 12) abort();
    u8 *file = malloc(count * 12);
    if (!file || fread(file, 12, count, reader->stream) != count) abort();
    ship_archive = (ShipArchive){.reader = reader, .file = file, .toc = file,
                                 .count = count, .next = count - 1};
#else
    u8 *file = malloc(((size_t)size + 3) & ~(size_t)3); /* ship_read_file copies whole words */
    if (!file || ship_read_file(files, path, file) != size) {
        fprintf(stderr, "[G] failed to read archive '%s' under '%s' (%u bytes)\n",
                path, files->root ? files->root : "(no assets root)", size);
        abort();
    }
    const u32 count = ship_asset_u32(file + 0x50);
    if (count == 0 || count > (size - 0x58) / 12) abort();
    ship_archive_view(file, file + 0x58, count, count - 1);
    ship_archive.file = file;
#endif
    for (u32 i = 0; i < count; ++i) {
        const u8 *entry = ship_archive.toc + i * 12;
        const u32 offset = ship_asset_u32(entry), packed = ship_asset_u32(entry + 8);
        if (offset > size || packed > size - offset) abort();
    }
}

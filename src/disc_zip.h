#ifndef SHIP_DISC_ZIP_H
#define SHIP_DISC_ZIP_H

#define MINIZ_NO_TIME
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include <miniz.h>
#include <stdbool.h>

/* A NULL music filter selects one CUE with sibling BINs, or one CHD. */
typedef struct {
    mz_zip_archive reader;
    bool (*music)(const char *);
    char descriptor[MZ_ZIP_MAX_ARCHIVE_FILENAME_SIZE];
    size_t prefix;
    mz_uint index;
    mz_uint64 remaining;
    bool cue;
} DiscZip;

const char *disc_zip_scan(DiscZip *zip);
/* NULL = ignore; an empty string = invalid member. Otherwise a safe relative output path. */
const char *disc_zip_member(DiscZip *zip, mz_uint i, mz_zip_archive_file_stat *entry);
bool disc_zip_safe_path(const char *path);
#endif

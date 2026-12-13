#define _GNU_SOURCE
#include "asset.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

enum { ASSET_BUFFER = 256 << 10 };
/* library.js: the page reads it; G's thread waits. */
int ship_web_asset_io(const char *path, int offset, void *buffer, size_t bytes);

typedef struct {
    int size, offset, cached_at, cached_size;
    unsigned char buffer[ASSET_BUFFER];
    char path[];
} AssetStream;

long ship_web_asset_size(const char *path)
{
    struct stat st;
    if (stat(path, &st) == 0 && S_ISREG(st.st_mode)) return st.st_size;
    return ship_web_asset_io(path, -1, NULL, 0);
}

static ssize_t read_asset(void *cookie, char *buffer, size_t bytes)
{
    AssetStream *asset = cookie;
    if (asset->offset >= asset->size) return 0;
    if (asset->offset < asset->cached_at || asset->offset >= asset->cached_at + asset->cached_size) {
        const size_t want = asset->size - asset->offset;
        const int got = ship_web_asset_io(asset->path, asset->offset, asset->buffer,
                                          want < ASSET_BUFFER ? want : ASSET_BUFFER);
        if (got <= 0) return got;
        asset->cached_at = asset->offset;
        asset->cached_size = got;
    }
    const int at = asset->offset - asset->cached_at;
    const size_t available = asset->cached_size - at;
    if (bytes > available) bytes = available;
    memcpy(buffer, asset->buffer + at, bytes);
    asset->offset += (int)bytes;
    return (ssize_t)bytes;
}

static int seek_asset(void *cookie, off_t *offset, int origin)
{
    AssetStream *asset = cookie;
    const int base = origin == SEEK_SET ? 0 : origin == SEEK_CUR ? asset->offset : asset->size;
    if (*offset < -base || *offset > INT_MAX - base) return -1;
    *offset += base;
    asset->offset = (int)*offset;
    return 0;
}

static int close_asset(void *cookie)
{
    free(cookie);
    return 0;
}

FILE *ship_web_asset_open(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file) return file;
    const long size = ship_web_asset_size(path);
    if (size < 0) return NULL;
    file = fopen(path, "rb");
    if (file) return file;
    const size_t length = strlen(path) + 1;
    AssetStream *asset = malloc(sizeof *asset + length);
    if (!asset) return NULL;
    asset->size = (int)size;
    asset->cached_at = asset->cached_size = 0;
    asset->offset = 0;
    memcpy(asset->path, path, length);
    file = fopencookie(asset, "rb", (cookie_io_functions_t){
        .read = read_asset, .seek = seek_asset, .close = close_asset,
    });
    if (!file) free(asset);
    return file;
}

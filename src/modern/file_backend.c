/* Native game files backed by extracted data or an ISO data extent. */
#include "files.h"
#include "cd.h"
#include "disc.h"
#ifdef __EMSCRIPTEN__
#include "../web/asset.h"
#endif
#include <stddef.h>
#include <string.h>
#include <sys/stat.h>

static bool normalize_path(const char *guest, char *out, size_t n, size_t at)
{
    if (!guest) return false;
    const char *p = guest;
    if (p[0] && p[1] == ':') p += 2;
    while (*p == '\\' || *p == '/') p++;
    for (; *p; p++) {
        char c = *p;
        if (c == '\\') c = '/';
        if (c == '/' && (at == 0 || out[at - 1] == '/')) continue;
        if (c == ';') break;
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
        if (at + 1 >= n) return false;
        out[at++] = c;
    }
    while (at && out[at - 1] == '/') at--;
    out[at] = '\0';
    return at > 0;
}

static const ShipDiscEntry *image_entry(const ShipDisc *disc, const char *guest,
                                        char *path, size_t n)
{
    if (!normalize_path(guest, path, n, 0)) return NULL;
    for (size_t i = 0; i < disc->count; i++) {
        const ShipDiscEntry *entry = &disc->entries[i];
        if (entry->audio) continue;
        const char *a = path, *b = entry->path;
        while (*a && *b) {
            char c = *b;
            if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
            if (*a != c) break;
            a++;
            b++;
        }
        if (!*a && !*b) return entry;
    }
    return NULL;
}

static bool resolve(const ShipFiles *files, const char *guest, char *out, size_t n, struct stat *st)
{
    const char *root = files->root;
    if (!root || !*root) return false;
    int len = snprintf(out, n, "%s/", root);
    if (len < 0 || (size_t)len >= n || !normalize_path(guest, out, n, (size_t)len)) return false;
    if (stat(out, st) == 0) return S_ISREG(st->st_mode);
#ifdef __EMSCRIPTEN__
    const long size = ship_web_asset_size(out);
    if (size >= 0) {
        *st = (struct stat){.st_mode = S_IFREG, .st_size = size};
        return true;
    }
#endif
    return false;
}

ShipFile *ship_file_open(ShipFiles *files, const char *guest, bool *missing)
{
    char path[1024];
    struct stat st;
    const ShipDisc *disc = files->image_disc;
    const ShipDiscEntry *entry = disc ? image_entry(disc, guest, path, sizeof path) : NULL;
    bool found = disc ? entry != NULL : resolve(files, guest, path, sizeof path, &st);
    if (missing) *missing = !found;
    if (!found) return NULL;
    unsigned slot = 0;
    while (slot < SHIP_FILE_HANDLES && (files->handles[slot].stream || files->handles[slot].disc)) slot++;
    if (slot == SHIP_FILE_HANDLES) return NULL;
    if (entry) {
        files->handles[slot] = (ShipFile){.disc = disc, .size = entry->bytes,
                                        .lba = entry->lba, .mode2 = entry->stream};
        return &files->handles[slot];
    }
#ifdef __EMSCRIPTEN__
    FILE *stream = ship_web_asset_open(path);
#else
    FILE *stream = fopen(path, "rb");
#endif
    if (!stream) return NULL;
    fseek(stream, 0, SEEK_END);
    files->handles[slot].stream = stream;
    files->handles[slot].size = (uint32_t)ftell(stream);
    fseek(stream, 0, SEEK_SET);
    return &files->handles[slot];
}

ShipFile *ship_file_handle(ShipFiles *files, uint32_t descriptor)
{
    if (descriptor - 1 >= SHIP_FILE_HANDLES) return NULL;
    ShipFile *file = &files->handles[descriptor - 1];
    return file->stream || file->disc ? file : NULL;
}

bool ship_files_length(const ShipFiles *files, const char *guest, uint32_t *length)
{
    char path[1024];
    if (files->image_disc) {
        const ShipDiscEntry *entry = image_entry(files->image_disc, guest, path, sizeof path);
        if (!entry) return false;
        *length = entry->bytes;
        return true;
    }
    struct stat st;
    if (!resolve(files, guest, path, sizeof path, &st)) return false;
    *length = (uint32_t)st.st_size;
    return true;
}

static bool read_image_file(const ShipFile *file, size_t bytes, uint8_t *out)
{
    const ShipDisc *disc = file->disc;
    if (!file->mode2)
        return disc->read_extent(disc->image, file->lba + file->offset / SHIP_FILE_SECTOR, bytes, false, out);

    uint32_t lba = file->lba + file->offset / CD_MODE2_SECTOR;
    const unsigned offset = file->offset % CD_MODE2_SECTOR;
    if (offset) {
        uint8_t sector[CD_MODE2_SECTOR];
        if (!disc->read_extent(disc->image, lba++, sizeof sector, true, sector)) return false;
        const size_t available = sizeof sector - offset;
        const size_t take = bytes < available ? bytes : available;
        memcpy(out, sector + offset, take);
        bytes -= take;
        out += take;
    }
    return !bytes || disc->read_extent(disc->image, lba, bytes, true, out);
}

uint32_t ship_file_read(ShipFile *file, void *destination, uint32_t sectors)
{
    if (!file || !sectors) return 0;
    size_t want = (size_t)sectors * SHIP_FILE_SECTOR;
    size_t got;
    if (file->disc) {
        got = file->size - file->offset;
        if (got > want) got = want;
        if (got && !read_image_file(file, got, destination)) return 0;
        file->offset += (uint32_t)got;
    } else {
        got = fread(destination, 1, want, file->stream);
    }
    if (got < want) memset((uint8_t *)destination + got, 0, want - got);
    return sectors;
}

void ship_file_close(ShipFile *file)
{
    if (!file) return;
    if (file->stream) fclose(file->stream);
    *file = (ShipFile){0};
}

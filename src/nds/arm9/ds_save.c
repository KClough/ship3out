/* Homebrew carts expose the host SD through DLDI, not a retail save chip.
 * Only open our two files on FAT. Never send cartridge programming commands. */
#include "game/ds_save.h"
#include <errno.h>
#include <fat.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef DS_SAVE_PROBE
#define SAVE_NAME "S3PROBE"
#else
#define SAVE_NAME "SHIP3OUT"
#endif

typedef struct {
    char magic[4];
    uint32_t sequence, inverse, digest;
} SaveHeader;

static const char magic[4] = {'S', '3', 'D', 1};
static const char *drive, *status;
static SaveHeader current;
static int active = -1;
static bool damaged;

const char *ds_save_status(void)
{
    return status;
}

bool ds_save_exists(void)
{
    return active >= 0 || damaged;
}

static FILE *open_slot(unsigned slot, const char *mode)
{
    char path[sizeof "fat:/" SAVE_NAME ".SV0"];
    snprintf(path, sizeof path, "%s" SAVE_NAME ".SV%u", drive, slot);
    return fopen(path, mode);
}

static uint32_t checksum(uint32_t value, const void *data, size_t bytes)
{
    const uint8_t *p = data;
    while (bytes--) value = (value ^ *p++) * 16777619u;
    return value;
}

enum DsSaveLoad ds_save_load(void *payload, size_t bytes)
{
    if (!drive && fatInitDefault()) {
        const char *root = fatGetDefaultDrive();
        if (!strcmp(root, "fat:/") || !strcmp(root, "sd:/")) drive = root;
    }
    if (!drive) {
        status = "SD unavailable";
        return DS_SAVE_FAILED;
    }

    /* Inspect both headers before reading a payload. A short write, even
     * with a complete header, must not supersede the last good generation. */
    FILE *files[2];
    SaveHeader headers[2];
    bool present = false, failed = false;
    for (unsigned i = 0; i < 2; ++i) {
        files[i] = open_slot(i, "rb");
        if (!files[i]) {
            if (errno != ENOENT) failed = true;
            continue;
        }
        present = true;
        SaveHeader *h = &headers[i];
        if (fread(h, sizeof *h, 1, files[i]) != 1 || memcmp(h->magic, magic, sizeof magic) ||
            h->inverse != ~h->sequence) {
            if (ferror(files[i])) failed = true;
            fclose(files[i]);
            files[i] = NULL;
        }
    }
    int first = files[0] && files[1] && (int32_t)(headers[1].sequence - headers[0].sequence) > 0;
    active = -1;
    for (int i = 0; i < 2; ++i) {
        int slot = first ^ i;
        FILE *f = files[slot];
        if (!f) continue;
        if (active < 0 && fread(payload, 1, bytes, f) == bytes && fgetc(f) == EOF && !ferror(f) &&
            checksum(2166136261u, payload, bytes) == headers[slot].digest) {
            active = slot;
            current = headers[slot];
        }
        if (ferror(f)) failed = true;
        fclose(f);
    }
    if (failed) {
        /* An unreadable directory entry could hold a newer save. */
        drive = NULL;
        status = "SD unavailable";
        return DS_SAVE_FAILED;
    }
    damaged = present && active < 0;
    status = damaged ? "Save damaged" : NULL;
    if (damaged) return DS_SAVE_FAILED;
    return active < 0 ? DS_SAVE_EMPTY : DS_SAVE_LOADED;
}

bool ds_save_store(const void *settings, size_t settings_size,
                   const void *profile, size_t profile_size, bool manual)
{
    if (!drive || (damaged && !manual)) return false;
    uint32_t digest = checksum(2166136261u, settings, settings_size);
    digest = checksum(digest, profile, profile_size);
    if (!manual && active >= 0 && current.digest == digest) return true;

    /* FAT rename does not atomically replace files. Write only the inactive
     * slot and commit the new baseline only after the stream has closed. */
    const int slot = active == 0 ? 1 : 0;
    const uint32_t sequence = active < 0 ? 1 : current.sequence + 1;
    SaveHeader h = {.sequence = sequence, .inverse = ~sequence, .digest = digest};
    memcpy(h.magic, magic, sizeof magic);
    FILE *f = open_slot(slot, "wb");
    bool ok = f && fwrite(&h, sizeof h, 1, f) == 1 &&
              fwrite(settings, 1, settings_size, f) == settings_size &&
              fwrite(profile, 1, profile_size, f) == profile_size;
    if (f && fclose(f) != 0) ok = false;
    if (!ok) {
        status = "Save failed";
        return false;
    }
    active = slot;
    current = h;
    damaged = false;
    status = NULL;
    return true;
}

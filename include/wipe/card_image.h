#ifndef SHIP_CARD_IMAGE_H
#define SHIP_CARD_IMAGE_H

#include "wipe/file_replace.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define SHIP_CARD_FILENAME "card%u.mcd"

enum { MC_FRAME = 128, MC_BLOCK = 8192, MC_BLOCKS = 16, MC_SIZE = MC_BLOCK * MC_BLOCKS, MC_NAME = 20 };
typedef struct { char name[MC_NAME + 1]; unsigned size, count, blocks[MC_BLOCKS - 1]; } CardImageFile;

static inline void mc_checksum(uint8_t *frame)
{
    uint8_t sum = 0;
    for (unsigned i = 0; i < MC_FRAME - 1; ++i) sum ^= frame[i];
    frame[MC_FRAME - 1] = sum;
}

static inline void mc_format(uint8_t *data)
{
    memset(data, 0, MC_SIZE);
    memcpy(data, "MC", 2);
    mc_checksum(data);
    memcpy(data + 63 * MC_FRAME, data, MC_FRAME);
    for (unsigned i = 1; i < 36; ++i) {
        uint8_t *row = data + i * MC_FRAME;
        if (i < MC_BLOCKS) row[0] = 0xa0;
        else memset(row, 0xff, 4);
        row[8] = row[9] = 0xff;
        mc_checksum(row);
    }
}

static inline bool mc_file(const uint8_t *data, unsigned index, CardImageFile *file)
{
    const uint8_t *row = data + index * MC_FRAME;
    if (row[0] != 0x51) return false;
    *file = (CardImageFile){0};
    memcpy(file->name, row + 10, MC_NAME);
    if (!file->name[0]) return false;
    for (unsigned i = 0; i < 4; ++i) file->size |= (uint32_t)row[4 + i] << (8 * i);
    if (!file->size || file->size > MC_SIZE - MC_BLOCK) return false;
    const unsigned n = (file->size + MC_BLOCK - 1) / MC_BLOCK;
    for (unsigned b = 0; b < n; ++b) {
        if (b && row[0] != (b + 1 == n ? 0x53 : 0x52)) return false;
        file->blocks[file->count++] = index;
        unsigned next = row[8] | row[9] << 8;
        if (b + 1 == n) return next == 0xffff;
        if (next >= MC_BLOCKS - 1) return false;
        index = next + 1;
        row = data + index * MC_FRAME;
    }
    return false;
}

static inline bool mc_find(const uint8_t *data, const char *name, CardImageFile *file)
{
    for (unsigned i = 1; i < MC_BLOCKS; ++i)
        if (mc_file(data, i, file) && !strcmp(file->name, name)) return true;
    return false;
}

static inline bool mc_remove(uint8_t *data, const char *name)
{
    CardImageFile file;
    if (!mc_find(data, name, &file)) return false;
    for (unsigned i = 0; i < file.count; ++i) {
        uint8_t *row = data + file.blocks[i] * MC_FRAME;
        row[0] = 0xa0 | (row[0] & 0x0f);
        mc_checksum(row);
    }
    return true;
}

static inline bool mc_put(uint8_t *data, const char *name, const void *source, size_t size)
{
    const size_t length = strlen(name);
    if (!length || length > MC_NAME || !size || size > MC_SIZE - MC_BLOCK) return false;
    const unsigned count = (size + MC_BLOCK - 1) / MC_BLOCK;
    CardImageFile old;
    unsigned reuse = 0, blocks[MC_BLOCKS - 1], found = 0;
    if (mc_find(data, name, &old))
        for (unsigned i = 0; i < old.count; ++i) reuse |= 1u << old.blocks[i];
    for (unsigned i = 1; i < MC_BLOCKS && found < count; ++i)
        if ((data[i * MC_FRAME] & 0xf0) == 0xa0 || (reuse & (1u << i))) blocks[found++] = i;
    if (found != count) return false;
    if (reuse) mc_remove(data, name);
    for (unsigned i = 0; i < count; ++i) {
        uint8_t *row = data + blocks[i] * MC_FRAME, *block = data + blocks[i] * MC_BLOCK;
        size_t bytes = size - i * MC_BLOCK;
        if (bytes > MC_BLOCK) bytes = MC_BLOCK;
        memset(row, 0, MC_FRAME);
        row[0] = !i ? 0x51 : i + 1 == count ? 0x53 : 0x52;
        if (!i) {
            for (unsigned b = 0; b < 4; ++b) row[4 + b] = size >> (8 * b);
            memcpy(row + 10, name, length);
        }
        if (i + 1 == count) row[8] = row[9] = 0xff;
        else row[8] = blocks[i + 1] - 1;
        mc_checksum(row);
        if (source) memcpy(block, (const uint8_t *)source + i * MC_BLOCK, bytes);
        else memset(block, 0, bytes);
        memset(block + bytes, 0, MC_BLOCK - bytes);
    }
    return true;
}

static inline bool mc_read(const char *path, uint8_t *data)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    bool ok = fread(data, 1, MC_SIZE, f) == MC_SIZE && fgetc(f) == EOF && !ferror(f) && !memcmp(data, "MC", 2);
    fclose(f);
    return ok;
}

static inline bool mc_save(const char *path, const uint8_t *data)
{
    char tmp[1200];
    if (snprintf(tmp, sizeof tmp, "%s.XXXXXX", path) >= (int)sizeof tmp) return false;
    int fd = mkstemp(tmp);
    if (fd < 0) return false;
    FILE *f = fdopen(fd, "wb");
    bool ok = f && fwrite(data, 1, MC_SIZE, f) == MC_SIZE;
    if (f) { if (fclose(f)) ok = false; } else close(fd);
    if (ok) ok = ship_file_replace(tmp, path);
    if (!ok) unlink(tmp);
    return ok;
}
#endif

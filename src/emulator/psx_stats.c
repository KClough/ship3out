#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "psx_stats.h"

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* One core per machine process. Sample memory twice a second at PAL speed. */
enum { SAMPLE_FIELDS = 25, VRAM_BYTES = 1024 * 512 * 2 };
static LinkPsxStats totals;
static const uint8_t *ram;
static size_t ram_size;
static uint8_t *snapshot;
static size_t snapshot_size;
static unsigned fields_left;
static uint64_t (*ticks)(void);
static bool (*serialize)(void *, size_t);

static void gp0_word(uint32_t word)
{
    (void)word;
    ++totals.gpu_words;
}

static void free_snapshot(void)
{
    free(snapshot);
}

bool psx_stats_init(void *core, const uint8_t *memory, size_t size)
{
    void (*set_sink)(void (*)(uint32_t), void (*)(uint32_t));
    size_t (*serialize_size)(void);
    *(void **)(&ticks) = dlsym(core, "retro_goose_audio_ticks");
    *(void **)(&set_sink) = dlsym(core, "retro_goose_set_gpu_word_sink");
    *(void **)(&serialize_size) = dlsym(core, "retro_serialize_size");
    *(void **)(&serialize) = dlsym(core, "retro_serialize");
    if (!ticks || !set_sink || !serialize_size || !serialize) {
        fprintf(stderr, "PSX stats require the GooseStation debug core\n");
        return false;
    }
    snapshot_size = serialize_size();
    snapshot = malloc(snapshot_size);
    if (!snapshot || !snapshot_size) {
        fprintf(stderr, "Cannot allocate PSX stats snapshot (%zu bytes)\n", snapshot_size);
        return false;
    }
    if (atexit(free_snapshot)) return false;
    ram = memory;
    ram_size = size;
    set_sink(gp0_word, NULL);
    return true;
}

void psx_stats_flip(void)
{
    /* Despite its export name this is System::GetGlobalTickCounter(),
       including the pending CPU ticks at the PutDispEnv probe. */
    uint64_t cycles = ticks();
    ++totals.flips;
    totals.cycles_lo = (uint32_t)cycles;
    totals.cycles_hi = (uint32_t)(cycles >> 32);
}

static uint32_t nonzero_bytes(const uint8_t *bytes, size_t size)
{
    uint32_t count = 0;
    for (size_t i = 0; i < size; ++i) count += bytes[i] != 0;
    return count;
}

/* GooseStation bb4e9ac exposes only main RAM via retro_get_memory_data.
   In its uncompressed state the VRAM image lies between two length-prefixed
   markers. The GPU FIFO and blit buffer before it vary in size. */
static const uint8_t *snapshot_vram(void)
{
    static const char begin[] = "\x08\0\0\0GPU-VRAM";
    static const char end[] = "\x0f\0\0\0GPUTextureCache";
    const uint8_t *p = snapshot;
    const uint8_t *limit = snapshot + snapshot_size;
    while ((p = memmem(p, (size_t)(limit - p), begin, sizeof(begin) - 1))) {
        p += sizeof(begin) - 1;
        if ((size_t)(limit - p) < VRAM_BYTES + sizeof(end) - 1) break;
        if (!memcmp(p + VRAM_BYTES, end, sizeof(end) - 1)) return p;
    }
    return NULL;
}

void psx_stats_read(LinkPsxStats *stats)
{
    if (!fields_left) {
        fields_left = SAMPLE_FIELDS;
        totals.ram = nonzero_bytes(ram, ram_size);
        if (snapshot) {
            const uint8_t *vram = serialize(snapshot, snapshot_size) ? snapshot_vram() : NULL;
            if (vram) {
                totals.vram = nonzero_bytes(vram, VRAM_BYTES);
            } else {
                fprintf(stderr, "PSX stats: cannot read GooseStation VRAM snapshot\n");
                totals.vram = UINT32_MAX;
                free(snapshot);
                snapshot = NULL;
            }
        }
    }
    --fields_left;
    *stats = totals;
}

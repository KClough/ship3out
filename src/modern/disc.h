#ifndef SHIP_MODERN_DISC_H
#define SHIP_MODERN_DISC_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SHIP_DISC_MUSIC_PATH "music/original/"

typedef struct {
    uint32_t lba, sectors, bytes;
    bool audio, stream;
    char path[192];
} ShipDiscEntry;
typedef struct ShipDisc {
    ShipDiscEntry *entries;
    size_t count;
    size_t audio_tracks[100]; /* disc track number -> audio entry index; track 1 is data */
    uint32_t leadout;
    unsigned track_count;
    uint8_t mode;
    /* Non-null only while playing directly from a disc image. */
    void *image;
    bool (*read_extent)(void *image, uint32_t lba, size_t bytes, bool stream, void *out);
    size_t (*read_pcm)(void *image, unsigned track, uint32_t frame, size_t frames, int16_t *out);
    void (*close_image)(void *image);
} ShipDisc;
/* Metadata and optional image source; this does not implement timed CD commands. */
bool ship_disc_open(ShipDisc *, const char *manifest);
void ship_disc_close(ShipDisc *);
/* CdSearchFile: the first sector and the ISO record's size in bytes. */
bool ship_disc_search(const ShipDisc *, const char *name, int32_t *lba, uint32_t *bytes);
#endif

#include <emscripten/emscripten.h>
#include <libchdr/cdrom.h>
#include <libchdr/chd.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static chd_file *disc;
static uint8_t *hunk;
static uint32_t frames_per_hunk, cached_hunk;
static uint64_t frame_count;

EMSCRIPTEN_KEEPALIVE void disc_close(void)
{
    if (disc) chd_close(disc);
    disc = NULL;
    free(hunk);
    hunk = NULL;
}

EMSCRIPTEN_KEEPALIVE const char *disc_open(void)
{
    chd_error err = chd_open("/input/disc.chd", CHD_OPEN_READ, NULL, &disc);
    if (err != CHDERR_NONE) return chd_error_string(err);
    const chd_header *header = chd_get_header(disc);
    if (header->unitbytes != CD_FRAME_SIZE || !header->hunkbytes ||
        header->hunkbytes % CD_FRAME_SIZE) {
        disc_close();
        return "Not a CD CHD";
    }
    hunk = malloc(header->hunkbytes);
    if (!hunk) {
        disc_close();
        return "Cannot allocate the CHD hunk buffer";
    }
    frame_count = header->unitcount;
    frames_per_hunk = header->hunkbytes / CD_FRAME_SIZE;
    cached_hunk = UINT32_MAX;
    return NULL;
}

EMSCRIPTEN_KEEPALIVE const char *disc_track(uint32_t index)
{
    static char metadata[256];
    uint32_t size;
    chd_error err = chd_get_metadata(disc, CDROM_TRACK_METADATA2_TAG, index, metadata,
                                     sizeof metadata, &size, NULL, NULL);
    if (err == CHDERR_METADATA_NOT_FOUND)
        err = chd_get_metadata(disc, CDROM_TRACK_METADATA_TAG, index, metadata,
                               sizeof metadata, &size, NULL, NULL);
    if (err == CHDERR_METADATA_NOT_FOUND) return NULL;
    if (err != CHDERR_NONE || size >= sizeof metadata) return "";
    metadata[size] = '\0';
    return metadata;
}

EMSCRIPTEN_KEEPALIVE const char *disc_read(uint32_t frame, uint32_t frames, uint8_t *out)
{
    if ((uint64_t)frame + frames > frame_count) return "Track extends past the CHD";
    while (frames) {
        const uint32_t index = frame / frames_per_hunk;
        if (index != cached_hunk) {
            chd_error err = chd_read(disc, index, hunk);
            if (err != CHDERR_NONE) return chd_error_string(err);
            cached_hunk = index;
        }
        const uint32_t offset = frame % frames_per_hunk;
        uint32_t count = frames_per_hunk - offset;
        if (count > frames) count = frames;
        const uint8_t *src = hunk + offset * CD_FRAME_SIZE;
        for (uint32_t i = 0; i < count; ++i) {
            memcpy(out, src, CD_MAX_SECTOR_DATA);
            out += CD_MAX_SECTOR_DATA;
            src += CD_FRAME_SIZE;
        }
        frame += count;
        frames -= count;
    }
    return NULL;
}

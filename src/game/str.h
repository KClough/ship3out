/* The movie stream (libstr), delivered from the extracted .STR files. */
#ifndef WIPE_STR_H
#define WIPE_STR_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

/* CdlStop/CdlPause: the drive stops handing over sectors. */
void str_pause(void);

/* Portable stream core: direct extracted-file input, no SDK/controller or
 * guest memory. Returned frame bytes live until the next frame request. */
typedef struct {
    const uint8_t *header, *data;
    uint32_t lba, sectors;
} StrFrame;
void str_stream_start(uint64_t ticks, uint32_t lba, uint32_t mode);
bool str_frame_at(uint64_t ticks, StrFrame *frame);
uint64_t str_next_deadline(uint64_t ticks);

/* XA audio as 16-bit stereo at str_audio_rate(), without the SPU's CD input
 * volume, which the caller applies. */
size_t str_take_audio(int16_t *out, size_t frames);
int    str_audio_rate(void);

/* Bumped every time a stream starts. */
unsigned str_stream_serial(void);

#endif /* WIPE_STR_H */

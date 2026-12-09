#ifndef SHIP_FLAC_ENCODE_H
#define SHIP_FLAC_ENCODE_H

#include <SDL3/SDL_iostream.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* libFLAC on an SDL stream, for CD audio (44.1 kHz, 16-bit stereo): a
 * seek table every 10 s and Vorbis comments. The stream must be seekable;
 * libFLAC completes STREAMINFO and the seek table at the end. */
typedef struct FlacEncoder FlacEncoder;
typedef struct { const char *name, *value; } FlacTag;

/* frames: the exact number of stereo frames flac_write will be given. */
FlacEncoder *flac_open(SDL_IOStream *io, uint64_t frames, const FlacTag *tags, unsigned tag_count);
/* Interleaved left/right samples in host order. */
bool flac_write(FlacEncoder *flac, const int16_t *pcm, size_t frames);
/* Finishes the stream and frees the encoder; the stream stays open. */
bool flac_close(FlacEncoder *flac);

#endif

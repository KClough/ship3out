#include "flac_encode.h"

#include <FLAC/metadata.h>
#include <FLAC/stream_encoder.h>
#include <stdlib.h>

enum { RATE = 44100, CHUNK = 4096 };
/* -8 takes about twice -5's time for about 0.5% less; the Switch's A57s
 * keep -5. */
#ifdef __SWITCH__
enum { LEVEL = 5 };
#else
enum { LEVEL = 8 };
#endif

struct FlacEncoder {
    FLAC__StreamEncoder *encoder;
    FLAC__StreamMetadata *metadata[2]; /* seek table, Vorbis comments */
    SDL_IOStream *io;
    Sint64 base;
    FLAC__int32 pcm[CHUNK * 2];
};

static FLAC__StreamEncoderWriteStatus write_bytes(const FLAC__StreamEncoder *encoder, const FLAC__byte buffer[],
                                                  size_t bytes, uint32_t samples, uint32_t frame, void *data)
{
    (void)encoder, (void)samples, (void)frame;
    const FlacEncoder *flac = data;
    return SDL_WriteIO(flac->io, buffer, bytes) == bytes ? FLAC__STREAM_ENCODER_WRITE_STATUS_OK
                                                         : FLAC__STREAM_ENCODER_WRITE_STATUS_FATAL_ERROR;
}

static FLAC__StreamEncoderSeekStatus seek_to(const FLAC__StreamEncoder *encoder, FLAC__uint64 offset, void *data)
{
    (void)encoder;
    const FlacEncoder *flac = data;
    return SDL_SeekIO(flac->io, flac->base + (Sint64)offset, SDL_IO_SEEK_SET) < 0 ? FLAC__STREAM_ENCODER_SEEK_STATUS_ERROR
                                                                                 : FLAC__STREAM_ENCODER_SEEK_STATUS_OK;
}

static FLAC__StreamEncoderTellStatus tell(const FLAC__StreamEncoder *encoder, FLAC__uint64 *offset, void *data)
{
    (void)encoder;
    const FlacEncoder *flac = data;
    const Sint64 at = SDL_TellIO(flac->io);
    if (at < flac->base) return FLAC__STREAM_ENCODER_TELL_STATUS_ERROR;
    *offset = (FLAC__uint64)(at - flac->base);
    return FLAC__STREAM_ENCODER_TELL_STATUS_OK;
}

static void free_encoder(FlacEncoder *flac)
{
    FLAC__stream_encoder_delete(flac->encoder);
    for (unsigned i = 0; i < 2; ++i)
        if (flac->metadata[i]) FLAC__metadata_object_delete(flac->metadata[i]);
    free(flac);
}

FlacEncoder *flac_open(SDL_IOStream *io, uint64_t frames, const FlacTag *tags, unsigned tag_count)
{
    FlacEncoder *flac = calloc(1, sizeof *flac);
    if (!flac) return NULL;
    flac->io = io;
    flac->base = SDL_TellIO(io);
    flac->encoder = FLAC__stream_encoder_new();
    flac->metadata[0] = FLAC__metadata_object_new(FLAC__METADATA_TYPE_SEEKTABLE);
    flac->metadata[1] = FLAC__metadata_object_new(FLAC__METADATA_TYPE_VORBIS_COMMENT);
    FLAC__StreamEncoder *e = flac->encoder;
    bool ok = flac->base >= 0 && e && flac->metadata[0] && flac->metadata[1] &&
              FLAC__metadata_object_seektable_template_append_spaced_points_by_samples(flac->metadata[0], RATE * 10, frames) &&
              FLAC__metadata_object_seektable_template_sort(flac->metadata[0], true);
    for (unsigned i = 0; ok && i < tag_count; ++i) {
        FLAC__StreamMetadata_VorbisComment_Entry entry;
        ok = FLAC__metadata_object_vorbiscomment_entry_from_name_value_pair(&entry, tags[i].name, tags[i].value) &&
             FLAC__metadata_object_vorbiscomment_append_comment(flac->metadata[1], entry, false);
    }
    ok = ok && FLAC__stream_encoder_set_channels(e, 2) && FLAC__stream_encoder_set_bits_per_sample(e, 16) &&
         FLAC__stream_encoder_set_sample_rate(e, RATE) && FLAC__stream_encoder_set_compression_level(e, LEVEL) &&
         FLAC__stream_encoder_set_total_samples_estimate(e, frames) &&
         FLAC__stream_encoder_set_metadata(e, flac->metadata, 2) &&
         FLAC__stream_encoder_init_stream(e, write_bytes, seek_to, tell, NULL, flac) == FLAC__STREAM_ENCODER_INIT_STATUS_OK;
    if (ok) return flac;
    free_encoder(flac);
    return NULL;
}

bool flac_write(FlacEncoder *flac, const int16_t *pcm, size_t frames)
{
    while (frames) {
        const size_t take = frames < CHUNK ? frames : CHUNK;
        for (size_t i = 0; i < take * 2; ++i) flac->pcm[i] = pcm[i];
        if (!FLAC__stream_encoder_process_interleaved(flac->encoder, flac->pcm, (uint32_t)take)) return false;
        pcm += take * 2;
        frames -= take;
    }
    return true;
}

bool flac_close(FlacEncoder *flac)
{
    /* finish rewrites STREAMINFO (with the MD5) and the seek table. */
    const bool ok = FLAC__stream_encoder_finish(flac->encoder) &&
                    SDL_SeekIO(flac->io, 0, SDL_IO_SEEK_END) >= 0;
    free_encoder(flac);
    return ok;
}

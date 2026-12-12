#include "music_decode.h"

#include <SDL3/SDL_audio.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __EMSCRIPTEN__
#include "../web/asset.h"
typedef FILE MusicFile;
#else
#include <SDL3/SDL_iostream.h>
typedef SDL_IOStream MusicFile;
#endif

#if SHIP_MUSIC_CODECS
/* As src/dr_flac_impl.c, so both see one drflac struct. */
#define DR_FLAC_BUFFER_SIZE 65536
#include "dr_flac.h"
#ifdef __EMSCRIPTEN__
#include <errno.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/mem.h>
#include <libswresample/swresample.h>
#endif
#if SHIP_MUSIC_SNDFILE
#include <sndfile.h>
#endif
#endif

enum { MUSIC_CHANNELS = 2, MUSIC_RATE = 44100, MAX_CHANNELS = 8 };

struct ShipMusicDecoder {
    MusicFile *file;
    SDL_AudioStream *convert;
    int source_channels, stream_channels;
    int8_t channel_map[MAX_CHANNELS];
    bool remap, source_done, source_float;
    uint32_t wav_bytes_left;
#if SHIP_MUSIC_CODECS
    drflac *flac;
    ShipMusicTags *flac_tags; /* Used only during drflac_open_with_metadata. */
#if SHIP_MUSIC_SNDFILE
    SNDFILE *sndfile;
#endif
#ifdef __EMSCRIPTEN__
    struct {
        AVIOContext *io;
        AVFormatContext *format;
        AVCodecContext *codec;
        AVPacket *packet;
        AVFrame *frame;
        SwrContext *resampler;
        AVChannelLayout layout;
        int rate, sample_format;
        int stream;
        bool drain, done;
        int16_t *pcm;
        unsigned pcm_bytes;
        size_t at, frames;
    } av;
#endif
#endif
};

static size_t file_read(MusicFile *file, void *data, size_t bytes)
{
#ifdef __EMSCRIPTEN__
    return fread(data, 1, bytes, file);
#else
    return SDL_ReadIO(file, data, bytes);
#endif
}

static int64_t file_seek(MusicFile *file, int64_t offset, int origin)
{
#ifdef __EMSCRIPTEN__
    if (offset < LONG_MIN || offset > LONG_MAX || fseek(file, (long)offset, origin) != 0)
        return -1;
    return ftell(file);
#else
    return SDL_SeekIO(file, offset, origin == SEEK_CUR ? SDL_IO_SEEK_CUR :
                                    origin == SEEK_END ? SDL_IO_SEEK_END : SDL_IO_SEEK_SET);
#endif
}

static int64_t file_size(MusicFile *file)
{
#ifdef __EMSCRIPTEN__
    const long at = ftell(file);
    if (at < 0 || fseek(file, 0, SEEK_END) != 0) return -1;
    const long size = ftell(file);
    return fseek(file, at, SEEK_SET) == 0 ? size : -1;
#else
    return SDL_GetIOSize(file);
#endif
}

static const char *music_ext(const char *name)
{
    const char *ext = name ? strrchr(name, '.') : NULL;
    return ext ? ext : "";
}

static bool is_wave(const char *ext)
{
    return !SDL_strcasecmp(ext, ".wav") || !SDL_strcasecmp(ext, ".wave");
}

bool ship_music_decode_supported(const char *name)
{
    const char *ext = music_ext(name);
    if (is_wave(ext)) return true;
#if SHIP_MUSIC_CODECS
    if (!SDL_strcasecmp(ext, ".flac")) return true;
#if SHIP_MUSIC_SNDFILE || defined(__EMSCRIPTEN__)
    static const char *const extensions[] = {
        ".mp3", ".ogg", ".oga", ".opus", ".aif", ".aiff", ".aifc",
#ifdef __EMSCRIPTEN__
        ".aac", ".m4a", ".mp4", ".alac", ".wma", ".webm", ".mka",
#endif
    };
    for (size_t i = 0; i < SDL_arraysize(extensions); ++i)
        if (!SDL_strcasecmp(ext, extensions[i])) return true;
#endif
#endif
    return false;
}

static uint16_t le16(const uint8_t *bytes)
{
    return (uint16_t)(bytes[0] | bytes[1] << 8);
}

static uint32_t le32(const uint8_t *bytes)
{
    return bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static void copy_tag(char *dst, size_t capacity, const char *value, size_t bytes)
{
    size_t n = SDL_min(bytes, capacity - 1);
    const char *nul = memchr(value, '\0', n);
    if (nul) n = (size_t)(nul - value);
    else if (n < bytes) {
        /* Do not truncate in the middle of a UTF-8 code point. */
        while (n && ((unsigned char)value[n] & 0xc0) == 0x80) --n;
    }
    memcpy(dst, value, n);
    dst[n] = '\0';
}

static void read_wave_info(MusicFile *file, int64_t start, uint32_t bytes, ShipMusicTags *tags)
{
    uint8_t header[8];
    if (bytes < 4 || file_read(file, header, 4) != 4 || memcmp(header, "INFO", 4)) return;
    const int64_t end = start + bytes;
    for (int64_t pos = start + 4; pos + 8 <= end; ) {
        if (file_seek(file, pos, SEEK_SET) < 0 || file_read(file, header, sizeof header) != sizeof header)
            break;
        const uint32_t len = le32(header + 4);
        pos += 8 + (int64_t)len + (len & 1);
        if (pos > end) break;
        char *dst = !memcmp(header, "INAM", 4) ? tags->title :
                    !memcmp(header, "IART", 4) ? tags->artist : NULL;
        if (dst && !dst[0] && len) {
            char value[sizeof tags->title];
            size_t n = file_read(file, value, SDL_min(len, sizeof value));
            copy_tag(dst, sizeof value, value, n);
        }
        if (tags->title[0] && tags->artist[0]) break;
    }
}

/* SDL's layouts are in WAVE speaker-bit order. Add a silent speaker where the
 * source layout has no exact SDL counterpart (e.g. 3.0 or 5.0). */
static bool wave_layout(ShipMusicDecoder *d, SDL_AudioSpec *spec, uint32_t mask)
{
    enum { FL = 1, FR = 2, FC = 4, LFE = 8, BL = 16, BR = 32, BC = 256, SL = 512, SR = 1024 };
    static const unsigned layouts[] = {
        0, FC, FL | FR, FL | FR | LFE, FL | FR | BL | BR, FL | FR | LFE | BL | BR,
        FL | FR | FC | LFE | BL | BR, FL | FR | FC | LFE | BC | SL | SR,
        FL | FR | FC | LFE | BL | BR | SL | SR,
    };
    if (!mask || mask == layouts[spec->channels]) return true;
    if ((mask & (BL | BR | BC | SL | SR)) == (SL | SR))
        mask = (mask & ~(SL | SR)) | BL | BR;
    for (int n = spec->channels; n <= MAX_CHANNELS; ++n) {
        if (mask & ~layouts[n]) continue;
        int input = 0, output = 0;
        int8_t map[MAX_CHANNELS];
        for (unsigned bit = FL; bit <= SR; bit <<= 1) {
            if (layouts[n] & bit) map[output++] = (mask & bit) ? input++ : -1;
        }
        if (input != spec->channels) return false;
        if (n != spec->channels) {
            memcpy(d->channel_map, map, n * sizeof *map);
            d->remap = true;
            spec->channels = n;
        }
        return true;
    }
    return false;
}

static bool open_wave(ShipMusicDecoder *d, SDL_AudioSpec *spec, ShipMusicTags *tags)
{
    uint8_t header[12];
    if (file_read(d->file, header, sizeof header) != sizeof header ||
        memcmp(header, "RIFF", 4) || memcmp(header + 8, "WAVE", 4)) return false;
    const int64_t end = 8 + (int64_t)le32(header + 4);
    if (end < 12 || end > file_size(d->file)) return false;

    int64_t data = 0;
    uint32_t data_bytes = 0, mask = 0;
    int channels = 0, rate = 0;
    for (int64_t pos = 12; pos + 8 <= end; ) {
        if (file_seek(d->file, pos, SEEK_SET) < 0 || file_read(d->file, header, 8) != 8) return false;
        const uint32_t bytes = le32(header + 4);
        const int64_t start = pos + 8;
        pos = start + bytes + (bytes & 1);
        if (pos > end) return false;
        if (!memcmp(header, "fmt ", 4) && !channels) {
            uint8_t fmt[40];
            const size_t len = SDL_min(bytes, sizeof fmt);
            if (len < 16 || file_read(d->file, fmt, len) != len || le16(fmt + 14) != 16)
                return false;
            switch (le16(fmt)) {
            case 1: break; /* PCM */
            case 0xfffe: { /* WAVE_FORMAT_EXTENSIBLE with PCM subtype */
                static const uint8_t pcm_guid[] = { 1, 0, 0, 0, 0, 0, 16, 0, 128, 0, 0, 170, 0, 56, 155, 113 };
                if (len < 40 || le16(fmt + 16) < 22 || le16(fmt + 18) != 16 ||
                    memcmp(fmt + 24, pcm_guid, sizeof pcm_guid)) return false;
                mask = le32(fmt + 20);
                break;
            }
            default: return false;
            }
            channels = le16(fmt + 2);
            const uint32_t hz = le32(fmt + 4);
            if (channels < 1 || channels > MAX_CHANNELS || hz == 0 || hz > INT_MAX ||
                le16(fmt + 12) != channels * sizeof(int16_t)) return false;
            rate = (int)hz;
        } else if (!memcmp(header, "data", 4) && !data) {
            data = start;
            data_bytes = bytes;
        } else if (tags && (!tags->title[0] || !tags->artist[0]) && !memcmp(header, "LIST", 4)) {
            read_wave_info(d->file, start, bytes, tags);
        }
        if (channels && data && (!tags || (tags->title[0] && tags->artist[0]))) break;
    }
    const size_t frame_bytes = channels * sizeof(int16_t);
    if (!channels || !data || !data_bytes || data_bytes % frame_bytes ||
        file_seek(d->file, data, SEEK_SET) < 0) return false;
    *spec = (SDL_AudioSpec){ SDL_AUDIO_S16LE, channels, rate };
    if (!wave_layout(d, spec, mask)) return false;
    d->source_channels = channels;
    d->wav_bytes_left = data_bytes;
    return true;
}

#if SHIP_MUSIC_CODECS
static size_t flac_read(void *user, void *data, size_t bytes)
{
    return file_read(((ShipMusicDecoder *)user)->file, data, bytes);
}

static drflac_bool32 flac_seek(void *user, int offset, drflac_seek_origin origin)
{
    return file_seek(((ShipMusicDecoder *)user)->file, offset, origin == DRFLAC_SEEK_CUR ? SEEK_CUR :
                     origin == DRFLAC_SEEK_END ? SEEK_END : SEEK_SET) >= 0;
}

static drflac_bool32 flac_tell(void *user, drflac_int64 *offset)
{
#ifdef __EMSCRIPTEN__
    *offset = ftell(((ShipMusicDecoder *)user)->file);
#else
    *offset = SDL_TellIO(((ShipMusicDecoder *)user)->file);
#endif
    return *offset >= 0;
}

static void flac_metadata(void *user, drflac_metadata *metadata)
{
    if (metadata->type != DRFLAC_METADATA_BLOCK_TYPE_VORBIS_COMMENT) return;
    ShipMusicTags *tags = ((ShipMusicDecoder *)user)->flac_tags;
    drflac_vorbis_comment_iterator it;
    drflac_init_vorbis_comment_iterator(&it, metadata->data.vorbis_comment.commentCount,
                                       metadata->data.vorbis_comment.pComments);
    drflac_uint32 bytes;
    const char *entry;
    while ((!tags->title[0] || !tags->artist[0]) && (entry = drflac_next_vorbis_comment(&it, &bytes))) {
        if (bytes > 6 && !tags->title[0] && !SDL_strncasecmp(entry, "TITLE=", 6))
            copy_tag(tags->title, sizeof tags->title, entry + 6, bytes - 6);
        if (bytes > 7 && !tags->artist[0] && !SDL_strncasecmp(entry, "ARTIST=", 7))
            copy_tag(tags->artist, sizeof tags->artist, entry + 7, bytes - 7);
    }
}

static bool open_flac(ShipMusicDecoder *d, SDL_AudioSpec *spec, ShipMusicTags *tags)
{
    /* In particular, the browser's streamed FLAC encoder cannot update the
     * header, so totalPCMFrameCount can be zero even for a complete track. */
    d->flac_tags = tags;
    d->flac = tags ? drflac_open_with_metadata(flac_read, flac_seek, flac_tell, flac_metadata, d, NULL)
                   : drflac_open(flac_read, flac_seek, flac_tell, d, NULL);
    d->flac_tags = NULL;
    if (!d->flac || !d->flac->channels || d->flac->channels > MAX_CHANNELS) return false;
    d->source_channels = d->flac->channels;
    *spec = (SDL_AudioSpec){ SDL_AUDIO_S16, d->source_channels, (int)d->flac->sampleRate };
    /* Unlike SDL's 2.1 and 4.1 layouts, FLAC's 3.0 and 5.0 have a front center. */
    return wave_layout(d, spec, d->source_channels == 3 ? 0x07 : d->source_channels == 5 ? 0x37 : 0);
}

#if SHIP_MUSIC_SNDFILE
static sf_count_t sndfile_size(void *file)
{
    return file_size(file);
}

static sf_count_t sndfile_seek(sf_count_t offset, int origin, void *file)
{
    return file_seek(file, offset, origin);
}

static sf_count_t sndfile_read(void *data, sf_count_t bytes, void *file)
{
    return (sf_count_t)file_read(file, data, (size_t)bytes);
}

static sf_count_t sndfile_tell(void *file)
{
    return file_seek(file, 0, SEEK_CUR);
}

static bool open_sndfile(ShipMusicDecoder *d, SDL_AudioSpec *spec, ShipMusicTags *tags)
{
    SF_VIRTUAL_IO io = { .get_filelen = sndfile_size, .seek = sndfile_seek, .read = sndfile_read, .tell = sndfile_tell };
    SF_INFO info = {0};
    d->sndfile = sf_open_virtual(&io, SFM_READ, &info, d->file);
    if (!d->sndfile || info.channels < 1 || info.channels > MAX_CHANNELS) return false;
    d->source_channels = info.channels;
    const int subtype = info.format & SF_FORMAT_SUBMASK;
    /* Reading float files as shorts in libsndfile does not scale normalized samples. */
    d->source_float = subtype == SF_FORMAT_FLOAT || subtype == SF_FORMAT_DOUBLE;
    *spec = (SDL_AudioSpec){ d->source_float ? SDL_AUDIO_F32 : SDL_AUDIO_S16, info.channels, info.samplerate };
    if ((info.format & SF_FORMAT_TYPEMASK) == SF_FORMAT_OGG && info.channels > 2 && info.channels != 4) {
        /* Vorbis speaker order (also used by standard multichannel Opus). */
        static const int8_t maps[9][MAX_CHANNELS] = {
            [3] = { 0, 2, 1, -1, -1, -1 },
            [5] = { 0, 2, 1, -1, 3, 4 },
            [6] = { 0, 2, 1, 5, 3, 4 },
            [7] = { 0, 2, 1, 6, 5, 3, 4 },
            [8] = { 0, 2, 1, 7, 5, 6, 3, 4 },
        };
        memcpy(d->channel_map, maps[info.channels], sizeof d->channel_map);
        d->remap = true;
        if (info.channels < 6) spec->channels = 6;
    }
    if (tags) {
        const char *title = sf_get_string(d->sndfile, SF_STR_TITLE);
        const char *artist = sf_get_string(d->sndfile, SF_STR_ARTIST);
        if (title) SDL_utf8strlcpy(tags->title, title, sizeof tags->title);
        if (artist) SDL_utf8strlcpy(tags->artist, artist, sizeof tags->artist);
    }
    return true;
}
#endif

#ifdef __EMSCRIPTEN__
static int av_read_io(void *file, uint8_t *buf, int bytes)
{
    const size_t n = file_read(file, buf, (size_t)bytes);
    return n ? (int)n : ferror(file) ? AVERROR(EIO) : AVERROR_EOF;
}

static int64_t av_seek_io(void *file, int64_t offset, int whence)
{
    whence &= ~AVSEEK_FORCE;
    const int64_t at = whence == AVSEEK_SIZE ? file_size(file) : file_seek(file, offset, whence);
    return at < 0 ? AVERROR(EIO) : at;
}

static void av_tag(char *dest, size_t bytes, const AVStream *stream, const AVFormatContext *format, const char *key)
{
    const AVDictionaryEntry *entry = av_dict_get(stream->metadata, key, NULL, 0);
    if (!entry || !*entry->value) entry = av_dict_get(format->metadata, key, NULL, 0);
    if (entry) SDL_utf8strlcpy(dest, entry->value, bytes);
}

static bool open_av(ShipMusicDecoder *d, SDL_AudioSpec *spec, ShipMusicTags *tags)
{
    enum { BUFFER = 32 * 1024 };
    uint8_t *buffer = av_malloc(BUFFER);
    if (!buffer) return false;
    d->av.io = avio_alloc_context(buffer, BUFFER, 0, d->file, av_read_io, NULL, av_seek_io);
    if (!d->av.io) {
        av_free(buffer);
        return false;
    }
    d->av.format = avformat_alloc_context();
    if (!d->av.format) return false;
    d->av.format->pb = d->av.io;
    d->av.format->flags |= AVFMT_FLAG_CUSTOM_IO;
    d->av.format->probesize = 128 * 1024;
    d->av.format->max_analyze_duration = AV_TIME_BASE;
    if (avformat_open_input(&d->av.format, NULL, NULL, NULL) < 0 ||
        avformat_find_stream_info(d->av.format, NULL) < 0) return false;

    const AVCodec *decoder = NULL;
    d->av.stream = av_find_best_stream(d->av.format, AVMEDIA_TYPE_AUDIO, -1, -1, &decoder, 0);
    if (d->av.stream < 0) return false;
    const AVStream *stream = d->av.format->streams[d->av.stream];
    d->av.codec = avcodec_alloc_context3(decoder);
    d->av.packet = av_packet_alloc();
    d->av.frame = av_frame_alloc();
    if (!d->av.codec || !d->av.packet || !d->av.frame ||
        avcodec_parameters_to_context(d->av.codec, stream->codecpar) < 0) return false;
    d->av.codec->pkt_timebase = stream->time_base;
#ifdef __EMSCRIPTEN__
    /* Keep decoding on the calling thread; the browser worker pool is for the game. */
    d->av.codec->thread_count = 1;
#endif
    if (avcodec_open2(d->av.codec, decoder, NULL) < 0) return false;
    if (tags) {
        av_tag(tags->title, sizeof tags->title, stream, d->av.format, "title");
        av_tag(tags->artist, sizeof tags->artist, stream, d->av.format, "artist");
        if (!tags->artist[0]) av_tag(tags->artist, sizeof tags->artist, stream, d->av.format, "author");
    }
    *spec = (SDL_AudioSpec){SDL_AUDIO_S16, MUSIC_CHANNELS, MUSIC_RATE};
    return true;
}

static int receive_av(ShipMusicDecoder *d)
{
    for (;;) {
        const int result = avcodec_receive_frame(d->av.codec, d->av.frame);
        if (result != AVERROR(EAGAIN)) return result;
        if (d->av.drain) return AVERROR_EOF;

        int read;
        while ((read = av_read_frame(d->av.format, d->av.packet)) >= 0 && d->av.packet->stream_index != d->av.stream)
            av_packet_unref(d->av.packet);
        if (read == AVERROR_EOF) {
            d->av.drain = true;
            const int flush = avcodec_send_packet(d->av.codec, NULL);
            if (flush < 0) return flush;
        } else if (read < 0) {
            return read;
        } else {
            const int sent = avcodec_send_packet(d->av.codec, d->av.packet);
            av_packet_unref(d->av.packet);
            if (sent < 0 && sent != AVERROR_INVALIDDATA) return sent;
        }
    }
}

static bool refill_av(ShipMusicDecoder *d)
{
    while (!d->av.done) {
        av_frame_unref(d->av.frame);
        const int result = receive_av(d);
        if (result < 0) d->av.done = true;
        if (result < 0 && result != AVERROR_EOF) return false;
        const AVFrame *frame = result >= 0 ? d->av.frame : NULL;
        if (frame && (!d->av.resampler || d->av.rate != frame->sample_rate || d->av.sample_format != frame->format ||
                      av_channel_layout_compare(&d->av.layout, &frame->ch_layout))) {
            const AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
            swr_free(&d->av.resampler);
            av_channel_layout_uninit(&d->av.layout);
            if (swr_alloc_set_opts2(&d->av.resampler, &stereo, AV_SAMPLE_FMT_S16, MUSIC_RATE,
                                    &frame->ch_layout, frame->format, frame->sample_rate, 0, NULL) < 0 ||
                swr_init(d->av.resampler) < 0 || av_channel_layout_copy(&d->av.layout, &frame->ch_layout) < 0)
                return false;
            d->av.rate = frame->sample_rate;
            d->av.sample_format = frame->format;
        }
        if (!d->av.resampler) return false;
        const int available = swr_get_out_samples(d->av.resampler, frame ? frame->nb_samples : 0);
        if (available <= 0) return false;
        const size_t bytes_per_frame = MUSIC_CHANNELS * sizeof *d->av.pcm;
        if ((size_t)available > SIZE_MAX / bytes_per_frame) return false;
        av_fast_malloc(&d->av.pcm, &d->av.pcm_bytes, (size_t)available * bytes_per_frame);
        if (!d->av.pcm) return false;
        uint8_t *output[] = {(uint8_t *)d->av.pcm};
        const int frames = swr_convert(d->av.resampler, output, available,
                                       frame ? (const uint8_t *const *)frame->extended_data : NULL,
                                       frame ? frame->nb_samples : 0);
        if (frames < 0) return false;
        if (frames) {
            d->av.at = 0;
            d->av.frames = (size_t)frames;
            return true;
        }
    }
    return false;
}
#endif
#endif

ShipMusicDecoder *ship_music_decode_open(const char *path, const char *name, ShipMusicTags *tags)
{
    if (tags) *tags = (ShipMusicTags){0};
    if (!ship_music_decode_supported(name)) return NULL;
#ifdef __EMSCRIPTEN__
    MusicFile *file = ship_web_asset_open(path);
#else
    MusicFile *file = SDL_IOFromFile(path, "rb");
#endif
    if (!file) return NULL;
    ShipMusicDecoder *d = calloc(1, sizeof *d);
    if (!d) {
#ifdef __EMSCRIPTEN__
        fclose(file);
#else
        SDL_CloseIO(file);
#endif
        return NULL;
    }
    d->file = file;
    const char *ext = music_ext(name);
    SDL_AudioSpec source;
    bool ready = is_wave(ext) && open_wave(d, &source, tags);
#if SHIP_MUSIC_CODECS
    if (!ready && !SDL_strcasecmp(ext, ".flac")) ready = open_flac(d, &source, tags);
#if SHIP_MUSIC_SNDFILE
    else if (!ready && file_seek(file, 0, SEEK_SET) >= 0) ready = open_sndfile(d, &source, tags);
#elif defined(__EMSCRIPTEN__)
    else if (!ready && !is_wave(ext)) ready = open_av(d, &source, tags);
#endif
#endif
    if (!ready || source.freq <= 0 || source.freq > 1000000) goto fail;
    d->stream_channels = source.channels;
    const SDL_AudioSpec target = { SDL_AUDIO_S16, MUSIC_CHANNELS, MUSIC_RATE };
    if (d->remap || source.channels != target.channels || source.freq != target.freq || source.format != target.format) {
        d->convert = SDL_CreateAudioStream(&source, &target);
        if (!d->convert) goto fail;
    }
    return d;

fail:
    if (tags) *tags = (ShipMusicTags){0};
    ship_music_decode_close(d);
    return NULL;
}

static size_t read_source(ShipMusicDecoder *d, void *pcm, size_t frames)
{
#if SHIP_MUSIC_CODECS
    if (d->flac) return (size_t)drflac_read_pcm_frames_s16(d->flac, frames, pcm);
#if SHIP_MUSIC_SNDFILE
    if (d->sndfile) {
        const sf_count_t got = d->source_float ? sf_readf_float(d->sndfile, pcm, (sf_count_t)frames)
                                               : sf_readf_short(d->sndfile, pcm, (sf_count_t)frames);
        return got > 0 ? (size_t)got : 0;
    }
#endif
#ifdef __EMSCRIPTEN__
    if (d->av.codec) {
        size_t done = 0;
        int16_t *out = pcm;
        while (done < frames) {
            if (d->av.at == d->av.frames && !refill_av(d)) break;
            const size_t n = SDL_min(d->av.frames - d->av.at, frames - done);
            memcpy(out + done * MUSIC_CHANNELS, d->av.pcm + d->av.at * MUSIC_CHANNELS,
                   n * MUSIC_CHANNELS * sizeof *out);
            d->av.at += n;
            done += n;
        }
        return done;
    }
#endif
#endif
    const size_t frame_bytes = d->source_channels * sizeof(int16_t);
    const size_t want = SDL_min(frames, d->wav_bytes_left / frame_bytes) * frame_bytes;
    if (!want) return 0;
    const size_t got = file_read(d->file, pcm, want);
    d->wav_bytes_left = got < want ? 0 : d->wav_bytes_left - (uint32_t)got;
    return got / frame_bytes;
}

size_t ship_music_decode_read(ShipMusicDecoder *d, int16_t *stereo, size_t frames)
{
    if (!frames) return 0;
    if (!d->convert) return read_source(d, stereo, frames);

    const size_t output_frame_bytes = MUSIC_CHANNELS * sizeof *stereo;
    union { int16_t s16[2048]; float f32[1024]; } input;
    void *samples = d->source_float ? (void *)input.f32 : (void *)input.s16;
    const size_t input_frame_bytes = d->stream_channels * (d->source_float ? sizeof(float) : sizeof(int16_t));
    size_t done = 0;
    while (done < frames) {
        const size_t want = SDL_min(frames - done, INT_MAX / output_frame_bytes) * output_frame_bytes;
        const int got = SDL_GetAudioStreamData(d->convert, stereo + done * MUSIC_CHANNELS, (int)want);
        if (got < 0) break;
        if (got > 0) {
            done += (size_t)got / output_frame_bytes;
            continue;
        }
        if (d->source_done) break;
        const size_t n = read_source(d, samples, sizeof input / input_frame_bytes);
        if (!n) {
            d->source_done = true;
            if (!SDL_FlushAudioStream(d->convert)) break;
            continue;
        }
        if (d->remap) {
            /* Integer PCM only; work backward to expand into the same buffer. */
            for (size_t i = n; i-- > 0; ) {
                int16_t mapped[MAX_CHANNELS];
                for (int ch = 0; ch < d->stream_channels; ++ch) {
                    const int src = d->channel_map[ch];
                    mapped[ch] = src < 0 ? 0 : input.s16[i * d->source_channels + src];
                }
                memcpy(input.s16 + i * d->stream_channels, mapped, d->stream_channels * sizeof *mapped);
            }
        }
        if (!SDL_PutAudioStreamData(d->convert, samples, (int)(n * input_frame_bytes))) {
            d->source_done = true;
            break;
        }
    }
    return done;
}

void ship_music_decode_close(ShipMusicDecoder *d)
{
    if (!d) return;
    if (d->convert) SDL_DestroyAudioStream(d->convert);
#if SHIP_MUSIC_CODECS
    if (d->flac) drflac_close(d->flac);
#if SHIP_MUSIC_SNDFILE
    if (d->sndfile) sf_close(d->sndfile);
#endif
#ifdef __EMSCRIPTEN__
    swr_free(&d->av.resampler);
    av_channel_layout_uninit(&d->av.layout);
    av_frame_free(&d->av.frame);
    av_packet_free(&d->av.packet);
    avcodec_free_context(&d->av.codec);
    avformat_close_input(&d->av.format);
    if (d->av.io) {
        av_freep(&d->av.io->buffer);
        avio_context_free(&d->av.io);
    }
    av_free(d->av.pcm);
#endif
#endif
#ifdef __EMSCRIPTEN__
    fclose(d->file);
#else
    SDL_CloseIO(d->file);
#endif
    free(d);
}

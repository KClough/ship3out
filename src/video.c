#include "cli.h"
#include <SDL3/SDL.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/opt.h>
#include <libswscale/swscale.h>
#include <stdatomic.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>

enum { FPS = 60, RATE = 48000, SLOTS = 4 };
typedef struct { AVCodecContext *codec; AVStream *stream; AVFrame *frame; } Track;
typedef struct { SDL_Surface *image; int64_t tick; } Picture;
static Track video, sound;
static AVFormatContext *movie;
static AVPacket *packet;
static struct SwsContext *scale;
static SDL_AudioDeviceID device;
static SDL_AudioStream *mix;
static SDL_AudioSpec source;
static SDL_Thread *worker;
static SDL_Semaphore *ready;
static Picture queue[SLOTS];
static Uint64 audio_ns;
static atomic_int_fast64_t offset_ns;
static atomic_bool stopping, failed;
static atomic_uint head, tail;
static int64_t end_tick;
static Uint64 start_ns;
static bool game, started;
static int64_t last_tick = -1;
static unsigned dropped;
static char path[128];
int video_width, video_height;

extern bool __real_SDL_GetRenderOutputSize(SDL_Renderer *, int *, int *);
extern SDL_AudioDeviceID __real_SDL_OpenAudioDevice(SDL_AudioDeviceID, const SDL_AudioSpec *);
extern bool __real_SDL_RenderPresent(SDL_Renderer *);
extern void __real_SDL_Quit(void);

SDL_AudioDeviceID __wrap_SDL_OpenAudioDevice(SDL_AudioDeviceID id, const SDL_AudioSpec *spec)
{
    game = true; /* Ignore the standalone disc import window. */
    device = __real_SDL_OpenAudioDevice(id, spec);
    return device;
}

/* The game queries output size before composing each frame. Render at the
 * requested size, then fit a preview to the real window after readback.
 * The renderer owns its target, including across GPU adapter switches. */
bool __wrap_SDL_GetRenderOutputSize(SDL_Renderer *renderer, int *w, int *h)
{
    if (!game || !video_width || failed)
        return __real_SDL_GetRenderOutputSize(renderer, w, h);
    const SDL_PropertiesID props = SDL_GetRendererProperties(renderer);
    const char *key = "ship3out.capture.target";
    SDL_Texture *target = SDL_GetPointerProperty(props, key, NULL);
    if (!target) {
        target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET,
                                   video_width, video_height);
        if (!target || !SDL_SetTextureBlendMode(target, SDL_BLENDMODE_NONE) ||
            !SDL_SetPointerProperty(props, key, target)) goto error;
    }
    if (!SDL_SetRenderTarget(renderer, target)) goto error;
    if (w) *w = video_width;
    if (h) *h = video_height;
    return true;
error:
    fprintf(stderr, "[video] cannot render at %dx%d: %s\n", video_width, video_height, SDL_GetError());
    failed = true;
    return __real_SDL_GetRenderOutputSize(renderer, w, h);
}

/* Timestamp pictures on the playback clock. No encoding or file I/O here. */
static void SDLCALL postmix(void *unused, const SDL_AudioSpec *spec, float *samples, int bytes)
{
    (void)unused;
    if (failed) return;
    if (source.freq != spec->freq || source.channels != spec->channels) {
        source = *spec;
        if (!SDL_SetAudioStreamFormat(mix, spec, NULL)) { failed = true; return; }
    }
    if (!SDL_PutAudioStreamData(mix, samples, bytes)) { failed = true; return; }
    const Uint64 frames = bytes / (sizeof(float) * spec->channels);
    /* Interpolate between audio callbacks: an output buffer can be longer
     * than a video frame. Follow clock drift, not callback jitter. */
    int64_t delta = (int64_t)audio_ns - (int64_t)(SDL_GetTicksNS() - start_ns);
    offset_ns += (delta - offset_ns) / 16;
    audio_ns += (frames * SDL_NS_PER_SECOND + spec->freq / 2) / spec->freq;
}

static int64_t clock_tick(void)
{
    const int64_t elapsed = (int64_t)(SDL_GetTicksNS() - start_ns) + offset_ns;
    const Uint64 ns = elapsed > 0 ? (Uint64)elapsed : 0;
    return (ns * FPS + SDL_NS_PER_SECOND / 2) / SDL_NS_PER_SECOND;
}

#define TRY(call) do { int rc_ = (call); if (rc_ < 0) { \
    fprintf(stderr, "[video] %s: %s\n", #call, av_err2str(rc_)); return rc_; } } while (0)

static int open_track(Track *t, const char *name, int width, int height)
{
    const AVCodec *encoder = avcodec_find_encoder_by_name(name);
    if (!encoder) { fprintf(stderr, "[video] missing %s encoder\n", name); return -1; }
    AVCodecContext *c = t->codec = avcodec_alloc_context3(encoder);
    AVFrame *f = t->frame = av_frame_alloc();
    t->stream = avformat_new_stream(movie, NULL);
    if (!c || !f || !t->stream) return AVERROR(ENOMEM);
    if (movie->oformat->flags & AVFMT_GLOBALHEADER) c->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    if (t == &video) {
        c->width = f->width = width;
        c->height = f->height = height;
        c->pix_fmt = f->format = AV_PIX_FMT_YUV420P;
        c->time_base = (AVRational){1, FPS};
        c->framerate = t->stream->avg_frame_rate = (AVRational){FPS, 1};
        c->gop_size = 2 * FPS;
        c->bit_rate = 0; /* Let NVENC target quality without a bitrate budget. */
        c->colorspace = f->colorspace = AVCOL_SPC_BT709;
        c->color_range = f->color_range = AVCOL_RANGE_MPEG;
        const char *preset = width * height > 1920 * 1080 ? "p4" : "p6";
        TRY(av_opt_set(c->priv_data, "preset", preset, 0));
        TRY(av_opt_set(c->priv_data, "rc", "vbr", 0));
        TRY(av_opt_set(c->priv_data, "cq", "16", 0));
    } else {
        c->sample_fmt = f->format = AV_SAMPLE_FMT_FLT;
        c->sample_rate = f->sample_rate = RATE;
        c->time_base = (AVRational){1, RATE};
        c->ch_layout = f->ch_layout = (AVChannelLayout)AV_CHANNEL_LAYOUT_STEREO;
        c->bit_rate = 192000;
    }
    TRY(avcodec_open2(c, encoder, NULL));
    t->stream->time_base = c->time_base;
    TRY(avcodec_parameters_from_context(t->stream->codecpar, c));
    if (t == &sound) f->nb_samples = c->frame_size;
    return av_frame_get_buffer(f, 32);
}

static int encode(Track *t, AVFrame *frame)
{
    TRY(avcodec_send_frame(t->codec, frame));
    for (;;) {
        int rc = avcodec_receive_packet(t->codec, packet);
        if (rc == AVERROR(EAGAIN) || rc == AVERROR_EOF) return 0;
        TRY(rc);
        if (t == &video) packet->duration = 1;
        av_packet_rescale_ts(packet, t->codec->time_base, t->stream->time_base);
        packet->stream_index = t->stream->index;
        TRY(av_interleaved_write_frame(movie, packet));
    }
}

/* Keep a fixed canvas across resizes and fullscreen switches. */
static int convert(SDL_Surface *image)
{
    AVFrame *f = video.frame;
    enum AVPixelFormat fmt;
    switch (image->format) {
    case SDL_PIXELFORMAT_BGRA32: case SDL_PIXELFORMAT_BGRX32: fmt = AV_PIX_FMT_BGRA; break;
    case SDL_PIXELFORMAT_RGBA32: case SDL_PIXELFORMAT_RGBX32: fmt = AV_PIX_FMT_RGBA; break;
    default: {
        SDL_Surface *rgba = SDL_ConvertSurface(image, SDL_PIXELFORMAT_RGBA32);
        if (!rgba) return -1;
        int rc = convert(rgba);
        SDL_DestroySurface(rgba);
        return rc;
    }
    }
    const double fit = SDL_min((double)f->width / image->w, (double)f->height / image->h);
    const int w = SDL_clamp(((int)(image->w * fit + 1)) & ~1, 2, f->width);
    const int h = SDL_clamp(((int)(image->h * fit + 1)) & ~1, 2, f->height);
    static int src_w, src_h;
    static enum AVPixelFormat src_format;
    if (src_w != image->w || src_h != image->h || src_format != fmt) {
        scale = sws_getCachedContext(scale, image->w, image->h, fmt, w, h, AV_PIX_FMT_YUV420P,
                                     SWS_BILINEAR, NULL, NULL, NULL);
        if (!scale) return -1;
        const int *matrix = sws_getCoefficients(SWS_CS_ITU709);
        TRY(sws_setColorspaceDetails(scale, matrix, 1, matrix, 0, 0, 1 << 16, 1 << 16));
        src_w = image->w;
        src_h = image->h;
        src_format = fmt;
    }
    TRY(av_frame_make_writable(f));
    uint8_t *out[4] = {0};
    for (int p = 0; p < 3; ++p) {
        const int shift = p != 0;
        if (w != f->width || h != f->height)
            memset(f->data[p], p ? 128 : 16, (size_t)f->linesize[p] * (f->height >> shift));
        const int x = ((f->width - w) / 2 & ~1) >> shift;
        const int y = ((f->height - h) / 2 & ~1) >> shift;
        out[p] = f->data[p] + y * f->linesize[p] + x;
    }
    const uint8_t *in[] = {image->pixels, NULL, NULL, NULL};
    int pitch[] = {image->pitch, 0, 0, 0};
    return sws_scale(scale, in, pitch, 0, image->h, out, f->linesize);
}

static int drain_audio(int64_t *pts, bool final)
{
    AVFrame *f = sound.frame;
    const int bytes = sound.codec->frame_size * 2 * sizeof(float);
    for (;;) {
        int available = SDL_GetAudioStreamAvailable(mix);
        if (available < 0) return -1;
        if (!available || (!final && available < bytes)) return 0;
        TRY(av_frame_make_writable(f));
        int n = SDL_GetAudioStreamData(mix, f->data[0], bytes);
        if (n <= 0) return -1;
        f->nb_samples = n / (2 * sizeof(float));
        f->pts = *pts;
        *pts += f->nb_samples;
        TRY(encode(&sound, f));
    }
}

static int record(void)
{
    int64_t next = 0, samples = 0;
    for (;;) {
        SDL_WaitSemaphoreTimeout(ready, 25);
        bool done = stopping;
        unsigned i = tail;
        Picture frame = {0};
        if (i != head) {
            frame = queue[i % SLOTS];
            done = false;
        }
        /* Leave two ticks for a readback in flight. Otherwise hold the last
         * picture during pauses, loading screens and skipped presentations. */
        int64_t until = frame.image ? frame.tick : done ? end_tick : clock_tick() - 2;
        if (mix) TRY(drain_audio(&samples, false));
        while (next && next < until) {
            video.frame->pts = next++;
            TRY(encode(&video, video.frame));
        }
        if (frame.image) {
            TRY(convert(frame.image));
            SDL_DestroySurface(frame.image);
            ++tail;
            video.frame->pts = next++;
            TRY(encode(&video, video.frame));
        } else if (done) break;
    }
    if (mix) {
        if (!SDL_FlushAudioStream(mix)) return -1;
        TRY(drain_audio(&samples, true));
        TRY(encode(&sound, NULL));
    }
    TRY(encode(&video, NULL));
    fprintf(stderr, "[video] %lld frames at %d fps, %u queue drops\n", (long long)next, FPS, dropped);
    return 0;
}

static int SDLCALL run_encoder(void *unused)
{
    (void)unused;
    if (record() < 0) failed = true;
    if (av_write_trailer(movie) < 0) failed = true;
    return failed;
}

static int begin(SDL_Surface *image)
{
    time_t now = time(NULL);
    char stamp[32];
    strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", localtime(&now));
    snprintf(path, sizeof path, "ship3out-%s-%ld.mkv", stamp, (long)getpid());
    av_log_set_level(AV_LOG_WARNING);
    TRY(avformat_alloc_output_context2(&movie, NULL, "matroska", path));
    const double factor = SDL_min(1.0, SDL_min(3840.0 / image->w, 2160.0 / image->h));
    int w = SDL_max(2, (int)(image->w * factor + 1) & ~1);
    int h = SDL_max(2, (int)(image->h * factor + 1) & ~1);
    TRY(open_track(&video, "hevc_nvenc", w, h));
    if (device) {
        const SDL_AudioSpec target = {SDL_AUDIO_F32, 2, RATE};
        source = target;
        mix = SDL_CreateAudioStream(&source, &target);
        if (!mix) return -1;
        TRY(open_track(&sound, "libopus", 0, 0));
    }
    packet = av_packet_alloc();
    ready = SDL_CreateSemaphore(0);
    if (!packet || !ready) return -1;
    TRY(avio_open(&movie->pb, path, AVIO_FLAG_WRITE));
    TRY(avformat_write_header(movie, NULL));
    start_ns = SDL_GetTicksNS();
    if (mix && !SDL_SetAudioPostmixCallback(device, postmix, NULL)) return -1;
    worker = SDL_CreateThread(run_encoder, "record-video", NULL);
    if (!worker) return -1;
    fprintf(stderr, "[video] recording HEVC NVENC %dx%d at %d fps%s: %s\n", w, h, FPS, mix ? " + game audio" : " (no audio device)", path);
    return 0;
}

bool __wrap_SDL_RenderPresent(SDL_Renderer *renderer)
{
    if (game && !failed) {
        int64_t tick = started ? clock_tick() : 0;
        if (tick > last_tick) {
            unsigned i = head;
            if (i - tail == SLOTS) ++dropped;
            else {
                SDL_Surface *frame = SDL_RenderReadPixels(renderer, NULL);
                if (!frame || (!started && begin(frame) < 0)) {
                    fprintf(stderr, "[video] capture failed: %s\n", SDL_GetError());
                    SDL_DestroySurface(frame);
                    failed = true;
                } else {
                    started = true;
                    queue[i % SLOTS] = (Picture){frame, tick};
                    ++head;
                    SDL_SignalSemaphore(ready);
                }
            }
            last_tick = tick;
        }
    }
    if (game && video_width) {
        SDL_Texture *target = SDL_GetRenderTarget(renderer);
        if (target) {
            int w, h;
            if (!SDL_SetRenderTarget(renderer, NULL) || !__real_SDL_GetRenderOutputSize(renderer, &w, &h))
                return false;
            const float fit = SDL_min((float)w / video_width, (float)h / video_height);
            const float pw = video_width * fit, ph = video_height * fit;
            const SDL_FRect dst = {(w - pw) / 2, (h - ph) / 2, pw, ph};
            SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
            SDL_RenderClear(renderer);
            SDL_RenderTexture(renderer, target, NULL, &dst);
        }
    }
    return __real_SDL_RenderPresent(renderer);
}

void __wrap_SDL_Quit(void)
{
    if (mix) SDL_SetAudioPostmixCallback(device, NULL, NULL);
    if (worker) {
        end_tick = mix ? (int64_t)((audio_ns * FPS + SDL_NS_PER_SECOND / 2) / SDL_NS_PER_SECOND)
                       : clock_tick();
        stopping = true;
        SDL_SignalSemaphore(ready);
        SDL_WaitThread(worker, NULL);
    }
    while (tail != head) { SDL_DestroySurface(queue[tail % SLOTS].image); ++tail; }
    if (ready) SDL_DestroySemaphore(ready);
    if (mix) SDL_DestroyAudioStream(mix);
    sws_freeContext(scale);
    av_packet_free(&packet);
    av_frame_free(&video.frame);
    av_frame_free(&sound.frame);
    avcodec_free_context(&video.codec);
    avcodec_free_context(&sound.codec);
    if (movie) {
        if (movie->pb && avio_closep(&movie->pb) < 0) failed = true;
        avformat_free_context(movie);
    }
    if (started || failed) fprintf(stderr, "[video] %s: %s\n", failed ? "RECORDING FAILED" : "saved", path);
    __real_SDL_Quit();
}

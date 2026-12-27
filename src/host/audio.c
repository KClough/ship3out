#define _GNU_SOURCE
#include "audio.h"
#include "wipe/log.h"
#include "../r/r_profile.h"
#include <limits.h>
#include <stdio.h>

/* ---- sound --------------------------------------------------------------
 * SDL mixes a stream per source and resamples from the machine's clock
 * into the format of the currently bound playback device. */

static SDL_AudioDeviceID device;

#ifdef SHIP_AUDIO_QUEUE_MS
enum { AUDIO_LEAD_US = SHIP_AUDIO_QUEUE_MS * 1000, AUDIO_LIMIT_US = AUDIO_LEAD_US + 36000 };

static void SDLCALL sound_request(void *userdata, SDL_AudioStream *stream, int missing, int total)
{
    (void)stream;
    (void)total;
    Machine *m = userdata;
    if (missing > 0 && m->audio.spu_primed) {
        m->audio.spu_primed = false;
        ++m->audio.pending_underruns;
    }
}

static void submit_buffered_sound(Machine *m, int src, int rate, const int16_t *pcm, int frames)
{
    SDL_AudioStream *stream = m->stream[src];
    /* Serialize priming with the SDL reader: it must not drain the prefix before
     * the packet arrives or mark the stream dry while we are refilling it. */
    SDL_LockAudioStream(stream);
    SDL_AudioSpec output;
    SDL_GetAudioStreamFormat(stream, NULL, &output);
    const int queued_us = (int)((int64_t)(SDL_GetAudioStreamAvailable(stream) /
                                          (int)SDL_AUDIO_FRAMESIZE(output)) * 1000000 / output.freq);
    const bool primed = src == SRC_SPU ? m->audio.spu_primed : queued_us > 0;
    if (src == SRC_SPU) {
        /* Keep the scheduling reserve; correct only the slow difference
         * between the machine and playback clocks. */
        if (!primed) m->audio.filtered_us = AUDIO_LEAD_US;
        else m->audio.filtered_us += (queued_us - m->audio.filtered_us) * (2.0f * frames / rate);
        m->audio.correction = SDL_clamp((m->audio.filtered_us - AUDIO_LEAD_US) / 4000000.0f, -0.01f, 0.01f);
    }
    SDL_SetAudioStreamFrequencyRatio(stream, 1.0f + m->audio.correction);

    /* Align new/restarted side streams with the SPU packet from this reply.
     * CD-DA is already in the game SPU mix; XA arrives at its own rate. */
    const int target_us = src == SRC_SPU ? AUDIO_LEAD_US : m->audio.lead_us;
    int lead_us = queued_us;
    if (!primed && queued_us < target_us) {
        static const int16_t silence[2 * (LINK_RATE * (AUDIO_LIMIT_US / 1000) / 1000)];
        const int pad = (int)((int64_t)(target_us - queued_us) * rate / 1000000);
        if (!SDL_PutAudioStreamData(stream, silence, pad * 4)) {
            SDL_UnlockAudioStream(stream);
            return;
        }
        lead_us = target_us;
    }
    if (src == SRC_SPU) m->audio.lead_us = SDL_min(lead_us, AUDIO_LIMIT_US);
    const int room = (int)((int64_t)SDL_max(0, AUDIO_LIMIT_US - lead_us) * rate / 1000000);
    const int keep = SDL_min(room, frames);
    m->audio.clipped += frames - keep;
    const bool submitted = keep && SDL_PutAudioStreamData(stream, pcm + (frames - keep) * 2, keep * 4);
    unsigned underruns = 0;
    if (src == SRC_SPU) {
        if (submitted) m->audio.spu_primed = true;
        underruns = m->audio.pending_underruns;
        m->audio.pending_underruns = 0;
    }
    SDL_UnlockAudioStream(stream);

    if (src != SRC_SPU) return;
    const uint64_t now = SDL_GetTicksNS();
    if (!m->audio.report_ns) {
        m->audio.report_ns = now + 5 * SDL_NS_PER_SECOND;
        m->audio.min_us = queued_us;
    }
    m->audio.min_us = SDL_min(m->audio.min_us, queued_us);
    m->audio.max_us = SDL_max(m->audio.max_us, queued_us);
    m->audio.underruns += underruns;
    if (now >= m->audio.report_ns) {
        log_printf(stderr, LOG_NEUTRAL,
                   "audio [%s] SPU queue %d–%d ms before submit; %u underruns, %u clipped frames, %+d ppm\n",
                   m->name, m->audio.min_us / 1000, m->audio.max_us / 1000,
                   m->audio.underruns, m->audio.clipped, (int)(m->audio.correction * 1000000.0f));
        m->audio.report_ns = now + 5 * SDL_NS_PER_SECOND;
        m->audio.min_us = INT_MAX;
        m->audio.max_us = 0;
        m->audio.underruns = m->audio.clipped = 0;
    }
}
#else
enum { AUDIO_LEAD_US = 24000 };
#define AHEAD_FRAMES (LINK_RATE / 10)
#endif

static SDL_AudioStream *bind_stream(int rate)
{
    SDL_AudioSpec src = { SDL_AUDIO_S16LE, 2, rate };
    SDL_AudioStream *stream = SDL_CreateAudioStream(&src, NULL);
    const bool bound = stream && SDL_BindAudioStream(device, stream);
    if (!bound) {
        log_printf(stderr, LOG_DIFFERENCE, "SDL audio stream: %s\n", SDL_GetError());
        if (stream) SDL_DestroyAudioStream(stream);
        return NULL;
    }
    return stream;
}

static void clear_stream(Machine *m, int src)
{
    SDL_AudioStream *stream = m->stream[src];
    if (!stream) return;
#ifdef SHIP_AUDIO_QUEUE_MS
    if (src == SRC_SPU) SDL_LockAudioStream(stream);
#endif
    SDL_ClearAudioStream(stream);
#ifdef SHIP_AUDIO_QUEUE_MS
    if (src == SRC_SPU) {
        m->audio.spu_primed = false;
        SDL_UnlockAudioStream(stream);
    }
#endif
}

void play(Machine *m, int src, const int16_t *pcm, uint32_t frames, Route route, bool display_sync, bool music)
{
    if (src == SRC_XA) {
        if (m->last.xa_serial != m->xa_serial) clear_stream(m, SRC_XA);
        m->xa_serial = m->last.xa_serial;
    }
    if (!device || route == ROUTE_MUTE || !frames) return;
    int rate = src == SRC_XA ? (int)m->last.xa_rate : LINK_RATE;
    SDL_AudioStream **stream = &m->stream[src];
    if (!*stream) {
        *stream = bind_stream(rate);
        if (!*stream) return;
#ifdef SHIP_AUDIO_QUEUE_MS
        if (src == SRC_SPU) SDL_SetAudioStreamGetCallback(*stream, sound_request, m);
        if (src == SRC_XA)
            log_printf(stderr, LOG_NEUTRAL, "audio [%s] XA source: %d Hz\n", m->name, rate);
#endif
        if (src == SRC_XA) m->xa_rate = (uint32_t)rate;
    }
    if (src == SRC_XA && m->xa_rate != (uint32_t)rate) {
        SDL_AudioSpec spec = { SDL_AUDIO_S16LE, 2, rate };
        if (!SDL_SetAudioStreamFormat(*stream, &spec, NULL)) return;
        m->xa_rate = (uint32_t)rate;
#ifdef SHIP_AUDIO_QUEUE_MS
        log_printf(stderr, LOG_NEUTRAL, "audio [%s] XA source: %d Hz\n", m->name, rate);
#endif
    }
#ifndef SHIP_AUDIO_QUEUE_MS
    if (SDL_GetAudioStreamQueued(*stream) / 4 > AHEAD_FRAMES) return;
#endif
    SDL_SetAudioStreamGain(*stream, src == SRC_SPU || music ? 1.0f : 0.0f);
    /* Routing writes a copy: the machine's samples stay as emitted, for the comparison. */
    static int16_t routed[LINK_MAX_AUDIO * 2];
    if (route == ROUTE_LEFT || route == ROUTE_RIGHT) {
        int keep = route == ROUTE_LEFT ? 0 : 1;
        for (uint32_t i = 0; i < frames; i++) {
            routed[2 * i + keep] = (int16_t)((pcm[2 * i] + pcm[2 * i + 1]) / 2);
            routed[2 * i + (1 - keep)] = 0;
        }
        pcm = routed;
    }
#ifdef SHIP_AUDIO_QUEUE_MS
    (void)display_sync;
    submit_buffered_sound(m, src, rate, pcm, (int)frames);
#else
    if (display_sync) {
        /* Presentation can block the producer for a refresh. Prime a dry
         * stream with one PAL field plus slack before resuming playback. */
        SDL_LockAudioStream(*stream);
        if (SDL_GetAudioStreamAvailable(*stream) == 0) {
            static const int16_t silence[2 * (LINK_RATE * (AUDIO_LEAD_US / 1000) / 1000)];
            const int pad = SDL_min(rate, LINK_RATE) * (AUDIO_LEAD_US / 1000) / 1000;
            SDL_PutAudioStreamData(*stream, silence, pad * 4);
        }
        SDL_PutAudioStreamData(*stream, pcm, (int)(frames * 4));
        SDL_UnlockAudioStream(*stream);
    } else {
        SDL_PutAudioStreamData(*stream, pcm, (int)(frames * 4));
    }
#endif
}

void clear_sound(Machine *machines, int count)
{
    for (int i = 0; i < count; i++)
        for (int s = 0; s < SRC_COUNT; s++)
            clear_stream(&machines[i], s);
}

int host_start_media(void)
{
#ifdef __ANDROID__
    SDL_SetHintWithPriority(SDL_HINT_AUDIO_DEVICE_STREAM_ROLE, "Game", SDL_HINT_DEFAULT);
#endif
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        log_printf(stderr, LOG_DIFFERENCE, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    r_profile_init();
#ifdef __SWITCH__
    /* Each of the two audren wave buffers spans two complete 5 ms quanta:
     * missing one wakeup need not interrupt the voice. */
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "480");
#else
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "256");
#endif
    SDL_AudioSpec spec = {SDL_AUDIO_S16LE, 2, LINK_RATE};
#ifdef SHIP_AUDIO_QUEUE_MS
    /* Use the native output clock; SDL resamples the PSX sources once. */
    spec.freq = 48000;
#endif
    device = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
    if (device) {
#ifdef SHIP_AUDIO_QUEUE_MS
        SDL_AudioSpec output;
        int samples;
        if (SDL_GetAudioDeviceFormat(device, &output, &samples))
            log_printf(stderr, LOG_NEUTRAL, "audio device: %s, %d Hz, %d channels, %d frames\n",
                       SDL_GetCurrentAudioDriver(), output.freq, output.channels, samples);
#endif
        SDL_ResumeAudioDevice(device);
    } else log_printf(stderr, LOG_DIFFERENCE, "SDL audio: %s\n", SDL_GetError());
    return -1;
}

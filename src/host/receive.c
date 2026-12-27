#define _GNU_SOURCE
#include "audio.h"
#include "comparison.h"
#include "profile.h"
#include "receive.h"
#include "window.h"
#include "worker.h"
#include "wipe/log.h"
#include "../classic/classic_present.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Scaled pixels are for presentation only. Read the native feedback page
 * before another scene can draw over it, and only for explicit checks. */
const uint8_t *native_picture(const Machine *m)
{
    ClassicCache *cache = m->classic_rgb;
    if (!cache || cache->scale == 1) return m->rgb;
    const size_t bytes = (size_t)cache->width * cache->height * 3;
    if (cache->native_cap < bytes) {
        uint8_t *native = realloc(cache->native, bytes);
        if (!native) return NULL;
        cache->native = native;
        cache->native_cap = bytes;
    }
    classic_present_native(cache->renderer, cache->color, cache->native, cache->width, cache->height);
    return cache->native;
}

bool verification_hash(Machine *m)
{
    if (m->hash_valid) return true;
    if (m->last.picture == LINK_PICTURE_HASH) {
        m->hash = (uint64_t)m->last.hash_hi << 32 | m->last.hash_lo;
    } else if (m->last.picture == LINK_PICTURE_RGB || m->classic_rgb) {
        const uint8_t *rgb = native_picture(m);
        if (!rgb) return false;
        m->hash = link_picture_hash(rgb, (size_t)m->last.width * m->last.height * 3);
    } else {
        LinkAsk ask = {.scene_picture = LINK_PICTURE_CHECKPOINT};
        if (!io_full(m, &ask, sizeof ask, true) || !io_full(m, &m->hash, sizeof m->hash, false)) return false;
    }
    m->hash_valid = true;
    return true;
}

static bool receive_rgb(Machine *m, size_t bytes)
{
    if (bytes && m->classic_rgb) m->classic_rgb->serial = 0;
    m->classic_rgb = NULL;
    if (bytes > m->rgb_cap) {
        uint8_t *p = realloc(m->rgb, bytes);
        if (!p) return false;
        m->rgb = p;
        m->rgb_cap = bytes;
    }
    return io_full(m, m->rgb, bytes, false);
}

static bool receive_scene(Machine *m, const LinkFrame *f, uint32_t last_width, uint32_t last_height)
{
    if (f->scene_bytes && !m->scene && !(m->scene = malloc(LINK_MAX_SCENE))) return false;
    if (f->scene_bytes > LINK_MAX_SCENE || !io_full(m, m->scene, f->scene_bytes, false)) return false;
    if (f->video == LINK_VIDEO_NEW) {
        const uint32_t pitch = f->video_pitch;
        if (!f->rgb24 || !f->width || !f->height ||
            pitch < f->width * 3 || pitch > LINK_MAX_W * 3) return false;
        const size_t video_bytes = (size_t)pitch * f->height;
        if (video_bytes > m->video_cap) {
            uint8_t *p = realloc(m->video, video_bytes);
            if (!p) return false;
            m->video = p;
            m->video_cap = video_bytes;
        }
        if (!io_full(m, m->video, video_bytes, false)) return false;
        m->video_pitch = pitch;
        ++m->video_version;
    } else if (f->video_pitch ||
               (f->video != LINK_VIDEO_NONE &&
                (f->video != LINK_VIDEO_HELD || !m->video_pitch || !f->rgb24 ||
                 f->width != last_width || f->height != last_height))) {
        return false;
    } else if (f->video == LINK_VIDEO_NONE) {
        m->video_pitch = 0;
    }
    if (!f->ok) {
        log_printf(stderr, LOG_DIFFERENCE, "[%c] stopped: %s\n", tag_of(m), f->detail);
        return false;
    }
    return true;
}

/* The normal link reply, original scene and its interpolation endpoints stay
 * intact. Only the alternate renderer uses this temporary bank. */
bool frozen_picture(Machine *m, const DecodedScene *source, uint32_t distance, DecodedScene **out)
{
    LinkAsk ask = {.scene_picture = LINK_PICTURE_FROZEN, .scene_distance = distance};
    uint32_t bytes;
    if (!io_full(m, &ask, sizeof ask, true) || !io_full(m, &bytes, sizeof bytes, false) ||
        bytes > LINK_MAX_SCENE || !io_full(m, m->scene, bytes, false)) return false;
    if (!bytes) return true;
    DecodedScene *preview = calloc(1, sizeof *preview);
    if (!preview) return false;
    /* A preview cannot alias any live cache entry, even on the same serial. */
    preview->resource_epoch = (UINT64_C(1) << 63) | source->resource_epoch;
    preview->texture_version = (UINT64_C(1) << 63) | source->texture_version;
    char error[160];
    if (!scene_read(preview, m->scene, bytes, 0, error, sizeof error)) {
        log_printf(stderr, LOG_DIFFERENCE, "[G] paused scene: %s\n", error);
        scene_free(preview);
        free(preview);
        return false;
    }
    preview->motion = source->motion;
    preview->motion_version = source->motion_version;
    *out = preview;
    return true;
}

bool scene_matches(const DecodedScene *scene, const LinkFrame *frame, bool remastered)
{
    if (frame->video) return true;
    if (!scene->field.serial) return false;
    /* Classic front-end draws use native RGB, not a Classic 3D scene. */
    if (scene->field.head.flags & SCENE_FIELD_UI)
        return remastered ? frame->picture != LINK_PICTURE_RGB : frame->picture == LINK_PICTURE_RGB;
    return !!(scene->field.head.flags & SCENE_FIELD_CLASSIC) != remastered;
}

bool receive(Machine *m, Route route, const Demo *playback, bool display_sync, bool music, Osd *profile)
{
    const uint32_t last_width = m->last.width, last_height = m->last.height;
    const uint32_t previous_frame = m->last.frame;
    const uint64_t header = profile ? SDL_GetTicksNS() : 0;
    if (!io_full(m, &m->last, sizeof m->last, false)) {
        log_printf(stderr, LOG_DIFFERENCE, "[%c] the machine went away\n", tag_of(m));
        return false;
    }
    if (profile) osd_split(profile, PERF_HEADER_WAIT, header);
    if (m->last.width > LINK_MAX_W || m->last.height > LINK_MAX_H ||
        m->last.picture > LINK_PICTURE_NONE) return false;
    if (m->last.psx_count) {
        if (m->last.psx_count > LINK_PSX_TICKS) return false;
        if (!m->psx && !(m->psx = malloc(LINK_PSX_TICKS * sizeof *m->psx))) return false;
        if (!io_full(m, m->psx, m->last.psx_count * sizeof *m->psx, false)) return false;
        for (unsigned i = 0; i < m->last.psx_count; i++)
            if (!m->psx[i].count || m->psx[i].count > 15) return false;
    }
    m->hash_valid = false;
    if (m->last.frame != previous_frame || m->last.physics_steps) {
        const uint64_t now = SDL_GetTicksNS();
        if (m->last.frame != previous_frame) rate_push(&m->frames, now);
        for (uint32_t step = 0; step < m->last.physics_steps; ++step) rate_push(&m->physics, now);
    }
    const size_t bytes = m->last.picture == LINK_PICTURE_RGB ? (size_t)m->last.width * m->last.height * 3 : 0;
    if (!receive_rgb(m, bytes)) return false;
    const uint32_t frames[SRC_COUNT] = { m->last.spu_frames, m->last.cd_frames, m->last.xa_frames };
    const bool mute = demo_frame_hidden(playback, m->entered, &m->last);
    for (int s = 0; s < SRC_COUNT; s++) {
        if (!m->pcm[s] && !(m->pcm[s] = malloc(LINK_MAX_AUDIO * 4))) return false;
        if (frames[s] > LINK_MAX_AUDIO || !io_full(m, m->pcm[s], frames[s] * 4, false)) return false;
        if (!mute) play(m, s, m->pcm[s], frames[s], route, display_sync, music);
    }
    if (m->last.semantic_bytes && !m->semantic && !(m->semantic = malloc(LINK_MAX_SEMANTIC))) return false;
    if (m->last.semantic_bytes > LINK_MAX_SEMANTIC || !io_full(m, m->semantic, m->last.semantic_bytes, false))
        return false;
    if (m->last.spu_writes && !m->spu_writes && !(m->spu_writes = malloc(LINK_MAX_SPU_WRITES * sizeof *m->spu_writes)))
        return false;
    if (m->last.spu_writes > LINK_MAX_SPU_WRITES
        || !io_full(m, m->spu_writes, m->last.spu_writes * sizeof *m->spu_writes, false))
        return false;
    if (m->last.spu_state_bytes && !m->spu_state && !(m->spu_state = malloc(LINK_MAX_SPU_STATE))) return false;
    if (m->last.spu_state_bytes > LINK_MAX_SPU_STATE || !io_full(m, m->spu_state, m->last.spu_state_bytes, false))
        return false;
    const uint64_t scene_start = profile && m->last.scene_bytes ? SDL_GetTicksNS() : 0;
    if (!receive_scene(m, &m->last, last_width, last_height)) return false;
    if (scene_start) osd_split(profile, PERF_SCENE_TRANSFER, scene_start);
    const unsigned count = m->last.menu_glyphs;
    if (count > LINK_MENU_GLYPHS) return false;
    if (count || m->last.menu_view) {
        if (!m->menu && !(m->menu = malloc(sizeof *m->menu))) return false;
        const size_t menu_bytes = link_menu_bytes(count, m->last.menu_view);
        if (!io_full(m, m->menu, menu_bytes, false)) return false;
        for (unsigned i = 0; i < count; ++i) {
            const LinkMenuGlyph *g = &m->menu->glyphs[i];
            if (!g->w || !g->h || g->shape >= LINK_MENU_SHAPES || g->style >= LINK_MENU_STYLES ||
                !m->menu->shapes[g->shape].width || m->menu->shapes[g->shape].width > 32 ||
                g->x > LINK_MAX_W || g->y > LINK_MAX_H) return false;
        }
    }
    if (m->last.game_flags & LINK_GAME_MENU_FONT) {
        LinkMenuShape *letters = renderer_label.cached.shapes;
        if (!io_full(m, letters, LINK_MENU_LETTERS * sizeof *letters, false)) return false;
        for (unsigned i = 0; i < LINK_MENU_LETTERS; ++i)
            if (!letters[i].width || letters[i].width > 32) return false;
        menu_ink_clear(&renderer_label);
    }
    if (m->last.game_flags & LINK_GAME_PLAY_RECORDING &&
        (!io_full(m, m->recording_name, sizeof m->recording_name, false) ||
         !memchr(m->recording_name, 0, sizeof m->recording_name))) return false;
    if (!m->last.race_setup) return true;
    if (!io_full(m, &m->race_setup, sizeof m->race_setup, false)) return false;
    const uint32_t ghost_bytes = m->race_setup.ghost_bytes;
    if (ghost_bytes > LINK_TRIAL_MAX_BYTES) return false;
    if (ghost_bytes > m->race_ghost_cap) {
        uint8_t *ghost = realloc(m->race_ghost, ghost_bytes);
        if (!ghost) return false;
        m->race_ghost = ghost;
        m->race_ghost_cap = ghost_bytes;
    }
    return io_full(m, m->race_ghost, ghost_bytes, false);
}

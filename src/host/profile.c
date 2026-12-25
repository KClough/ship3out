#define _GNU_SOURCE
#include "profile.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void rate_push(RateRing *r, uint64_t now)
{
    r->ns[r->at] = now;
    r->at = (r->at + 1) % RATE_RING;
    if (r->n < RATE_RING) r->n++;
}

double rate_hz(const RateRing *r, uint64_t now)
{
    if (r->n < 2) return 0;
    size_t newest = (r->at + RATE_RING - 1) % RATE_RING, idx = newest, spanned = 0;
    if (now - r->ns[newest] > RATE_DEAD_NS) return 0;
    uint64_t oldest = r->ns[newest];
    for (size_t k = 1; k < r->n; k++) {
        idx = (idx + RATE_RING - 1) % RATE_RING;
        if (r->ns[newest] - r->ns[idx] > RATE_SPAN_NS) break;
        oldest = r->ns[idx];
        spanned = k;
    }
    return spanned && r->ns[newest] != oldest ? spanned * 1e9 / (double)(r->ns[newest] - oldest) : 0;
}

static const char *const phase_names[PHASE_DBG_COUNT] =
    { "input", "wait", "sync", "compare", "present" };
static uint64_t phase_ns[PHASE_DBG_COUNT], phase_mark;
static unsigned long phase_frames;
static bool phase_on;

void host_profile_init(void)
{
    const char *phases = getenv("SHIP3OUT_PHASES");
    phase_on = phases && *phases && strcmp(phases, "0");
}

void phase_begin(void) /* the turn's first phase starts here */
{
    if (!phase_on) return;
    phase_mark = SDL_GetTicksNS();
    phase_frames++;
}

void phase_split(int phase) /* `phase` ends; the next one starts */
{
    if (!phase_on) return;
    uint64_t now = SDL_GetTicksNS();
    phase_ns[phase] += now - phase_mark;
    phase_mark = now;
}

void phase_report(void)
{
    if (!phase_on || !phase_frames) return;
    uint64_t total = 0;
    for (int i = 0; i < PHASE_DBG_COUNT; i++) total += phase_ns[i];
    fputs("phases:", stderr);
    for (int i = 0; i < PHASE_DBG_COUNT; i++)
        fprintf(stderr, " %s %.2f", phase_names[i], phase_ns[i] / 1e6 / (double)phase_frames);
    fprintf(stderr, " ms/frame, total %.2f over %lu frames\n",
            total / 1e6 / (double)phase_frames, phase_frames);
}

bool perf_capture_sample(PerfCapture *capture, const Osd *osd, uint64_t now, uint64_t budget,
                                const LinkFrame *f, uint64_t replies, unsigned steps, bool turbo, bool vsync,
                                const RProfile *r)
{
    if (!capture->origin) capture->origin = now;
    if (!osd->last_present) return true;
    if (!capture->last || capture->last->count == PERF_BATCH_FRAMES) {
        /* OPAQUE DIAGNOSTIC BEGIN */
        const size_t extra = capture->opaque ? PERF_BATCH_FRAMES * sizeof(ROpaqueProfile) : 0;
        PerfBatch *batch = malloc(sizeof *batch + extra);
        /* OPAQUE DIAGNOSTIC END */
        if (!batch) return SDL_OutOfMemory();
        batch->next = NULL;
        batch->count = 0;
        if (capture->last) capture->last->next = batch;
        else capture->first = batch;
        capture->last = batch;
    }
    PerfSample *s = &capture->last->samples[capture->last->count++];
    /* OPAQUE DIAGNOSTIC BEGIN */
    ROpaqueProfile *opaque = capture->opaque ? &capture->last->opaque[capture->last->count - 1] : NULL;
    if (opaque) *opaque = (ROpaqueProfile){0};
    /* OPAQUE DIAGNOSTIC END */
    *s = (PerfSample){
        .elapsed = now - capture->origin, .frame_time = now - osd->last_present, .budget = budget,
        .ticks = ((uint64_t)f->instructions_hi << 32) | f->instructions_lo,
        .field = f->frame, .race_clock = f->race_clock, .replies = replies,
        .request_age = capture->request_ns ? now - capture->request_ns : 0, .overlap = capture->overlap,
        .steps = steps, .turbo = turbo, .vsync = vsync,
        .racing = f->phase == PHASE_RACE && f->race_clock && !f->halt && !f->loading,
    };
    memcpy(s->host, osd->pending, sizeof s->host);
    memcpy(s->game, osd->pending + PERF_GAME, sizeof s->game);
    if (r) {
        s->r_frame = r->frame;
        s->submitted = r->submissions;
        s->gpu_dropped = r->gpu_dropped;
        s->cached = r->cache_reused;
        s->raster_w = r->raster_w; s->raster_h = r->raster_h;
        s->output_w = r->output_w; s->output_h = r->output_h;
        s->tile_w = r->tile_w; s->tile_h = r->tile_h;
        s->tiles = r->tiles; s->passes = r->render_passes; s->depth_copies = r->depth_copies;
        memcpy(s->cpu, osd->pending + PERF_R, sizeof s->cpu);
        /* GPU results are sparse and refer to an earlier R frame, not this present. */
        if (r->gpu_state == R_GPU_READY && r->gpu_frame != capture->gpu_frame) {
            s->gpu_frame = capture->gpu_frame = r->gpu_frame;
            for (unsigned n = 0; n < R_GPU_STAGES; n++) s->gpu[n] = (uint64_t)(r->gpu_ms[n] * 1e6);
            s->gpu[R_GPU_STAGES] = (uint64_t)(r->gpu_total_ms * 1e6);
            /* OPAQUE DIAGNOSTIC BEGIN */
            if (opaque) *opaque = r->opaque;
            /* OPAQUE DIAGNOSTIC END */
        }
    }
    return true;
}

bool perf_capture_close(PerfCapture *capture)
{
    FILE *out = capture->file;
    fputs("elapsed_ms,frametime_ms,budget_ms,field,race_clock,machine_ticks,machine_replies,sim_steps,racing,turbo,vsync,"
          "r_frame,r_cached,r_submissions,gpu_frame,gpu_dropped,raster_w,raster_h,output_w,output_h,tile_w,tile_h,"
          "tiles,passes,depth_copies,"
          "input_ms,machine_roundtrip_ms,decode_ms,analysis_ms,render_ms,compose_ms,present_ms,pace_ms,"
          "g_game_ms,g_physics_ms,g_draw_ms,g_raster_ms,g_scene_ms,g_audio_ms,g_reply_ms,"
          "r_prepare_ms,r_track_models_ms,r_effects_ms,r_upload_ms,r_encode_ms,r_resolve_encode_ms,r_submit_ms,r_cpu_ms,"
          "gpu_upload_ms,gpu_opaque_ms,gpu_depth_ms,gpu_transparency_ms,gpu_resolve_ms,gpu_other_ms,gpu_total_ms,"
          "g_visit_ms,g_ask_wait_ms,reply_header_ms,scene_transfer_ms,request_to_present_ms,overlap", out);
    /* OPAQUE DIAGNOSTIC BEGIN */
    if (capture->opaque) {
        const char *const group[R_OPAQUE_GROUPS] = {
            [R_OPAQUE_CLEAR] = "clear", [R_OPAQUE_REAR_OVERLAYS] = "rear_overlays", [R_OPAQUE_SKY] = "sky",
            [R_OPAQUE_TRACK] = "track",
            [R_OPAQUE_MODELS] = "models", [R_OPAQUE_TRANSIENTS] = "transients",
        };
        for (unsigned g = 0; g < R_OPAQUE_GROUPS; g++)
            fprintf(out, ",gpu_opaque_%s_ms,gpu_opaque_%s_vertex,gpu_opaque_%s_fragment", group[g], group[g], group[g]);
        fputs(",gpu_cover_view_samples,gpu_cover_view_track,gpu_cover_view_world,"
              "gpu_cover_sky_total,gpu_cover_sky_track,gpu_cover_sky_world", out);
    }
    /* OPAQUE DIAGNOSTIC END */
    fputc('\n', out);
    while (capture->first) {
        PerfBatch *batch = capture->first;
        for (unsigned i = 0; i < batch->count; i++) {
            const PerfSample *s = &batch->samples[i];
            fprintf(out, "%.6f,%.6f,%.6f,%u,%u,%llu,%llu,%u,%d,%d,%d,%llu,%d,%llu,%llu,%llu,"
                         "%d,%d,%d,%d,%d,%d,%u,%u,%u",
                    s->elapsed / 1e6, s->frame_time / 1e6, s->budget / 1e6, s->field, s->race_clock,
                    (unsigned long long)s->ticks, (unsigned long long)s->replies, s->steps, s->racing, s->turbo, s->vsync,
                    (unsigned long long)s->r_frame, s->cached, (unsigned long long)s->submitted,
                    (unsigned long long)s->gpu_frame, (unsigned long long)s->gpu_dropped, s->raster_w, s->raster_h,
                    s->output_w, s->output_h, s->tile_w, s->tile_h, s->tiles, s->passes, s->depth_copies);
            for (unsigned n = 0; n < PERF_HOST_COUNT; n++) fprintf(out, ",%.6f", s->host[n] / 1e6);
            for (unsigned n = 0; n < PERF_VISIT - PERF_GAME; n++) fprintf(out, ",%.6f", s->game[n] / 1e6);
            for (unsigned n = 0; n <= R_CPU_STAGES; n++) fprintf(out, ",%.6f", s->cpu[n] / 1e6);
            for (unsigned n = 0; n <= R_GPU_STAGES; n++) {
                if (s->gpu_frame) fprintf(out, ",%.6f", s->gpu[n] / 1e6);
                else fputc(',', out);
            }
            for (unsigned n = PERF_VISIT - PERF_GAME; n < PERF_GAME_COUNT; n++) fprintf(out, ",%.6f", s->game[n] / 1e6);
            fprintf(out, ",%.6f,%d", s->request_age / 1e6, s->overlap);
            /* OPAQUE DIAGNOSTIC BEGIN */
            if (capture->opaque) {
                const ROpaqueProfile *opaque = &batch->opaque[i];
                for (unsigned g = 0; g < R_OPAQUE_GROUPS; g++) {
                    if (opaque->timed) fprintf(out, ",%.6f", opaque->ms[g]);
                    else fputc(',', out);
                    if (opaque->counted)
                        fprintf(out, ",%llu,%llu", (unsigned long long)opaque->vertex[g],
                                (unsigned long long)opaque->fragment[g]);
                    else fputs(",,", out);
                }
                if (opaque->covered) {
                    fprintf(out, ",%llu", (unsigned long long)opaque->view_area);
                    for (unsigned g = 0; g < R_COVER_METRICS; g++)
                        fprintf(out, ",%llu", (unsigned long long)opaque->coverage[g]);
                } else {
                    for (unsigned g = 0; g <= R_COVER_METRICS; g++) fputc(',', out);
                }
            }
            /* OPAQUE DIAGNOSTIC END */
            fputc('\n', out);
        }
        capture->first = batch->next;
        free(batch);
    }
    const bool ok = !ferror(out);
    return fclose(out) == 0 && ok;
}

#define _GNU_SOURCE
#include "capture.h"
#include "comparison.h"
#include "window.h"
#include "wipe/log.h"
#include "../shot_png.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static bool write_ppm(const char *path, const Machine *m)
{
    if (m->last.picture != LINK_PICTURE_RGB) return false;
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    fprintf(f, "P6\n%u %u\n255\n", m->last.width, m->last.height);
    size_t n = (size_t)m->last.width * m->last.height * 3;
    bool ok = fwrite(m->rgb, 1, n, f) == n;
    return fclose(f) == 0 && ok;
}

bool write_rgb_shot(const char *path, const Machine *m)
{
    if (!m->classic_rgb && m->last.picture != LINK_PICTURE_RGB) return false;
    const unsigned scale = m->classic_rgb ? m->classic_rgb->scale : 1;
    return ship_shot_png(path, m->last.width * scale, m->last.height * scale, 3, m->rgb);
}

bool write_shot(const char *dir, const Machine *m, const char *name)
{
    char path[1024];
    int len = snprintf(path, sizeof path, "%s/%s-%u.png", dir, name, m->last.frame);
    if (len >= 0 && len < (int)sizeof path && SDL_CreateDirectory(dir) &&
        ((m->kind == MACHINE_G && menu_ink_shot(&classic_menu, path, m->last.frame)) ||
         write_rgb_shot(path, m))) return true;
    log_printf(stderr, LOG_DIFFERENCE, "cannot write %s/%s-%u.png\n", dir, name, m->last.frame);
    return false;
}

/* R's picture read back from its target. */
bool write_r_shot(RGpu *r, const char *dir, uint32_t frame)
{
    char path[1024];
    int len = snprintf(path, sizeof path, "%s/r-%u.png", dir, frame);
    if (len < 0 || len >= (int)sizeof path) {
        log_printf(stderr, LOG_DIFFERENCE, "cannot write %s/r-%u.png: path too long\n", dir, frame);
        return false;
    }
    if (SDL_CreateDirectory(dir) &&
        (menu_ink_shot(&remastered_menu, path, frame) || r_gpu_shot(r, path))) return true;
    log_printf(stderr, LOG_DIFFERENCE, "cannot write %s: %s\n", path, SDL_GetError());
    return false;
}

/* Whether machine `index`'s own picture is on view; an R cell shows R's. */
bool picture_on_view(const ViewList *view, int focus, int index)
{
    for (unsigned c = 0; c < view->cell_count; c++)
        if ((focus < 0 || focus == (int)c) && !view->cells[c].r && !view->cells[c].classic &&
            (int)view->cells[c].machine == index)
            return true;
    return false;
}

/* One picture divergence: both machines as they drew the frame it began on,
 * so the pair can be diffed afterwards.  Named by episode, so a run's files
 * sort in the order the desyncs happened: e001-E.ppm, e001-G.ppm. */
void desync_shoot(const char *dir, unsigned n, const Machine *ref, const Machine *port, uint32_t race)
{
    char path[1024];
    for (int i = 0; i < 2; i++) {
        const Machine *m = i ? port : ref;
        if (!m->last.width) continue;
        snprintf(path, sizeof path, "%s/e%03u-%c.ppm", dir, n, tag_of(m));
        if (write_ppm(path, m)) printf("wrote %s\n", path);
        else log_printf(stderr, LOG_DIFFERENCE, "cannot write %s\n", path);
    }
    snprintf(path, sizeof path, "%s/index.txt", dir);
    FILE *f = fopen(path, "a");
    if (!f) return;
    fprintf(f, "e%03u race %u frames %u %u\n", n, race, ref->last.frame, port->last.frame);
    fclose(f);
}

static uint32_t retained_inputs(const DecodedScene *s)
{
    uint32_t crc=SDL_crc32(0,s,sizeof *s);
#define SPAN(ptr,bytes) do { if ((bytes)!=0) crc=SDL_crc32(crc,(ptr),(bytes)); } while (0)
#define ROWS(ptr,n) SPAN(ptr,(n)*sizeof *(ptr))
    ROWS(s->vram,SCENE_VRAM_W*SCENE_VRAM_H);
    ROWS(s->draws,s->draw_count);
    ROWS(s->points,s->point_count);
    ROWS(s->effects,s->effect_count);
    ROWS(s->step_effects,s->step_effect_count);
    ROWS(s->effect_cameras,s->effect_camera_count);
    ROWS(s->step_effect_cameras,s->step_effect_camera_count);
    SPAN(s->classic.instances,s->classic.instance_bytes);
    SPAN(s->remastered.instances,s->remastered.instance_bytes);
    ROWS(s->remastered.overlays,s->remastered.overlay_count);
    ROWS(s->classic.patches,s->classic.patch_count);
    for (unsigned i=0;i<=s->view_count;++i) {
        const ClassicPackets *p=i ? &s->classic.step[i-1] : &s->classic.retained;
        SPAN(p->packets,p->packet_bytes);
        ROWS(p->runs,p->run_count);
    }
#undef ROWS
#undef SPAN
    return crc;
}

bool check_retained(RetainedProbe *probe, SDL_Renderer *renderer, int limit,
                           ColourMode color, unsigned draws)
{
    const DecodedScene *scene = &probe->scene;
    const bool classic = scene->field.head.flags & SCENE_FIELD_CLASSIC;
    const int w = scene->field.display[2], h = scene->field.display[3];
    if (w <= 0 || h <= 0) return SDL_SetError("invalid retained viewport");
    const uint32_t inputs = retained_inputs(scene);
    ClassicPresent *present = NULL;
    RGpu *gpu = classic ? NULL : r_gpu_create(renderer, &limit);
    const size_t bytes = (size_t)w * h * 3;
    uint8_t *rgb = classic ? malloc(bytes) : NULL;
    bool ok = classic ? rgb != NULL : gpu != NULL;
    for (unsigned i = 0; ok && i < draws; ++i) {
        uint32_t crc;
        if (classic) {
            ok = classic_present_picture(&present, scene, 1, true, color, rgb, w, h, 1);
            if (!ok) break;
            crc = SDL_crc32(0, rgb, bytes);
        } else {
            ok = r_gpu_draw(gpu, scene, (RSample){.blend = 1}, w, h, 1, limit, color, w, h, 1) &&
                 r_gpu_check_redraw(gpu, &crc);
            if (!ok) break;
        }
        if (!probe->serial) probe->crc = crc;
        else if (crc != probe->crc)
            ok = SDL_SetError("scene %u redraw %u: %08x != %08x", probe->serial, i + 1, crc, probe->crc);
    }
    free(rgb);
    if (present) classic_present_free(present);
    if (gpu) r_gpu_destroy(gpu);
    if (ok && retained_inputs(scene) != inputs) return SDL_SetError("retained scene changed during draw");
    return ok;
}

bool compare_pixels(ClassicComparison *stats, const Machine *m, const uint8_t *replay,
                           unsigned replay_width, unsigned width, const char *dir)
{
    const unsigned w = m->last.width, h = m->last.height;
    const size_t bytes = (size_t)width * h * 3;
    stats->compared++;
    if (width == w && width == replay_width) {
        if (!memcmp(m->rgb, replay, bytes)) return true;
    } else {
        unsigned y = 0;
        while (y < h && !memcmp(m->rgb + y * w * 3, replay + y * replay_width * 3, width * 3)) y++;
        if (y == h) return true;
    }
    const bool first = stats->different++ == 0;
    uint8_t *diff = first ? malloc(bytes) : NULL;
    unsigned pixels = 0;
    for (unsigned y = 0; y < h; y++) {
        const uint8_t *a = m->rgb + y * w * 3, *b = replay + y * replay_width * 3;
        for (unsigned x = 0; x < width; x++) {
            const bool changed = memcmp(a + x * 3, b + x * 3, 3) != 0;
            pixels += changed;
            if (diff) memset(diff + (y * width + x) * 3, changed ? 255 : 0, 3);
        }
    }
    stats->pixels += pixels;
    if (!first) return false;
    const bool psx = m->kind == MACHINE_E;
    log_printf(stderr, LOG_DIFFERENCE, "%s: first difference at %c frame %u, differing pixels: %u\n",
               psx ? "E vs P" : "L vs C", tag_of(m), m->last.frame, pixels);
    const char *names[] = {psx ? "e" : "l", psx ? "p" : "c", "diff"};
    const uint8_t *images[] = {m->rgb, replay, diff};
    const unsigned widths[] = {w, replay_width, width};
    for (unsigned i = 0; i < 3; i++) {
        char path[1024];
        if (snprintf(path, sizeof path, "%s/%s-%s-%u-%s.png", dir, names[0], names[1], m->last.frame, names[i]) >= (int)sizeof path ||
            !images[i] || !ship_shot_png(path, widths[i], h, 3, images[i]))
            log_printf(stderr, LOG_DIFFERENCE, "cannot write %s\n", path);
        else printf("wrote %s\n", path);
    }
    free(diff);
    return false;
}

/* Retail's PAL display range clips to 509 columns. The core fetches
 * 508 pixels from VRAM and pads the last column with black. */
bool pal_scanout_pair(const Machine *e, const Machine *p)
{
    if (e->last.width != 509 || p->last.width != 512 ||
        e->last.height != 256 || p->last.height != 256) return false;
    for (unsigned y = 0; y < 256; y++) {
        const uint8_t *edge = e->rgb + (y * 509 + 508) * 3;
        if (edge[0] || edge[1] || edge[2]) return false;
    }
    return true;
}

/* Replace the previous run's capture pairs without touching other files. */
void wipe_shots(const char *dir)
{
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        const char *name = e->d_name;
        if (strcmp(name, "index.txt")) {
            if (name[0] != 'e') continue;
            const size_t digits = strspn(name + 1, "0123456789");
            const char *tag = name + 1 + digits;
            if (!digits || strlen(tag) != 6 || tag[0] != '-' || strcmp(tag + 2, ".ppm")) continue;
        }
        char path[1024];
        if (snprintf(path, sizeof path, "%s/%s", dir, name) >= (int)sizeof path) continue;
        if (remove(path)) log_printf(stderr, LOG_DIFFERENCE, "cannot remove %s\n", path);
    }
    closedir(d);
}

bool in_frames(const FrameRange *r, size_t n, uint32_t frame)
{
    for (size_t i = 0; i < n; i++)
        if (frame >= r[i].lo && frame <= r[i].hi) return true;
    return false;
}

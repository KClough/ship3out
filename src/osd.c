#include "osd.h"

#include <stdio.h>
#include <string.h>

void osd_add(Osd *osd, unsigned metric, uint64_t ns)
{
    if (metric < OSD_METRICS) osd->pending[metric] += ns;
}

void osd_sample(Osd *osd, unsigned metric, uint64_t ns)
{
    if (metric >= OSD_METRICS) return;
    osd->per_sample[metric] = true;
    ++osd->samples[metric];
    osd->pending[metric] += ns;
}

uint64_t osd_split(Osd *osd, unsigned metric, uint64_t mark)
{
    const uint64_t now = SDL_GetTicksNS();
    osd_add(osd, metric, now - mark);
    return now;
}

uint64_t osd_interval(const Osd *osd, unsigned index)
{
    if (index >= osd->count) return 0;
    return osd->history[(osd->at + OSD_HISTORY - osd->count + index) % OSD_HISTORY];
}

void osd_present(Osd *osd, uint64_t now)
{
    if (!osd->last_present || now <= osd->last_present) {
        osd->last_present = osd->window_start = now;
        memset(osd->pending, 0, sizeof osd->pending);
        memset(osd->samples, 0, sizeof osd->samples);
        return;
    }
    osd->history[osd->at] = now - osd->last_present;
    osd->at = (osd->at + 1) % OSD_HISTORY;
    if (osd->count < OSD_HISTORY) osd->count++;
    osd->last_present = now;
    ++osd->frames;
    for (unsigned i = 0; i < OSD_METRICS; ++i) {
        osd->totals[i] += osd->pending[i];
        osd->pending[i] = 0;
    }
    const uint64_t elapsed = now - osd->window_start;
    if (elapsed < 250000000) return;
    osd->fps = osd->frames * 1e9 / elapsed;
    osd->frame_ms = elapsed / (1e6 * osd->frames);
    osd->peak_ms = 0;
    for (unsigned i = 0; i < osd->count; ++i)
        osd->peak_ms = SDL_max(osd->peak_ms, osd_interval(osd, i) / 1e6);
    for (unsigned i = 0; i < OSD_METRICS; ++i) {
        const uint64_t samples = osd->per_sample[i] ? osd->samples[i] : osd->frames;
        if (samples) osd->ms[i] = osd->totals[i] / (1e6 * samples);
        osd->samples[i] = 0;
        osd->totals[i] = 0;
    }
    osd->window_start = now;
    osd->frames = 0;
}

/* MangoHud's visual hierarchy: quiet panel, coloured section labels, white
 * aligned values. Coordinates are scaled once so a narrow split view fits. */
static void ink(SDL_Renderer *renderer, OsdTone tone, Uint8 alpha)
{
    static const SDL_Color colors[] = {
        [OSD_NEUTRAL] = {222, 229, 235, 255}, [OSD_CPU] = {92, 190, 225, 255},
        [OSD_GPU] = {92, 211, 158, 255}, [OSD_WAIT] = {230, 185, 109, 255},
    };
    const SDL_Color color = colors[tone];
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, alpha);
}

static void graph(SDL_Renderer *renderer, const Osd *osd, float x, float y, float w, float h, double budget)
{
    double ceiling = SDL_max(33.333, budget * 2);
    for (unsigned i = 0; i < osd->count; ++i)
        ceiling = SDL_max(ceiling, osd_interval(osd, i) / 1e6 * 1.1);
    SDL_SetRenderDrawColor(renderer, 155, 167, 178, 45);
    SDL_RenderLine(renderer, x, y + h, x + w, y + h);
    if (budget > 0 && budget < ceiling) {
        const float line = y + h * (1 - budget / ceiling);
        SDL_RenderLine(renderer, x, line, x + w, line);
    }
    for (unsigned i = 1; i < osd->count; ++i) {
        const double before = osd_interval(osd, i - 1) / 1e6, after = osd_interval(osd, i) / 1e6;
        ink(renderer, budget > 0 && after > budget * 1.1 ? OSD_WAIT : OSD_GPU, 255);
        const float left = x + w * (OSD_HISTORY - osd->count + i - 1) / (OSD_HISTORY - 1);
        const float right = x + w * (OSD_HISTORY - osd->count + i) / (OSD_HISTORY - 1);
        SDL_RenderLine(renderer, left, y + h * (1 - before / ceiling), right, y + h * (1 - after / ceiling));
    }
}

void osd_rate_text(char *text, size_t size, double fps, double physics_hz)
{
    if (fps < 0) snprintf(text, size, "FPS n/a");
    else if (physics_hz < 0) snprintf(text, size, "%.1f FPS", fps);
    else snprintf(text, size, "%.1f FPS  %.1f physics steps/s", fps, physics_hz);
}

void osd_draw(SDL_Renderer *renderer, SDL_FRect cell, OsdMode mode, const Osd *osd, const OsdInfo *info)
{
    if (mode == OSD_CURRENT || cell.w < 32 || cell.h < 32) return;
    const unsigned rows = mode == OSD_FULL ? SDL_min(info->row_count, OSD_ROWS) : 0;
    const unsigned columns = mode == OSD_FULL && cell.h < 600 && rows > 18 ? 2 : 1;
    const unsigned body_rows = (rows + columns - 1) / columns;
    const float width = mode == OSD_FPS ? (info->physics_hz < 0 ? 104 : 304) : columns == 2 ? 512 : 320;
    const float column_width = width / columns;
    const float body_y = (columns == 2 ? 119 : 147) + (info->physics_hz >= 0 ? 13 : 0);
    const unsigned wrap = (unsigned)(width - 20) / 8;
    const unsigned status_chars = info->gpu_status ? (unsigned)strlen(info->gpu_status) : 0;
    const unsigned status_lines = (status_chars + wrap - 1) / wrap;
    unsigned detail_lines = info->detail && *info->detail ? 1 : 0;
    if (detail_lines)
        for (const char *c = info->detail; *c; ++c) detail_lines += *c == '\n';
    const float height = mode == OSD_FPS ? 28 : mode == OSD_GRAPH ? 114 :
        body_y + body_rows * 13 + 12 + status_lines * 10 + (status_lines ? 6 : 0) + detail_lines * 10;
    const float zoom = SDL_min(1.5f, SDL_min((cell.w - 16) / width, (cell.h - 16) / height));
    float old_x, old_y;
    SDL_GetRenderScale(renderer, &old_x, &old_y);
    SDL_BlendMode old_blend;
    SDL_GetRenderDrawBlendMode(renderer, &old_blend);
    SDL_Color old_color;
    SDL_GetRenderDrawColor(renderer, &old_color.r, &old_color.g, &old_color.b, &old_color.a);
    SDL_SetRenderScale(renderer, zoom, zoom);
    const float x = (cell.x + 8) / zoom, y = (cell.y + 8) / zoom;
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(renderer, 12, 16, 20, 208);
    SDL_RenderFillRect(renderer, &(SDL_FRect){x, y, width, height});
    char text[96];
    osd_rate_text(text, sizeof text, info->fps, mode == OSD_FULL ? -1 : info->physics_hz);
    ink(renderer, OSD_NEUTRAL, 255);
    SDL_RenderDebugText(renderer, x + (mode == OSD_FPS ? 10 : 34), y + 10, text);
    if (mode != OSD_FPS) {
        ink(renderer, OSD_GPU, 255);
        SDL_RenderDebugText(renderer, x + 10, y + 10, info->tag);
        SDL_SetRenderDrawColor(renderer, 155, 167, 178, 220);
        snprintf(text, sizeof text, "Present %5.2f ms  peak %6.2f ms", osd->frame_ms, osd->peak_ms);
        SDL_RenderDebugText(renderer, x + 10, y + 29, text);
        graph(renderer, osd, x + 10, y + 45, width - 20, columns == 2 ? 28 : 56, info->budget_ms);
        if (mode == OSD_FULL) {
            float row_y = y + body_y - 31 - (info->physics_hz >= 0 ? 13 : 0);
            if (columns == 2) {
                ink(renderer, OSD_NEUTRAL, 160);
                SDL_RenderDebugText(renderer, x + width - 74, y + 10, "Rows: ms");
            }
            ink(renderer, OSD_NEUTRAL, 230);
            snprintf(text, sizeof text, "%7.1f presents/s      %s %s", osd->fps,
                     info->turbo ? "TURBO" : "PACED", info->vsync ? "VSYNC" : "UNSYNC");
            SDL_RenderDebugText(renderer, x + 10, row_y, text);
            snprintf(text, sizeof text, "%7.1f PAL fields/s    Frame %u", info->fields, info->frame);
            SDL_RenderDebugText(renderer, x + 10, row_y + 13, text);
            if (info->physics_hz >= 0) {
                snprintf(text, sizeof text, "%7.1f physics steps/s", info->physics_hz);
                SDL_RenderDebugText(renderer, x + 10, row_y + 26, text);
            }
            for (unsigned i = 0; i < rows; ++i) {
                const OsdRow *row = &info->rows[i];
                const float row_x = x + (i / body_rows) * column_width;
                row_y = y + body_y + (i % body_rows) * 13;
                ink(renderer, row->tone, row->heading ? 255 : 200);
                SDL_RenderDebugText(renderer, row_x + (row->heading ? 10 : 18), row_y, row->label);
                if (row->ms >= 0) {
                    snprintf(text, sizeof text, columns == 2 ? "%6.2f" : "%7.2f ms", row->ms);
                    ink(renderer, OSD_NEUTRAL, 255);
                    SDL_RenderDebugText(renderer, row_x + column_width - (columns == 2 ? 58 : 90), row_y, text);
                }
            }
            row_y = y + body_y + body_rows * 13;
            if (status_lines) {
                ink(renderer, OSD_WAIT, 230);
                for (unsigned line = 0; line < status_lines; ++line) {
                    snprintf(text, sizeof text, "%.*s", (int)wrap, info->gpu_status + line * wrap);
                    SDL_RenderDebugText(renderer, x + 10, row_y + 3, text);
                    row_y += 10;
                }
                row_y += 6;
            }
            if (info->detail && *info->detail) {
                ink(renderer, OSD_NEUTRAL, 160);
                for (const char *line = info->detail; *line;) {
                    const size_t length = strcspn(line, "\n");
                    snprintf(text, sizeof text, "%.*s", (int)length, line);
                    SDL_RenderDebugText(renderer, x + 10, row_y + 3, text);
                    row_y += 10;
                    line += length;
                    if (*line) ++line;
                }
            }
        }
    }
    SDL_SetRenderScale(renderer, old_x, old_y);
    SDL_SetRenderDrawColor(renderer, old_color.r, old_color.g, old_color.b, old_color.a);
    SDL_SetRenderDrawBlendMode(renderer, old_blend);
}

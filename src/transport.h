/* Window-side playback controls. No game atlas or renderer-owned resources:
 * the same lettering and symbols also work on the touch pad. */
#ifndef SHIP_PLAYBACK_TRANSPORT_H
#define SHIP_PLAYBACK_TRANSPORT_H
#include <SDL3/SDL.h>
#include <stdbool.h>
#include <stdint.h>

enum TransportAction {
    TR_NONE, TR_BACK, TR_PLAY, TR_NEXT, TR_REWIND, TR_FAST, TR_CAMERA, TR_HUD, TR_EXIT, TR_SEEK
};

static const SDL_FColor tr_panel = {0.025f, 0.065f, 0.095f, 0.91f};
static const SDL_FColor tr_light = {0.94f, 0.99f, 1, 1};
static const SDL_FColor tr_dim = {0.65f, 0.76f, 0.81f, 1};
static const SDL_FColor tr_teal = {0.22f, 0.95f, 0.82f, 1};

/* Stroke centres on a 6 x 8 grid. Each pair is xy; a slash lifts the pen.
 * Use tabular figures so a running counter never moves its neighbours. */
static const char *const tr_paths[] = {
    ['0'] = "20 40 62 66 48 28 06 02 20", ['1'] = "02 30 38/08 68",
    ['2'] = "01 10 50 61 63 54 14 05 08 68", ['3'] = "00 50 61 63 54 24/54 65 67 58 08",
    ['4'] = "50 05 65/50 58", ['5'] = "60 00 04 54 65 67 58 08",
    ['6'] = "50 20 02 07 18 58 67 65 54 04", ['7'] = "00 60 28",
    ['8'] = "14 03 01 10 50 61 63 54 14 05 07 18 58 67 65 54",
    ['9'] = "38 66 61 50 10 01 03 14 64",
    ['A'] = "08 02 20 40 62 68/05 65", ['B'] = "08 00 50 61 63 54 04/54 65 67 58 08",
    ['C'] = "61 50 20 02 06 28 58 67", ['D'] = "08 00 40 62 66 48 08",
    ['E'] = "60 00 08 68/04 44", ['F'] = "60 00 08/04 44",
    ['G'] = "60 20 02 06 28 68 64 34", ['H'] = "00 08/60 68/04 64",
    ['I'] = "00 08", ['J'] = "20 60 66 48 18 07",
    ['K'] = "00 08/60 04 68", ['L'] = "00 08 68",
    ['M'] = "08 00 34 60 68", ['N'] = "08 00 68 60",
    ['O'] = "20 40 62 66 48 28 06 02 20", ['P'] = "08 00 50 61 63 54 04",
    ['Q'] = "20 40 62 66 48 28 06 02 20/45 68", ['R'] = "08 00 50 61 63 54 04/24 68",
    ['S'] = "60 10 01 03 14 54 65 67 58 08", ['T'] = "00 60/30 38",
    ['U'] = "00 06 28 48 66 60", ['V'] = "00 03 38 63 60",
    ['W'] = "00 08 34 68 60", ['X'] = "00 68/60 08",
    ['Y'] = "00 34 60/34 38", ['Z'] = "00 60 08 68",
    ['('] = "20 02 06 28", [')'] = "00 22 26 08", ['-'] = "04 64",
    ['.'] = "08 08", ['/'] = "60 08", ['|'] = "00 08",
};

static inline int tr_advance(int c)
{
    if (c == ' ' || c == '.' || c == '|' || c == 'I') return 5;
    if (c == '(' || c == ')') return 7;
    return 10;
}

static inline int tr_width(const char *text)
{
    int width = 0;
    for (; *text; ++text) width += tr_advance(SDL_toupper((unsigned char)*text));
    return width;
}

/* Snap the stems, not the advance: evenly weighted strokes even on small
 * panes, without accumulating rounding error across a long notice. */
static inline void tr_text(SDL_Renderer *renderer, const char *text, float x, float y, float unit, SDL_FColor ink)
{
    SDL_Vertex v[64 * 6];
    int n = 0;
    const float half = SDL_max(1, SDL_roundf(1.8f * unit)) * 0.5f;
    const float top = SDL_roundf(y - 4 * unit - half) + half;
    for (; *text; ++text) {
        const int c = SDL_toupper((unsigned char)*text);
        const char *p = c < (int)SDL_arraysize(tr_paths) ? tr_paths[c] : NULL;
        float ax = 0, ay = 0;
        bool join = false;
        while (p) {
            const float bx = SDL_roundf(x + (p[0] - '0') * unit) + half;
            const float by = top + SDL_roundf((p[1] - '0') * unit);
            if (join) {
                const float dx = bx - ax, dy = by - ay;
                float u = half, w = 0;
                if (dx || dy) {
                    const float k = half / SDL_sqrtf(dx*dx + dy*dy);
                    u = dx * k;
                    w = dy * k;
                }
                /* Square caps overlap at corners. A zero-length stroke is a dot. */
                v[n]   = (SDL_Vertex){{ax-u-w, ay-w+u}, ink, {0, 0}};
                v[n+1] = (SDL_Vertex){{ax-u+w, ay-w-u}, ink, {0, 0}};
                v[n+2] = (SDL_Vertex){{bx+u+w, by+w-u}, ink, {0, 0}};
                v[n+3] = v[n];
                v[n+4] = v[n+2];
                v[n+5] = (SDL_Vertex){{bx+u-w, by+w+u}, ink, {0, 0}};
                n += 6;
                if (n == (int)SDL_arraysize(v)) {
                    SDL_RenderGeometry(renderer, NULL, v, n, NULL, 0);
                    n = 0;
                }
            }
            if (!p[2]) break;
            ax = bx;
            ay = by;
            join = p[2] != '/';
            p += 3;
        }
        x += tr_advance(c) * unit;
    }
    if (n) SDL_RenderGeometry(renderer, NULL, v, n, NULL, 0);
}

/* Rounded panels, buttons and circular handles, all addressed by centre. */
static inline void tr_box(SDL_Renderer *renderer, float x, float y, float w, float h, float radius, SDL_FColor ink)
{
    static const float arc[] = {0, 0.38268343f, 0.70710678f, 0.92387953f, 1};
    SDL_Vertex v[21];
    int indices[60];
    v[0] = (SDL_Vertex){{x, y}, ink, {0, 0}};
    for (int i = 0; i < 20; ++i) {
        const float sx = i < 5 || i >= 15 ? 1 : -1, sy = i < 10 ? 1 : -1;
        const int j = (i / 5) % 2 ? 4 - i % 5 : i % 5;
        const float dx = w * 0.5f - radius + arc[4-j] * radius;
        const float dy = h * 0.5f - radius + arc[j] * radius;
        v[i+1] = (SDL_Vertex){{x + sx * dx, y + sy * dy}, ink, {0, 0}};
        indices[i*3] = 0;
        indices[i*3+1] = i + 1;
        indices[i*3+2] = (i+1) % 20 + 1;
    }
    SDL_RenderGeometry(renderer, NULL, v, SDL_arraysize(v), indices, SDL_arraysize(indices));
}

static inline void tr_icon(SDL_Renderer *renderer, enum TransportAction action, float x, float y, float s,
                           bool paused, bool touch, SDL_FColor ink)
{
    if (action == TR_PLAY && !paused) {
        tr_box(renderer, x - 5*s, y, 5*s, 19*s, s, ink);
        tr_box(renderer, x + 5*s, y, 5*s, 19*s, s, ink);
        return;
    }
    const bool reverse = action == TR_BACK || action == TR_REWIND || (touch && action == TR_FAST);
    const float dx = reverse ? -s : s;
    const bool step = action == TR_BACK || action == TR_NEXT;
    if (step) tr_box(renderer, x + 7*dx, y, 3*s, 16*s, 0.5f*s, ink);
    const int count = action == TR_REWIND ? 2 : action == TR_FAST ? (touch ? 3 : 2) : 1;
    const float height = (action == TR_PLAY ? 10 : 8) * s;
    const float width = (action == TR_PLAY ? 16 : step ? 12 : 10) * dx;
    const float left = x + (action == TR_PLAY ? -6 : step ? -8 : 0.5f - 5.5f*count) * dx;
    SDL_Vertex v[9];
    for (int i = 0; i < count; ++i) {
        const float base = left + 11*i*dx;
        v[i*3]   = (SDL_Vertex){{base, y - height}, ink, {0, 0}};
        v[i*3+1] = (SDL_Vertex){{base + width, y}, ink, {0, 0}};
        v[i*3+2] = (SDL_Vertex){{base, y + height}, ink, {0, 0}};
    }
    SDL_RenderGeometry(renderer, NULL, v, 3*count, NULL, 0);
}

static inline void transport_key(SDL_Renderer *renderer, SDL_FRect rect, const char *label, enum TransportAction action)
{
    const float x = rect.x + rect.w/2, y = rect.y + rect.h/2;
    if (label) {
        const int width = tr_width(label);
        const float unit = SDL_min(rect.w * 0.86f / width, rect.h / 20);
        tr_text(renderer, label, x - (width - 2)*unit/2, y, unit, tr_light);
    } else {
        tr_icon(renderer, action, x, y, SDL_min(rect.w / 44, rect.h / 34), false, true, tr_light);
    }
}

static inline void transport_notice(SDL_Renderer *renderer, SDL_FRect pane, const char *text, bool rewinding)
{
    const float width = tr_width(text) * 1.4f + (rewinding ? 62 : 38);
    const float s = SDL_min(pane.w / (width + 24), SDL_min(pane.h / 144, SDL_max(1, pane.h / 720)));
    if (s <= 0) return;
    const float x = pane.x + pane.w/2, y = pane.y + pane.h - 44*s;
    const float left = x - width*s/2;
    SDL_BlendMode prior;
    SDL_GetRenderDrawBlendMode(renderer, &prior);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    tr_box(renderer, x, y, width*s, 36*s, 9*s, tr_panel);
    if (rewinding) tr_icon(renderer, TR_REWIND, left + 24*s, y, s, false, false, tr_teal);
    else tr_box(renderer, left + 12*s, y, 3*s, 16*s, 1.5f*s, tr_teal);
    tr_text(renderer, text, left + (rewinding ? 48 : 24)*s, y, 1.4f*s, tr_light);
    SDL_SetRenderDrawBlendMode(renderer, prior);
}

/* Coordinates in the control row's local space, with play at the origin.
 * Keep pointer tests and ink on the same transform, including pane offsets. */
typedef struct {
    float x, y, scale, half, track;
    bool compact, exit;
#ifdef SHIP_LAB
    uint32_t marker; /* One-based event on a millisecond timeline, zero for input tapes. */
    const uint32_t *bookmarks;
    unsigned bookmark_count;
#endif
} TransportLayout;

static inline TransportLayout tr_layout(SDL_FRect pane, float density, bool exit)
{
    /* Wrap the counter and switches above the shuttle on narrow touch screens
     * rather than shrinking the five adjacent buttons to half a fingertip. */
    const bool compact = pane.w < 680*density;
    const float scale = SDL_max(density, SDL_max(1, pane.h / 720));
    const float s = SDL_min(scale, SDL_min(pane.w / (compact ? 360 : 768), pane.h / (compact ? 186 : 144)));
    return (TransportLayout){pane.x + pane.w/2, pane.y + pane.h - 50*s, s,
                             compact ? 158 : 348, compact ? -98 : -42, compact, .exit = exit};
}

static inline SDL_FPoint tr_centre(TransportLayout row, enum TransportAction action)
{
    static const int centres[] = {[TR_REWIND] = -104, [TR_BACK] = -52, [TR_PLAY] = 0,
                                  [TR_NEXT] = 52, [TR_FAST] = 104, [TR_CAMERA] = 206, [TR_HUD] = 304};
    if (action >= TR_CAMERA && (row.compact || row.exit))
        return (SDL_FPoint){row.half - 30 - 68*(TR_EXIT - action), row.compact ? -52 : 0};
    return (SDL_FPoint){centres[action], 0};
}

static inline enum TransportAction transport_hit(TransportLayout row, float x, float y, float *fraction)
{
    if (row.scale <= 0) {
        *fraction = 0;
        return TR_NONE;
    }
    x = (x - row.x) / row.scale;
    y = (y - row.y) / row.scale;
    *fraction = SDL_clamp((x + row.half) / (2*row.half), 0, 1);
    if (SDL_fabsf(y - row.track) <= 18 && SDL_fabsf(x) <= row.half + 12) return TR_SEEK;
    for (int a = TR_BACK; a <= (row.exit ? TR_EXIT : TR_HUD); ++a) {
        const SDL_FPoint c = tr_centre(row, a);
        const float radius = a < TR_CAMERA ? 25 : row.compact || row.exit ? 33 : 44;
        if (SDL_fabsf(y - c.y) < 24 && SDL_fabsf(x - c.x) <= radius) return (enum TransportAction)a;
    }
    return TR_NONE;
}

static inline void transport_draw(SDL_Renderer *renderer, TransportLayout row, uint32_t position, uint32_t total,
                                  bool paused, bool camera, bool hud, enum TransportAction hover)
{
    const float s = row.scale, x = row.x, y = row.y;
    if (s <= 0) return;
    SDL_BlendMode prior;
    SDL_GetRenderDrawBlendMode(renderer, &prior);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    tr_box(renderer, x, y + (row.track/2 + 6)*s, (row.half*2 + 36)*s, (48 - row.track)*s, 14*s, tr_panel);

    /* Input indices are one-based, including the seek preview. */
    const float fraction = total > 1 && position ? SDL_min(1, (float)(position-1) / (total-1)) : 0;
    const float left = x - row.half*s, track = y + row.track*s;
    const float end = left + 2*row.half*s*fraction;
    const float radius = hover == TR_SEEK ? 8*s : 6*s;
    tr_box(renderer, x, track, 2*row.half*s, 5*s, 2.5f*s, (SDL_FColor){0.26f, 0.34f, 0.39f, 1});
    if (end > left) tr_box(renderer, (left + end)/2, track, end-left + 5*s, 5*s, 2.5f*s, tr_teal);
#ifdef SHIP_LAB
    if (row.marker && total > 1) {
        const float mark = left + 2*row.half*s*(row.marker-1)/(total-1);
        tr_box(renderer, mark, track, 3*s, 17*s, s, (SDL_FColor){1, 0.74f, 0.32f, 1});
    }
    for (unsigned i = 0; i < row.bookmark_count && total > 1; ++i) {
        const uint32_t word = row.bookmarks[i];
        if (!word || word > total) continue;
        const float mark = left + 2*row.half*s*(word-1)/(total-1);
        tr_box(renderer, mark, track, 3*s, 17*s, s, (SDL_FColor){1, 0.74f, 0.32f, 1});
    }
#endif
    tr_box(renderer, end, track, 2*radius, 2*radius, radius, tr_light);

    static const char *const hints[] = {
        [TR_NONE] = "Inputs", [TR_BACK] = "Step back", [TR_PLAY] = "Pause", [TR_NEXT] = "Step forward",
        [TR_REWIND] = "Hold to rewind", [TR_FAST] = "Hold to fast-forward", [TR_CAMERA] = "Director camera",
        [TR_HUD] = "Toggle HUD", [TR_EXIT] = "Exit replay", [TR_SEEK] = "Scrub inputs",
    };
    const char *hint = hover == TR_PLAY && paused ? "Play" : hints[hover];
#ifdef SHIP_LAB
    if (row.marker && (hover == TR_NONE || hover == TR_SEEK)) hint = "Time (ms)";
#endif
    const float info = y - (row.compact ? 52*s : 0);
    const float available = row.compact ? 116 : 202;
    tr_text(renderer, hint, left, info - 10*s, SDL_min(1.1f, available/tr_width(hint))*s, tr_teal);
    char now[11], limit[14];
#ifdef SHIP_LAB
    if (row.marker) { if (position) --position; --total; }
#endif
    SDL_snprintf(now, sizeof now, "%u", (unsigned)position);
    SDL_snprintf(limit, sizeof limit, " / %u", (unsigned)total);
    const int digits = tr_width(now);
    const float unit = SDL_min(1.4f, available / (digits + tr_width(limit))) * s;
    tr_text(renderer, now, left, info + 10*s, unit, tr_light);
    tr_text(renderer, limit, left + digits*unit, info + 10*s, unit, tr_dim);

    for (int a = TR_BACK; a <= (row.exit ? TR_EXIT : TR_HUD); ++a) {
        const enum TransportAction action = (enum TransportAction)a;
        const SDL_FPoint centre = tr_centre(row, action);
        const float cx = x + centre.x*s, cy = y + centre.y*s;
        const bool hot = action == hover;
        const SDL_FColor highlight = {0.16f, 0.29f, 0.33f, 1};
        if (action >= TR_CAMERA) {
            const bool active = action == TR_CAMERA ? camera : action == TR_HUD && hud;
            const SDL_FColor fill = active ? (SDL_FColor){0.05f, 0.24f, 0.24f, 1} : (SDL_FColor){0.10f, 0.16f, 0.20f, 1};
            const char *label = action == TR_CAMERA ? "CAM" : action == TR_HUD ? "HUD" : "EXIT";
            const bool small = row.compact || row.exit;
            tr_box(renderer, cx, cy, (small ? 62 : 88)*s, 36*s, 8*s, hot ? highlight : fill);
            if (action != TR_EXIT) {
                const float dot = cx - (small ? 20 : 26)*s;
                tr_box(renderer, dot, cy, 8*s, 8*s, 4*s, active ? tr_teal : tr_dim);
                if (!active) tr_box(renderer, dot, cy, 5*s, 5*s, 2.5f*s, hot ? highlight : fill);
            }
            const float offset = action == TR_EXIT ? 0 : 7*s;
            tr_text(renderer, label, cx + offset - tr_width(label)*0.6f*s, cy, 1.2f*s, active ? tr_teal : tr_light);
        } else {
            const bool play = action == TR_PLAY;
            if (play) tr_box(renderer, cx, y, 44*s, 44*s, 22*s, hot ? tr_light : tr_teal);
            else if (hot) tr_box(renderer, cx, y, 44*s, 40*s, 9*s, highlight);
            tr_icon(renderer, action, cx, y, s, paused, false, play ? (SDL_FColor){0.02f, 0.10f, 0.14f, 1} : tr_light);
        }
    }
    SDL_SetRenderDrawBlendMode(renderer, prior);
}
#endif

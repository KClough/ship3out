#define _GNU_SOURCE
#include "lab.h"
#include "wipe/pal.h"
#include "../transport.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* Draw over the race in the same coordinate space as the director. The
 * transport below remains responsible for play, pause, stepping and scrubbing. */

static const SDL_FColor lab_amber = {1, 0.74f, 0.32f, 1};
static const SDL_FColor lab_red = {1, 0.48f, 0.46f, 1};

/* Four groups of four, wrapped as a unit. Zero means no button. */
static const struct {
    LabAction action;
    SDL_Scancode key;
    const char *label, *hint;
} lab_controls[] = {
    {LAB_NONE, SDL_SCANCODE_UNKNOWN, NULL, NULL},
    {LAB_BROWSE, SDL_SCANCODE_F6, "Cases", "F6 - Browse cases"},
    {LAB_PREV, SDL_SCANCODE_COMMA, "Prev", "Comma - Previous case"},
    {LAB_NEXT, SDL_SCANCODE_PERIOD, "Next", "Period - Next case"},
    {LAB_FILTER, SDL_SCANCODE_F, "Filter", "F - Show only flagged cases"},
    {LAB_START, SDL_SCANCODE_HOME, "Fork", "Home - Return to the fork"},
    {LAB_EVENT, SDL_SCANCODE_E, "Event", "E - Pause at the event"},
    {LAB_LOOP, SDL_SCANCODE_L, "Loop", "L - Loop this case"},
    {LAB_SLOW, SDL_SCANCODE_H, "Half", "H - Half speed"},
    {LAB_SWITCH, SDL_SCANCODE_B, "To PAL", "B - Switch branch at this time"},
    {LAB_DRIVE, SDL_SCANCODE_D, "Drive", "D - Take control"},
    {LAB_NONE, SDL_SCANCODE_M, "Data", "M - Reference metrics and paths"},
    {LAB_COMMENT, SDL_SCANCODE_C, "Note", "C - Add a comment to the next review"},
    {LAB_CONFIRM, SDL_SCANCODE_1, "Confirm", "1 - Confirm this case"},
    {LAB_REJECT, SDL_SCANCODE_2, "Reject", "2 - Reject this case"},
    {LAB_FLAG, SDL_SCANCODE_3, "Flag", "3 - Flag for another look"},
    {LAB_CLEAR, SDL_SCANCODE_0, "Clear", "0 - Clear verdict"},
    {LAB_POLICY, SDL_SCANCODE_I, "Hold", "I - Switch between recorded and held input at this time"},
    {LAB_NONE, SDL_SCANCODE_V, "Hide", "V - Fold or unfold controls"},
};
_Static_assert(SDL_arraysize(lab_controls) == LAB_FOLD + 1, "lab control grid");

static void lab_panel_press(Lab *l, int button)
{
    LabPanel *p = &l->panel;
    const LabAction action = lab_controls[button].action;
    if (l->editing && action != LAB_COMMENT) return;
    if (button == LAB_FOLD) p->folded = !p->folded;
    else if (action == LAB_NONE) p->metrics = !p->metrics;
    else {
        if (action == LAB_COMMENT) p->folded = false;
        l->action = action;
    }
}

bool lab_panel_event(Lab *l, SDL_Renderer *renderer, SDL_Event *event)
{
    LabPanel *p = &l->panel;
    if (event->type == SDL_EVENT_KEY_DOWN || event->type == SDL_EVENT_KEY_UP) {
        if (l->editing || event->key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI)) return false;
        for (int i = 1; i <= LAB_FOLD; ++i) {
            if (!lab_controls[i].key || event->key.scancode != lab_controls[i].key) continue;
            if (l->driving && lab_controls[i].action != LAB_DRIVE) return false;
            if (event->type == SDL_EVENT_KEY_DOWN && !event->key.repeat) lab_panel_press(l, i);
            return true;
        }
        return false;
    }
    if (l->driving) return false;
    if (event->type == SDL_EVENT_WINDOW_FOCUS_LOST || event->type == SDL_EVENT_WILL_ENTER_BACKGROUND ||
        event->type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || event->type == SDL_EVENT_WINDOW_SAFE_AREA_CHANGED) {
        p->down = p->hover = 0;
        return false;
    }
    const bool touch = event->type == SDL_EVENT_FINGER_DOWN || event->type == SDL_EVENT_FINGER_UP ||
                       event->type == SDL_EVENT_FINGER_MOTION || event->type == SDL_EVENT_FINGER_CANCELED;
    const bool motion = event->type == SDL_EVENT_MOUSE_MOTION;
    const bool press = event->type == SDL_EVENT_MOUSE_BUTTON_DOWN || event->type == SDL_EVENT_FINGER_DOWN;
    const bool release = event->type == SDL_EVENT_MOUSE_BUTTON_UP || event->type == SDL_EVENT_FINGER_UP;
    if (touch) {
        if (event->tfinger.touchID == SDL_MOUSE_TOUCHID) return true;
        if (!press && (!p->down || p->touch != event->tfinger.touchID || p->finger != event->tfinger.fingerID))
            return false;
        if (event->type == SDL_EVENT_FINGER_CANCELED) {
            p->down = p->hover = 0;
            return true;
        }
    } else {
        if (!motion && !press && !release) return false;
        if ((motion ? event->motion.which : event->button.which) == SDL_TOUCH_MOUSEID) return true;
        if (!motion && event->button.button != SDL_BUTTON_LEFT) return false;
        if ((p->down && p->touch) || (release && !p->down)) return false;
    }
    /* The director converts its own events. Never hand it already-scaled coordinates. */
    SDL_Event e = *event;
    if (!SDL_ConvertEventToRenderCoordinates(renderer, &e)) return false;
    const SDL_FPoint point = touch ? (SDL_FPoint){e.tfinger.x, e.tfinger.y} :
                             motion ? (SDL_FPoint){e.motion.x, e.motion.y} : (SDL_FPoint){e.button.x, e.button.y};
    const bool inside = SDL_PointInRectFloat(&point, &p->bar);
    if (press && p->down) return inside;
    p->hover = 0;
    if (inside) {
        for (int i = p->folded ? LAB_INPUT : 1; i <= LAB_FOLD; ++i)
            if (SDL_PointInRectFloat(&point, &p->buttons[i])) { p->hover = i; break; }
    }
    if (press && inside) {
        p->touch = touch ? e.tfinger.touchID : 0;
        p->finger = touch ? e.tfinger.fingerID : 0;
        p->down = p->hover ? p->hover : -1; /* Capture taps on the background too. */
    }
    if (!p->down) return false;
    if (release) {
        if (p->hover == p->down) lab_panel_press(l, p->down);
        if (touch) p->hover = 0;
        p->down = 0;
    }
    return true;
}

static void lab_label(SDL_Renderer *r, const char *text, float x, float y, float width, float size, SDL_FColor color)
{
    const int units = tr_width(text);
    const float u = SDL_min(size, width / units);
    tr_text(r, text, x - (units - 2)*u/2, y, u, color);
}

static SDL_FPoint lab_project(const LabPanel *p, const LabPoint *v)
{
    return (SDL_FPoint){p->plot.x + p->plot.w/2 + (v->x - p->cx)*p->zoom,
                        p->plot.y + p->plot.h/2 - (v->z - p->cz)*p->zoom};
}

/* Sample both traces on a common clock. Cache the projection, not the two
 * current markers: the latter use the exact same requests as the table. */
static void lab_paths(Lab *l, SDL_Renderer *r, SDL_FRect plot, const LabPoint *now[2], float s)
{
    LabPanel *p = &l->panel;
    if (p->case_number != l->index + 1 || !SDL_RectsEqualFloat(&plot, &p->plot)) {
        p->plot = plot;
        p->case_number = l->index + 1;
        const unsigned duration = l->cases[l->index].duration_ms;
        const LabPoint *sample[2][LAB_SAMPLES];
        float x0 = now[0]->x, x1 = x0, z0 = now[0]->z, z1 = z0;
        for (int b = 0; b < 2; ++b) {
            const LabTrack *t = &l->tracks[b];
            for (unsigned i = 0; i < LAB_SAMPLES; ++i) {
                const unsigned ms = i * duration / (LAB_SAMPLES - 1);
                const LabPoint *v = sample[b][i] = &t->points[lab_offset(t, ms)];
                x0 = SDL_min(x0, v->x); x1 = SDL_max(x1, v->x);
                z0 = SDL_min(z0, v->z); z1 = SDL_max(z1, v->z);
            }
        }
        p->cx = (x0 + x1)/2;
        p->cz = (z0 + z1)/2;
        p->zoom = SDL_min(plot.w / SDL_max(1, x1-x0), plot.h / SDL_max(1, z1-z0));
        for (int b = 0; b < 2; ++b)
            for (int i = 0; i < LAB_SAMPLES; ++i) p->path[b][i] = lab_project(p, sample[b][i]);
    }
    SDL_FColor prior;
    SDL_GetRenderDrawColorFloat(r, &prior.r, &prior.g, &prior.b, &prior.a);
    float vmax = 1;
    for (int b = 0; b < 2; ++b) {
        const SDL_FColor ink = b ? lab_amber : tr_teal;
        SDL_SetRenderDrawColorFloat(r, ink.r, ink.g, ink.b, 0.8f);
        SDL_RenderLines(r, p->path[b], LAB_SAMPLES);
        const float vx = now[b]->vx, vz = now[b]->vz;
        vmax = SDL_max(vmax, SDL_sqrtf(vx*vx + vz*vz));
    }
    for (int b = 0; b < 2; ++b) {
        const SDL_FColor ink = b ? lab_amber : tr_teal;
        SDL_FPoint m = lab_project(p, now[b]);
        m.x = SDL_clamp(m.x, plot.x, plot.x + plot.w);
        m.y = SDL_clamp(m.y, plot.y, plot.y + plot.h);
        SDL_SetRenderDrawColorFloat(r, ink.r, ink.g, ink.b, 1);
        SDL_RenderLine(r, m.x, m.y, m.x + now[b]->vx*16*s/vmax, m.y - now[b]->vz*16*s/vmax);
        const float radius = (b ? 3 : 5)*s;
        tr_box(r, m.x, m.y, 2*radius, 2*radius, radius, ink);
    }
    SDL_SetRenderDrawColorFloat(r, prior.r, prior.g, prior.b, prior.a);
}

static void lab_metrics(Lab *l, SDL_Renderer *r, unsigned ms, float right, float top, float room, float scale)
{
    const bool map = room >= 224*scale;
    const float s = SDL_min(scale, room / 108);
    if (s <= 0) return;
    const float x = right - 228*s, h = (map ? 224 : 108)*s;
    tr_box(r, x + 114*s, top + h/2, 228*s, h, 10*s, tr_panel);
    tr_text(r, "Traces", x + 12*s, top + 15*s, 1.1f*s, tr_light);
    tr_text(r, "Speed", x + 12*s, top + 39*s, 1.1f*s, tr_dim);
    tr_text(r, "Shield", x + 12*s, top + 59*s, 1.1f*s, tr_dim);
    tr_text(r, "Contact", x + 12*s, top + 79*s, 1.1f*s, tr_dim);
    const LabPoint *now[2];
    for (int b = 0; b < 2; ++b) {
        const LabTrack *t = &l->tracks[b];
        const LabPoint *v = now[b] = &t->points[lab_offset(t, ms)];
        const SDL_FColor color = b ? lab_amber : tr_teal;
        const float cx = x + (129 + b*63)*s;
        char text[20];
        SDL_snprintf(text, sizeof text, "%uX", l->cases[l->index].rate);
        lab_label(r, b ? text : "PAL", cx, top + 15*s, 50*s, 1.2f*s, color);
        const int values[] = {v->speed, v->shield, v->contact};
        for (int i = 0; i < 3; ++i) {
            if (i == 1) SDL_snprintf(text, sizeof text, "%.2f", values[i] / 256.0);
            else SDL_snprintf(text, sizeof text, "%d", values[i]);
            lab_label(r, text, cx, top + (39 + i*20)*s, 58*s, 1.15f*s, color);
        }
    }
    if (map) lab_paths(l, r, (SDL_FRect){x + 24*s, top + 113*s, 180*s, 87*s}, now, s);
}

void lab_panel_draw(Lab *l, SDL_Renderer *renderer, SDL_FRect pane, float density, uint32_t word)
{
    LabPanel *p = &l->panel;
    const LabCase *c = &l->cases[l->index];
    const LabPair *pair = &c->pair[l->recorded];
    const unsigned ms = lab_elapsed(l, word);
    const TransportLayout row = tr_layout(pane, density, true);
    const float room = row.y + (row.track - 18)*row.scale - pane.y;
    const float scale = SDL_max(density, SDL_max(1, pane.h / 720));
    const int cols = pane.w >= 1080*scale ? 16 : pane.w >= 548*scale || pane.w > pane.h ? 8 : 4;
    const int rows = LAB_GRID / cols;
    const float s = SDL_min(scale, SDL_min(pane.w / (cols*64 + 20), room / (68 + 54 + rows*38)));
    if (s <= 0) return;
    const float w = SDL_min(1200, pane.w/s - 16);
    const float x = pane.x + (pane.w - w*s)/2, y = pane.y + 8*s;
    const float cap = w - 24;
    const int lines = w >= 1000 ? 1 : w >= 544 ? 2 : 3;
    const float title_row = w < 860 ? 20 : 0;
    const float grid = 35 + title_row + 18*lines;
    const float h = p->folded ? 36 + title_row : grid + rows*38 + 6;
    p->bar = (SDL_FRect){x, y, w*s, h*s};
    SDL_BlendMode prior;
    SDL_GetRenderDrawBlendMode(renderer, &prior);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    tr_box(renderer, x + w*s/2, y + h*s/2, w*s, h*s, 10*s, tr_panel);

    const SDL_FColor branch = l->stale ? lab_red : l->side ? lab_amber : tr_teal;
    char count[40], timing[64], variant[12];
    SDL_snprintf(count, sizeof count, "Lab %u/%u", l->index + 1, l->count);
    SDL_snprintf(variant, sizeof variant, "%uX", c->rate);
    SDL_snprintf(timing, sizeof timing, "%s%s  %u / %u ms", l->stale ? "Stale " : "",
                 l->side ? variant : "PAL", ms, c->duration_ms);
    const float left = SDL_min(126, w*0.19f), right = SDL_min(264, w - left - 180);
    lab_label(renderer, count, x + (8 + left/2)*s, y + 18*s, left*s, 1.25f*s, tr_teal);
    const char *title = p->folded && *l->message ? l->message : pair->title;
    if (title_row) lab_label(renderer, title, x + w*s/2, y + 38*s, cap*s, 1.2f*s, tr_light);
    else tr_text(renderer, title, x + (18 + left)*s, y + 18*s,
                 SDL_min(1.42f, (w - left - right - 194)/tr_width(title))*s, tr_light);
    lab_label(renderer, timing, x + (w - 168 - right/2)*s, y + 18*s, right*s, 1.22f*s, branch);
    p->buttons[LAB_INPUT] = (SDL_FRect){x + (w-162)*s, y + 2*s, 102*s, 32*s};
    p->buttons[LAB_FOLD] = (SDL_FRect){x + (w-60)*s, y + 2*s, 54*s, 32*s};

    if (!p->folded) {
        char detail[168];
        SDL_FColor ink = tr_dim;
        if (l->editing || *l->comment) {
            SDL_snprintf(detail, sizeof detail, "%s  %s%s", l->editing ? "Edit note" : "Note", l->comment,
                         l->editing ? "|" : "");
            ink = tr_light;
        } else if (*l->message) {
            SDL_strlcpy(detail, l->message, sizeof detail);
            ink = lab_amber;
        } else if (p->hover > 0) {
            SDL_strlcpy(detail, lab_controls[p->hover].hint, sizeof detail);
            ink = tr_teal;
        } else {
            SDL_strlcpy(detail, pair->note, sizeof detail);
        }
        /* Reserve the same space for case notes, shortcuts and edits, so a
         * hover or a growing draft never moves the button under the finger. */
        char *line = detail;
        for (int i = 0; i < lines && *line; ++i) {
            char *next = NULL;
            if (i + 1 < lines && tr_width(line)*1.08f > cap) {
                const int limit = (int)(cap / 10.8f);
                next = line + limit;
                while (next > line && *next != ' ') --next;
                if (next == line) next = line + limit;
                if (*next == ' ') *next++ = 0;
                else next = NULL;
            }
            tr_text(renderer, line, x + 12*s, y + (40 + title_row + 18*i)*s, SDL_min(1.08f, cap/tr_width(line))*s, ink);
            if (!next) break;
            line = next;
        }
        const float pitch = (w-12)/cols;
        for (int i = 0; i < LAB_GRID; ++i)
            p->buttons[i+1] = (SDL_FRect){x + (6 + i%cols*pitch)*s, y + (grid + i/cols*38)*s, pitch*s, 38*s};
    }
    for (int i = p->folded ? LAB_INPUT : 1; i <= LAB_FOLD; ++i) {
        const SDL_FRect b = p->buttons[i];
        const LabAction a = lab_controls[i].action;
        const char *label = lab_controls[i].label;
        bool active = false;
        SDL_FColor accent = tr_teal;
        char swap[16];
        switch (a) {
        case LAB_NONE: if (i == LAB_FOLD) label = p->folded ? "Show" : "Hide"; else active = p->metrics; break;
        case LAB_FILTER: if (l->flagged_only) { label = "Flagged"; active = true; } break;
        case LAB_LOOP: active = l->loop; break;
        case LAB_SLOW: active = l->slow; break;
        case LAB_POLICY: label = l->recorded ? "Recorded" : "Hold"; active = true; break;
        case LAB_SWITCH:
            SDL_snprintf(swap, sizeof swap, "To %s", l->side ? "PAL" : variant);
            label = swap;
            accent = l->side ? tr_teal : lab_amber;
            break;
        case LAB_COMMENT: if (l->editing) label = "Done"; active = l->editing || *l->comment; break;
        case LAB_CONFIRM: active = !strcmp(pair->verdict, "confirm"); break;
        case LAB_REJECT: active = !strcmp(pair->verdict, "reject"); accent = lab_red; break;
        case LAB_FLAG: active = !strcmp(pair->verdict, "flag"); accent = lab_amber; break;
        default: break;
        }
        const bool disabled = (l->editing && a != LAB_COMMENT) || (a == LAB_POLICY && !c->pair[1].id[0]);
        const bool hot = !disabled && p->hover == i;
        const SDL_FColor dark = {0.04f, 0.10f, 0.14f, 1};
        SDL_FColor fill = hot ? (SDL_FColor){0.18f, 0.31f, 0.35f, 1} : (SDL_FColor){0.10f, 0.17f, 0.21f, 1};
        SDL_FColor ink = a == LAB_SWITCH || a == LAB_CONFIRM || a == LAB_REJECT || a == LAB_FLAG ? accent : tr_light;
        if (active || (hot && p->down == i)) { fill = hot ? tr_light : accent; ink = dark; }
        if (disabled) { fill = dark; ink = tr_dim; }
        tr_box(renderer, b.x + b.w/2, b.y + b.h/2, b.w - 4*s, b.h - 4*s, 7*s, fill);
        lab_label(renderer, label, b.x + b.w/2, b.y + b.h/2, b.w - 12*s, 1.13f*s, ink);
    }
    if (p->metrics) lab_metrics(l, renderer, ms, x + w*s, y + (h+6)*s, room - (h+20)*s, SDL_min(s, w*s/510));
    SDL_SetRenderDrawBlendMode(renderer, prior);
}

bool lab_event(Lab *l, SDL_Renderer *renderer, SDL_Event *event)
{
    if (l->editing && lab_text_event(l, event)) return true;
    if (l->browsing) return lab_browser_event(l, renderer, *event);
    if (l->driving && (event->type == SDL_EVENT_FINGER_DOWN || event->type == SDL_EVENT_MOUSE_BUTTON_DOWN)) {
        l->action = LAB_DRIVE;
        return true;
    }
    return lab_panel_event(l, renderer, event);
}


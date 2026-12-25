#include "lab.h"
#include "../transport.h"
#include <stdio.h>
#include <string.h>

/* Sorting changes the navigation order, not the current race or its review. */
enum { LAB_ROWS = 7 };

static int SDLCALL lab_compare(void *data, const void *left, const void *right)
{
    const Lab *l = data;
    const LabCase *first = left, *second = right;
    const LabPair *a = &first->pair[l->recorded && first->pair[1].id[0]];
    const LabPair *b = &second->pair[l->recorded && second->pair[1].id[0]];
    int order = 0;
    switch (l->sort) {
    case 1: order = strcmp(a->title, b->title); break;
    case 2: order = strcmp(a->category, b->category); break;
    case 3: order = strcmp(a->verdict, b->verdict); break;
    }
    if (order) return order;
    if (a->score != b->score) return a->score > b->score ? -1 : 1;
    return strcmp(a->id, b->id);
}

static void lab_sort(Lab *l, unsigned sort)
{
    const LabCase *c = &l->cases[l->index];
    char id[33];
    SDL_strlcpy(id, c->pair[c->pair[1].id[0] != 0].id, sizeof id);
    l->sort = sort;
    SDL_qsort_r(l->cases, l->count, sizeof *l->cases, lab_compare, l);
    for (unsigned i = 0; i < l->count; ++i) {
        c = &l->cases[i];
        if (!strcmp(c->pair[c->pair[1].id[0] != 0].id, id)) { l->index = l->choice = i; break; }
    }
}

void lab_browser_draw(Lab *l, SDL_Renderer *renderer, SDL_FRect pane)
{
    const float s = SDL_min(pane.w / 660, pane.h / 390);
    const float x = pane.x + pane.w / 2 - 320*s, y = pane.y + pane.h / 2 - 180*s;
    l->bounds = (SDL_FRect){x, y, 640*s, 360*s};
    tr_box(renderer, x+320*s, y+180*s, 640*s, 360*s, 12*s, tr_panel);
    static const char *const titles[] = {"Gap", "Track", "Category", "Review"};
    for (unsigned i = 0; i < 4; ++i) {
        const float cx = x+(80+160*i)*s;
        tr_text(renderer, titles[i], cx - 0.65f*s*tr_width(titles[i]), y+20*s, 1.3f*s, i == l->sort ? tr_teal : tr_light);
    }
    char label[96];
    const unsigned start = l->choice / LAB_ROWS * LAB_ROWS;
    for (unsigned i = start; i < SDL_min(start + LAB_ROWS, l->count); ++i) {
        const LabCase *c = &l->cases[i];
        const LabPair *pair = &c->pair[l->recorded && c->pair[1].id[0]];
        const float cy = y+(60+40*(i-start))*s;
        if (i == l->choice) tr_box(renderer, x+320*s, cy, 620*s, 36*s, 4*s, (SDL_FColor){0.1f,0.36f,0.39f,1});
        snprintf(label, sizeof label, "%u", pair->score);
        tr_text(renderer, label, x+18*s, cy, s, tr_teal);
        snprintf(label, sizeof label, "%ux  %s", c->rate, pair->title);
        tr_text(renderer, label, x+105*s, cy, s * SDL_min(1.1f, 404.0f / tr_width(label)), tr_light);
        tr_text(renderer, *pair->verdict ? pair->verdict : "New", x+530*s, cy, s, tr_dim);
    }
    snprintf(label, sizeof label, "%u / %u    Close", l->choice+1, l->count);
    tr_text(renderer, "Prev", x+48*s, y+340*s, 1.2f*s, tr_teal);
    tr_text(renderer, label, x+(320-0.55f*tr_width(label))*s, y+340*s, 1.1f*s, tr_light);
    tr_text(renderer, "Next", x+540*s, y+340*s, 1.2f*s, tr_teal);
}

bool lab_browser_event(Lab *l, SDL_Renderer *renderer, SDL_Event event)
{
    int move = 0;
    if (event.type == SDL_EVENT_KEY_DOWN) {
        switch (event.key.scancode) {
        case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_F6: l->action = LAB_BROWSE; break;
        case SDL_SCANCODE_TAB: lab_sort(l, (l->sort + 1) % 4); break;
        case SDL_SCANCODE_UP: move = -1; break;
        case SDL_SCANCODE_DOWN: move = 1; break;
        case SDL_SCANCODE_PAGEUP: move = -LAB_ROWS; break;
        case SDL_SCANCODE_PAGEDOWN: move = LAB_ROWS; break;
        case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: l->action = LAB_PICK; break;
        default: break;
        }
    } else if (event.type == SDL_EVENT_MOUSE_WHEEL) move = event.wheel.y > 0 ? -1 : 1;
    else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_FINGER_DOWN) {
        const bool finger = event.type == SDL_EVENT_FINGER_DOWN;
        if (finger ? event.tfinger.touchID == SDL_MOUSE_TOUCHID : event.button.which == SDL_TOUCH_MOUSEID) return true;
        if (!l->bounds.w || !SDL_ConvertEventToRenderCoordinates(renderer, &event)) return true;
        const float x = ((finger ? event.tfinger.x : event.button.x) - l->bounds.x) / l->bounds.w;
        const float y = ((finger ? event.tfinger.y : event.button.y) - l->bounds.y) / l->bounds.h;
        if (x < 0 || x >= 1 || y < 0 || y >= 1) l->action = LAB_BROWSE;
        else if (y < 1.0f / 9) lab_sort(l, (unsigned)(4*x));
        else if (y >= 8.0f / 9) {
            if (x < 0.25f) move = -LAB_ROWS;
            else if (x >= 0.75f) move = LAB_ROWS;
            else l->action = LAB_BROWSE;
        } else {
            const unsigned i = l->choice / LAB_ROWS * LAB_ROWS + (unsigned)(y*9) - 1;
            if (i < l->count) { l->choice = i; l->action = LAB_PICK; }
        }
    } else return event.type == SDL_EVENT_KEY_UP || event.type == SDL_EVENT_MOUSE_BUTTON_UP ||
                  event.type == SDL_EVENT_FINGER_UP || event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    if (move) l->choice = (unsigned)SDL_clamp((int64_t)l->choice + move, 0, l->count - 1);
    return true;
}

/* Window half of native race rewind. Points follow consumed G requests, not
 * presents. An uninterrupted live run uses no on-disk state files. */
#ifndef SHIP_REWIND_H
#define SHIP_REWIND_H
#include <stddef.h>
#include "wipe/file_replace.h"
#include "transport.h"

enum { STATE_SLOTS = 3, SLOT_TRAILER = 11 + 8 * 9 };

typedef struct {
    uint64_t ticks;
    uint32_t word, witness, race_k, delay, unplug;
    LinkControllers devices;
    bool actions, sample;
    int rate;
    /* Active race words never carry a controller settings screen or a
     * pending resume. Don't store a multi-kilobyte empty menu per substep. */
    union {
        unsigned char marks[2][offsetof(DemoMark, input_menu)]; /* race and optional enclosing session */
        DemoCursor cursor; /* read-only replay: resume at the next unconsumed input */
    };
} RacePoint;

typedef struct {
    RacePoint *points;
    uint32_t slot, saved[STATE_SLOTS], expected, seek;
    uint32_t delay, unplug, actions;
    LinkControllers devices;
    bool loading, from_slot, practice, held, was_paused;
    int rate;
    uint64_t next, start, origin, target, notice_until;
    char notice[96];
} Rewind;

typedef struct {
    TransportLayout layout;
    SDL_TouchID touch;
    SDL_FingerID finger;
    bool visible;
    enum TransportAction hover, down, pressed;
    uint64_t visible_until;
    uint32_t total, preview, request;
    SDL_JoystickID pad;
    uint16_t keys;
    int direction;
    uint64_t repeat;
} Director;

static void director_move(Director *d, int direction)
{
    if (d->down == TR_SEEK) {
        const int64_t stride = SDL_max(1u, d->total / 100);
        d->preview = (uint32_t)SDL_clamp(d->preview + stride * direction, 1, d->total);
        return;
    }
    static const enum TransportAction row[] = {
        TR_REWIND, TR_BACK, TR_PLAY, TR_NEXT, TR_FAST, TR_CAMERA, TR_HUD
    };
    const int count = SDL_arraysize(row);
    for (int i = 0; i < count; ++i)
        if (row[i] == d->hover) {
            d->hover = row[(i + count + direction) % count];
            break;
        }
}

static void director_button(Director *d, SDL_JoystickID source, SDL_GamepadButton b, bool down, uint32_t position)
{
    const int direction = (b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) - (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    if (!down) {
        if (d->pad != source) return;
        if (direction == d->direction) d->direction = 0;
        if (b == SDL_GAMEPAD_BUTTON_SOUTH && d->down != TR_SEEK) d->down = TR_NONE;
        return;
    }
    if (!direction && b != SDL_GAMEPAD_BUTTON_DPAD_UP && b != SDL_GAMEPAD_BUTTON_DPAD_DOWN &&
        b != SDL_GAMEPAD_BUTTON_SOUTH) return;
    if (d->touch || (d->down && (d->pad != source || d->down != TR_SEEK))) return;
    const uint64_t now = SDL_GetTicks();
    if (!d->pad || !d->hover) d->hover = TR_PLAY;
    d->pad = source;
    d->visible_until = now + 2500;
    d->direction = 0;
    if (direction) {
        director_move(d, direction);
        d->direction = direction;
        d->repeat = now + 400;
    } else if (b == SDL_GAMEPAD_BUTTON_DPAD_UP) {
        if (d->down != TR_SEEK) d->preview = SDL_max(1u, position);
        d->down = TR_SEEK;
    } else if (d->down == TR_SEEK) {
        if (b == SDL_GAMEPAD_BUTTON_SOUTH) d->request = d->preview;
        d->down = TR_NONE;
    } else if (b == SDL_GAMEPAD_BUTTON_SOUTH) {
        d->pressed = d->down = d->hover;
    }
}

/* Sample before the panel opens so the press that launched it stays inert. */
static void director_keys(Director *d, uint16_t keys, uint32_t position, bool seeking)
{
    if (keys & PAD_START) keys |= PAD_CROSS;
    const uint16_t changed = d->keys ^ keys;
    d->keys = keys;
    if (!changed || !d->layout.scale) return;
    static const struct { uint16_t mask; SDL_GamepadButton button; } controls[] = {
        {PAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_LEFT}, {PAD_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
        {PAD_UP, SDL_GAMEPAD_BUTTON_DPAD_UP}, {PAD_DOWN, SDL_GAMEPAD_BUTTON_DPAD_DOWN},
        {PAD_CROSS, SDL_GAMEPAD_BUTTON_SOUTH},
    };
    for (unsigned i = 0; i < SDL_arraysize(controls); ++i) {
        const uint16_t mask = controls[i].mask;
        if ((changed & mask) && (!seeking || !(keys & mask)))
            director_button(d, UINT32_MAX, controls[i].button, (keys & mask) != 0, position);
    }
    if (!seeking && (changed & keys & PAD_TRIANGLE)) d->pressed = TR_CAMERA;
    if (!seeking && (changed & keys & PAD_SQUARE)) d->pressed = TR_HUD;
}

/* Capture one finger through release, even if it leaves the track. SDL can
 * also deliver the same gesture as a mouse event (and vice versa). */
static void director_event(Director *d, SDL_Renderer *renderer, SDL_Event *event, uint32_t position, bool seeking)
{
    const bool cancel = event->type == SDL_EVENT_FINGER_CANCELED && d->touch &&
        event->tfinger.touchID == d->touch && event->tfinger.fingerID == d->finger;
    if (cancel || event->type == SDL_EVENT_WINDOW_FOCUS_LOST || event->type == SDL_EVENT_WILL_ENTER_BACKGROUND ||
        event->type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || event->type == SDL_EVENT_WINDOW_SAFE_AREA_CHANGED ||
        (event->type == SDL_EVENT_GAMEPAD_REMOVED && event->gdevice.which == d->pad)) {
        d->touch = 0;
        d->pad = 0;
        d->direction = 0;
        d->down = d->pressed = d->hover = TR_NONE;
        return;
    }
    if (seeking && event->type != SDL_EVENT_GAMEPAD_BUTTON_UP &&
        event->type != SDL_EVENT_FINGER_UP && event->type != SDL_EVENT_MOUSE_BUTTON_UP) return;
    if (event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || event->type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
        director_button(d, event->gbutton.which, event->gbutton.button,
                        event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN, position);
        return;
    }
    const bool touch = event->type == SDL_EVENT_FINGER_DOWN || event->type == SDL_EVENT_FINGER_MOTION ||
                       event->type == SDL_EVENT_FINGER_UP;
    const bool motion = event->type == SDL_EVENT_MOUSE_MOTION;
    const bool press = event->type == SDL_EVENT_MOUSE_BUTTON_DOWN || event->type == SDL_EVENT_FINGER_DOWN;
    const bool release = event->type == SDL_EVENT_MOUSE_BUTTON_UP || event->type == SDL_EVENT_FINGER_UP;
    if (touch) {
        if (event->tfinger.touchID == SDL_MOUSE_TOUCHID) return;
        if (press ? d->touch != 0 : d->touch != event->tfinger.touchID || d->finger != event->tfinger.fingerID) return;
    } else {
        if (d->touch || (!motion && !press && !release)) return;
        if (motion ? event->motion.which == SDL_TOUCH_MOUSEID :
            event->button.which == SDL_TOUCH_MOUSEID || event->button.button != SDL_BUTTON_LEFT) return;
    }
    if (d->pad && d->down && !press) return;
    if (!SDL_ConvertEventToRenderCoordinates(renderer, event)) return;
    if (d->pad) {
        d->pad = 0;
        d->direction = 0;
        d->down = TR_NONE;
    }
    d->visible_until = SDL_GetTicks() + 2500;
    if (touch && press) {
        if (!d->visible) return; /* Reveal without activating an invisible button. */
        d->touch = event->tfinger.touchID;
        d->finger = event->tfinger.fingerID;
    }
    float fraction;
    const float x = touch ? event->tfinger.x : motion ? event->motion.x : event->button.x;
    const float y = touch ? event->tfinger.y : motion ? event->motion.y : event->button.y;
    d->hover = transport_hit(d->layout, x, y, &fraction);
    if (press) {
        d->down = d->hover;
        /* Steps repeat while held. Confirm switches on release so a slide
         * off the button cancels them. */
        if (!touch || d->down == TR_BACK || d->down == TR_NEXT) d->pressed = d->down;
    }
    if (d->down == TR_SEEK) {
        d->preview = 1 + (uint32_t)SDL_roundf(fraction * (d->total - 1));
        if (release) d->request = d->preview;
    }
    if (release) {
        if (touch) {
            if (d->down == d->hover && (d->down == TR_PLAY || d->down == TR_CAMERA ||
                d->down == TR_HUD || d->down == TR_EXIT)) d->pressed = d->down;
            d->touch = 0;
            d->hover = TR_NONE;
        }
        d->down = TR_NONE;
    }
}

static void director_overlay(Director *d, SDL_Renderer *renderer, TransportLayout layout,
                             uint32_t position, unsigned view, bool paused)
{
    if (!d->layout.scale) d->visible_until = SDL_GetTicks() + 2500;
    d->layout = layout;
    d->visible = paused || d->down || SDL_GetTicks() < d->visible_until ||
                 (!d->pad && d->hover && SDL_CursorVisible());
    if (!d->visible) return;
    transport_draw(renderer, layout, d->down == TR_SEEK ? d->preview : position, d->total, paused,
                   view & LINK_RACE_DIRECTOR, !(view & LINK_RACE_HIDE_HUD),
                   d->down ? d->down : d->hover);
}

static void rewind_notice(Rewind *r, const char *message)
{
    snprintf(r->notice, sizeof r->notice, "Slot %u  |  %s", r->slot + 1, message);
    r->notice_until = SDL_GetTicks() + 1800;
    log_printf(stdout, LOG_NEUTRAL, "%s\n", r->notice);
}

static void rewind_reset(Rewind *r)
{
    free(r->points);
    r->points = NULL;
    memset(r->saved, 0, sizeof r->saved);
    r->held = false;
    r->rate = -1;
    r->practice = false;
}

static uint64_t rewind_ticks(const LinkFrame *f)
{
    return ((uint64_t)f->instructions_hi << 32) | f->instructions_lo;
}

/* Grid starts, including cold restores, all start on the same tape boundary. */
static void rewind_begin(Rewind *r, Machine *m, const Demo *demo)
{
    rewind_reset(r);
    m->entered = false;
    m->cursor = (DemoCursor){.settings = demo_settings(demo)};
}

static uint32_t rewind_cached(const Rewind *r, const LinkFrame *f, int64_t word)
{
    if (!r->points || !f->history_first || word < f->history_first || word > UINT32_MAX) return 0;
    const RacePoint *p = &r->points[word % LINK_HISTORY_WORDS];
    return p->word == word ? p->word : 0;
}

static void rewind_point(Rewind *r, Machine *m, Demo *race, Demo *session, bool viewing)
{
    const LinkFrame *f = &m->last;
    if (!f->history_word || f->halt || f->loading || f->phase != PHASE_RACE ||
        (!viewing && !(f->game_flags & (LINK_GAME_DRIVING_1 | LINK_GAME_DRIVING_2)))) return;
    if (!r->points) r->points = calloc(LINK_HISTORY_WORDS, sizeof *r->points);
    if (!r->points) return;
    RacePoint *p = &r->points[f->history_word % LINK_HISTORY_WORDS];
    *p = (RacePoint){.word = f->history_word, .ticks = rewind_ticks(f), .witness = f->history_witness,
                     .race_k = m->race_k, .delay = m->input_delay, .unplug = m->unplug_delay,
                     .rate = r->rate,
                     .devices = m->delayed_controllers, .actions = m->delayed_race_actions,
                     .sample = f->race_tick || (!f->next_event_ticks && f->physics_steps)};
    if (viewing) p->cursor = m->cursor;
    else {
        Demo *streams[] = {race, session};
        for (unsigned i = 0; i < SDL_arraysize(streams); ++i) {
            if (!streams[i]) continue;
            DemoMark mark;
            if (!demo_record_mark_fast(streams[i], &mark)) {
                p->word = 0;
                return;
            }
            memcpy(p->marks[i], &mark, sizeof p->marks[i]);
            p->rate = (mark.settings.flags & LINK_SETTINGS_SIM_MASK) >> LINK_SETTINGS_SIM_SHIFT;
        }
    }
}

static uint32_t rewind_find(const Rewind *r, const LinkFrame *f, uint64_t target, unsigned samples, bool viewing)
{
    /* A spectator can also reach samples before the first checkpoint by
     * replaying the tape. A live driver cannot branch there. */
    if (!r->points || (!viewing && !f->history_first)) return 0;
    const uint32_t first = viewing ? (f->history_word >= LINK_HISTORY_WORDS
        ? f->history_word - LINK_HISTORY_WORDS + 1 : 1) : f->history_first;
    uint32_t found = 0;
    const uint64_t now = rewind_ticks(f);
    bool between = samples && !r->points[f->history_word % LINK_HISTORY_WORDS].sample;
    for (uint32_t i = f->history_word; i > first;) {
        --i;
        const RacePoint *p = &r->points[i % LINK_HISTORY_WORDS];
        if (p->word != i || !p->sample) continue;
        if (now - p->ticks > 30ull * PSX_CPU_HZ || (r->held && r->origin - p->ticks > 30ull * PSX_CPU_HZ)) break;
        if (between) { between = false; continue; }
        found = i;
        if (samples ? !--samples : p->ticks <= target) break;
    }
    return found;
}

static bool rewind_restore(Rewind *r, Machine *m, Demo *race, Demo *session, uint32_t word, bool viewing)
{
    const RacePoint *p = &r->points[word % LINK_HISTORY_WORDS];
    if (p->word != word || m->last.history_word != word || p->witness != m->last.history_witness ||
        p->ticks != rewind_ticks(&m->last)) {
        log_printf(stderr, LOG_DIFFERENCE, "Rewind mismatch at request %u: %08x vs %08x (%llu vs %llu)\n",
                   word, p->witness, m->last.history_witness, (unsigned long long)p->ticks,
                   (unsigned long long)rewind_ticks(&m->last));
        return false;
    }
    m->race_k = p->race_k;
    m->tex_display = 0;
    if (viewing) {
        m->cursor = p->cursor;
        return true;
    }
    Demo *streams[] = {race, session};
    for (unsigned i = 0; i < SDL_arraysize(streams); ++i) {
        if (!streams[i]) continue;
        DemoMark mark = {0};
        memcpy(&mark, p->marks[i], sizeof p->marks[i]);
        if (!demo_record_rewind(streams[i], &mark)) return false;
    }
    for (unsigned i = 0; i < STATE_SLOTS; ++i) if (r->saved[i] > word) r->saved[i] = 0;
    m->input_delay = p->delay;
    m->delayed_controllers = p->devices;
    m->delayed_race_actions = p->actions;
    m->unplug_delay = p->unplug;
    r->rate = p->rate == 1 ? 0 : p->rate;
    r->practice = true;
    return true;
}

/* A portable slot is a native tape ending at the saved ask. The trailer is
 * a comment to a demo player. Replace only after the entire slot is closed. */
static bool rewind_save(Rewind *r, const char *directory, Demo *race, const Machine *m)
{
    char path[1100], tmp[1100];
    snprintf(path, sizeof path, "%s/slot-%u.dmo", directory, r->slot + 1);
    snprintf(tmp, sizeof tmp, "%s/slot-%u.pending", directory, r->slot + 1);
    if (!race || !SDL_CreateDirectory(directory) || !demo_record_copy(race, tmp)) return false;
    FILE *out = fopen(tmp, "ab");
    bool ok = false;
    if (out) {
        const LinkControllers *c = &m->delayed_controllers;
        ok = fprintf(out, "# rewind-1 %08x %08x %08x %08x %08x %08x %08x %08x\n",
                     m->last.history_witness, m->input_delay, m->unplug_delay, (unsigned)m->delayed_race_actions,
                     c->axes[0], c->axes[1], c->rumble, c->airbrakes) == SLOT_TRAILER;
        if (fclose(out)) ok = false;
    }
    if (!ok || !ship_file_replace(tmp, path)) { unlink(tmp); return false; }
    r->saved[r->slot] = m->last.history_word;
    return true;
}

static Demo *rewind_open(Rewind *r, const char *directory, const char *source)
{
    char path[1100], error[256];
    r->expected = 0;
    r->from_slot = !source;
    if (!source) {
        snprintf(path, sizeof path, "%s/slot-%u.dmo", directory, r->slot + 1);
        FILE *in = fopen(path, "rb");
        if (!in) return NULL;
        LinkControllers *c = &r->devices;
        const bool valid = !fseek(in, -SLOT_TRAILER, SEEK_END) &&
            fscanf(in, "# rewind-1 %8x %8x %8x %8x %8x %8x %8x %8x", &r->expected, &r->delay,
                   &r->unplug, &r->actions, &c->axes[0], &c->axes[1], &c->rumble, &c->airbrakes) == 8;
        fclose(in);
        if (!valid) return NULL;
        source = path;
    }
    Demo *demo = demo_load(source, error, sizeof error);
    if (!demo_race_setup(demo)) {
        if (!demo) log_printf(stderr, LOG_WARNING, "%s\n", error);
        demo_close(demo);
        return NULL;
    }
    return demo;
}

static void rewind_overlay(const Rewind *r, SDL_Renderer *renderer, SDL_FRect pane, const LinkFrame *f)
{
    char text[112];
    if (r->held) snprintf(text, sizeof text, "%.2f s  |  Practice", (double)(r->origin - rewind_ticks(f)) / PSX_CPU_HZ);
    else if (r->loading) snprintf(text, sizeof text, "Restoring slot %u ...", r->slot + 1);
    else if (SDL_GetTicks() < r->notice_until) SDL_strlcpy(text, r->notice, sizeof text);
    else if (r->practice && f->phase == PHASE_RACE) SDL_strlcpy(text, "Practice", sizeof text);
    else return;
    transport_notice(renderer, pane, text, r->held);
}
#endif

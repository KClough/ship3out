#include "bookmark_controls.h"
#include "export.h"
#include "wipe/pal.h"
#include <stdio.h>
#include <string.h>

static void notice(Bookmarks *marks, const char *message)
{
    SDL_strlcpy(marks->message, message, sizeof marks->message);
    marks->until = SDL_GetTicks() + 2000;
}

static void save_event(Host *host, const HostTurn *turn, const char *note)
{
    HostPlayback *p = &host->player;
    Bookmarks *b = &p->bookmarks;
    const Demo *tape = turn->replay.viewer ? turn->replay.viewer : p->race_rec;
    if (!tape || !demo_race_setup(tape)) return;
    const uint32_t word = turn->replay.viewer ? turn->ref->cursor.words :
                          p->review ? p->review_word : demo_words(tape);
    if (!word || !event_export(tape, word, note)) {
        notice(b, "Could not save event");
        return;
    }
    /* The snapshot is already usable even if the player quits immediately. */
    b->extend_at = turn->replay.viewer ? 0 : rewind_ticks(&turn->ref->last) + PSX_CPU_HZ;
    unsigned i = 0;
    while (i < b->count && b->words[i] != word) ++i;
    if (i == b->count) {
        if (b->count == SDL_arraysize(b->words)) {
            --b->count;
            memmove(b->words, b->words + 1, b->count * sizeof *b->words);
        }
        b->words[b->count++] = word;
    }
    snprintf(b->message, sizeof b->message, "Event saved / input %u", word);
    b->until = SDL_GetTicks() + 2000;
}

static void toggle_review(Host *host, const HostTurn *turn)
{
    HostPlayback *p = &host->player;
    if (!host->paused) notice(&p->bookmarks, "Pause with P before review");
    else if (!turn->replay.time_enabled) notice(&p->bookmarks, "Enable Rewind before racing");
    else p->review_toggle = true;
}

bool bookmark_input(Host *host, const HostTurn *turn, const SDL_Event *event)
{
    HostPlayback *p = &host->player;
    Bookmarks *b = &p->bookmarks;
    if (b->editing) {
        size_t n = strlen(b->note);
        if (event->type == SDL_EVENT_TEXT_INPUT) {
            for (const char *s = event->text.text; *s && n + 1 < sizeof b->note; ++s)
                if (*s >= ' ' && *s <= '~') b->note[n++] = *s;
            b->note[n] = 0;
        } else if (event->type == SDL_EVENT_KEY_DOWN) {
            SDL_Scancode key = event->key.scancode;
            if (key == SDL_SCANCODE_BACKSPACE && n) b->note[n-1] = 0;
            if (key == SDL_SCANCODE_ESCAPE || key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER) {
                SDL_StopTextInput(host->display.window);
                b->editing = false;
                host->controls.hotkey_release = UINT32_MAX;
                if (key != SDL_SCANCODE_ESCAPE) save_event(host, turn, b->note);
            }
        } else if (event->type != SDL_EVENT_KEY_UP && event->type != SDL_EVENT_TEXT_EDITING &&
                   event->type != SDL_EVENT_MOUSE_BUTTON_DOWN && event->type != SDL_EVENT_FINGER_DOWN &&
                   event->type != SDL_EVENT_GAMEPAD_BUTTON_DOWN) return false;
        return true;
    }
    if (event->type != SDL_EVENT_KEY_DOWN || event->key.repeat || p->timeline.seek || p->timeline.loading ||
        host->controls.text_mode || host->controls.capture.target.op || turn->ref->last.phase != PHASE_RACE ||
        turn->ref->last.halt || (!turn->replay.viewer && !p->race_rec)) return false;
    switch (event->key.scancode) {
    case SDL_SCANCODE_U:
        if (turn->replay.viewer) return false;
        toggle_review(host, turn);
        return true;
    case SDL_SCANCODE_J:
        if (host->paused && (event->key.mod & SDL_KMOD_SHIFT)) {
            b->note[0] = 0;
            b->editing = SDL_StartTextInput(host->display.window);
            if (!b->editing) notice(b, "Cannot start text input");
        } else save_event(host, turn, "");
        return true;
    case SDL_SCANCODE_K: {
        if (!turn->replay.viewer || !b->count) return false;
        uint32_t first = UINT32_MAX, next = UINT32_MAX;
        for (unsigned i = 0; i < b->count; ++i) {
            first = SDL_min(first, b->words[i]);
            if (b->words[i] > turn->ref->cursor.words) next = SDL_min(next, b->words[i]);
        }
        p->director.request = next == UINT32_MAX ? first : next;
        p->director.visible_until = SDL_GetTicks() + 2500;
        host->paused = true;
        return true;
    }
    default: return false;
    }
}

void bookmark_commands(Host *host, const HostTurn *turn)
{
    if (host->dev->review) toggle_review(host, turn);
    if (host->dev->bookmark) save_event(host, turn, "");
    host->dev->review = host->dev->bookmark = false;
}

void bookmark_overlay(const Host *host, SDL_FRect pane)
{
    const HostPlayback *p = &host->player;
    const Bookmarks *b = &p->bookmarks;
    char line[144];
    if (b->editing) snprintf(line, sizeof line, "Note / %s_ / Enter saves / Esc cancels", b->note);
    else if (b->until && SDL_GetTicks() < b->until) SDL_strlcpy(line, b->message, sizeof line);
    else if (p->review) snprintf(line, sizeof line, "Review %u / %u   J save   Shift J note   U return", p->review_word, p->review_end);
    else return;
    pane.h = SDL_min(pane.h, 96);
    transport_notice(host->display.renderer, pane, line, false);
}

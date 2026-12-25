#define _GNU_SOURCE
#include "director.h"
#include "wipe/pad.h"

void director_move(Director *d, int direction)
{
    if (d->down == TR_SEEK) {
        const int64_t stride = SDL_max(1u, d->total / 100);
        d->preview = (uint32_t)SDL_clamp(d->preview + stride * direction, 1, d->total);
        return;
    }
    static const enum TransportAction row[] = {TR_REWIND, TR_BACK, TR_PLAY, TR_NEXT, TR_FAST, TR_CAMERA, TR_HUD};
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
        b != SDL_GAMEPAD_BUTTON_SOUTH)
        return;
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
void director_keys(Director *d, uint16_t keys, uint32_t position, bool seeking)
{
    if (keys & PAD_START) keys |= PAD_CROSS;
    const uint16_t changed = d->keys ^ keys;
    d->keys = keys;
    if (!changed || !d->layout.scale) return;
    static const struct {
        uint16_t mask;
        SDL_GamepadButton button;
    } controls[] = {
        {PAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_LEFT}, {PAD_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
        {PAD_UP, SDL_GAMEPAD_BUTTON_DPAD_UP},     {PAD_DOWN, SDL_GAMEPAD_BUTTON_DPAD_DOWN},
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
void director_event(Director *d, SDL_Renderer *renderer, SDL_Event *event, uint32_t position, bool seeking)
{
    const bool cancel = event->type == SDL_EVENT_FINGER_CANCELED && d->touch && event->tfinger.touchID == d->touch &&
                        event->tfinger.fingerID == d->finger;
    if (cancel || event->type == SDL_EVENT_WINDOW_FOCUS_LOST || event->type == SDL_EVENT_WILL_ENTER_BACKGROUND ||
        event->type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || event->type == SDL_EVENT_WINDOW_SAFE_AREA_CHANGED ||
        (event->type == SDL_EVENT_GAMEPAD_REMOVED && event->gdevice.which == d->pad)) {
        d->touch = 0;
        d->pad = 0;
        d->direction = 0;
        d->down = d->pressed = d->hover = TR_NONE;
        return;
    }
    if (seeking && event->type != SDL_EVENT_GAMEPAD_BUTTON_UP && event->type != SDL_EVENT_FINGER_UP &&
        event->type != SDL_EVENT_MOUSE_BUTTON_UP)
        return;
    if (event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || event->type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
        director_button(d, event->gbutton.which, event->gbutton.button, event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN,
                        position);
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
        if (motion ? event->motion.which == SDL_TOUCH_MOUSEID
                   : event->button.which == SDL_TOUCH_MOUSEID || event->button.button != SDL_BUTTON_LEFT)
            return;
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
            if (d->down == d->hover &&
                (d->down == TR_PLAY || d->down == TR_CAMERA || d->down == TR_HUD || d->down == TR_EXIT))
                d->pressed = d->down;
            d->touch = 0;
            d->hover = TR_NONE;
        }
        d->down = TR_NONE;
    }
}

void director_overlay(Director *d, SDL_Renderer *renderer, TransportLayout layout, uint32_t position, unsigned view,
                      bool paused)
{
    if (!d->layout.scale) d->visible_until = SDL_GetTicks() + 2500;
    d->layout = layout;
    d->visible = paused || d->down || SDL_GetTicks() < d->visible_until || (!d->pad && d->hover && SDL_CursorVisible());
    if (!d->visible) return;
    transport_draw(renderer, layout, d->down == TR_SEEK ? d->preview : position, d->total, paused,
                   view & LINK_RACE_DIRECTOR, !(view & LINK_RACE_HIDE_HUD), d->down ? d->down : d->hover);
}

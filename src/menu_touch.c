#include "menu_touch.h"

void menu_touch_picture(MenuTouchPicture *picture, SDL_FRect area, SDL_FRect layout,
                        const LinkFrame *frame, const LinkMenu *menu)
{
    if (!frame->menu_view || !frame->width || !frame->height) return;
    picture->area = area;
    picture->layout = layout;
    picture->width = frame->width;
    picture->height = frame->height;
    picture->view = frame->menu_view;
    SDL_memcpy(picture->targets, menu->targets, sizeof picture->targets);
}

static uint32_t target_at(const MenuTouchPicture *picture, SDL_FPoint point)
{
    if (!picture->view || !SDL_PointInRectFloat(&point, &picture->area) ||
        !SDL_PointInRectFloat(&point, &picture->layout)) return 0;
    const float x = (point.x - picture->layout.x) * picture->width / picture->layout.w;
    const float y = (point.y - picture->layout.y) * picture->height / picture->layout.h;
    for (unsigned i = 0; i < LINK_MENU_TARGETS; ++i) {
        const LinkMenuTarget *target = &picture->targets[i];
        if (x >= target->x && x < target->x + target->w && y >= target->y && y < target->y + target->h)
            return ((picture->view & 255) << 8) | (i + 1);
    }
    return 0;
}

static bool pointer_event(MenuTouch *touch, SDL_EventType type, SDL_TouchID device,
                          SDL_FingerID finger, SDL_FPoint point)
{
    if (type == SDL_EVENT_FINGER_DOWN) {
        if (touch->tracking) return false;
        const uint32_t target = target_at(&touch->picture, point);
        if (!target) return false;
        touch->tracking = true;
        touch->pressed = target;
        touch->device = device;
        touch->finger = finger;
        touch->origin = point;
        return true;
    }
    if (!touch->tracking || touch->device != device || touch->finger != finger) return false;
    const float dx = point.x - touch->origin.x, dy = point.y - touch->origin.y;
    const float slop = SDL_min(touch->picture.layout.w, touch->picture.layout.h) * 0.035f;
    if (dx * dx + dy * dy > slop * slop || touch->pressed != target_at(&touch->picture, point))
        touch->pressed = 0;
    if (type == SDL_EVENT_FINGER_UP || type == SDL_EVENT_FINGER_CANCELED) {
        if (type == SDL_EVENT_FINGER_UP && touch->pressed) {
            touch->pending = touch->pressed;
            if (device == SDL_MOUSE_TOUCHID)
                touch->pending |= finger == SDL_BUTTON_RIGHT ? LINK_MENU_REVERSE : LINK_MENU_CLICK;
            touch->wheel = 0;
        }
        touch->tracking = false;
    }
    return true;
}

bool menu_touch_event(MenuTouch *touch, const SDL_TouchFingerEvent *event, int width, int height, bool overlay)
{
    if (event->touchID == SDL_MOUSE_TOUCHID || overlay) return false;
    return pointer_event(touch, event->type, event->touchID, event->fingerID,
                         (SDL_FPoint){event->x * width, event->y * height});
}

void menu_mouse_event(MenuTouch *touch, const SDL_Event *event)
{
    if (event->type == SDL_EVENT_MOUSE_WHEEL) {
        if (event->wheel.which == SDL_TOUCH_MOUSEID || !(touch->picture.view & LINK_MENU_SCROLLABLE)) return;
        const float dy = event->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event->wheel.y : event->wheel.y;
        touch->wheel = SDL_clamp(touch->wheel + dy, -32.0f, 32.0f);
    } else if (event->type == SDL_EVENT_MOUSE_MOTION) {
        if (event->motion.which != SDL_TOUCH_MOUSEID)
            pointer_event(touch, SDL_EVENT_FINGER_MOTION, SDL_MOUSE_TOUCHID, touch->finger,
                          (SDL_FPoint){event->motion.x, event->motion.y});
    } else {
        const SDL_MouseButtonEvent *b = &event->button;
        if (b->which == SDL_TOUCH_MOUSEID || (b->button != SDL_BUTTON_LEFT && b->button != SDL_BUTTON_RIGHT)) return;
        pointer_event(touch, b->type == SDL_EVENT_MOUSE_BUTTON_DOWN ? SDL_EVENT_FINGER_DOWN : SDL_EVENT_FINGER_UP,
                      SDL_MOUSE_TOUCHID, b->button, (SDL_FPoint){b->x, b->y});
    }
}

uint32_t menu_pointer_take(MenuTouch *touch)
{
    const uint32_t tap = touch->pending;
    touch->pending = 0;
    if (tap || (touch->wheel > -1 && touch->wheel < 1)) return tap;
    const bool up = touch->wheel > 0;
    touch->wheel += up ? -1 : 1;
    return LINK_MENU_WHEEL | ((touch->picture.view & 255) << 8) | (up ? 1 : 2);
}

void menu_cursor_event(const SDL_Event *event)
{
    if (event->type == SDL_EVENT_KEY_DOWN || event->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
        (event->type == SDL_EVENT_GAMEPAD_AXIS_MOTION && SDL_abs(event->gaxis.value) > 8000)) {
        if (SDL_CursorVisible()) SDL_HideCursor();
    } else if ((event->type == SDL_EVENT_MOUSE_MOTION && event->motion.which != SDL_TOUCH_MOUSEID) ||
               (event->type == SDL_EVENT_MOUSE_BUTTON_DOWN && event->button.which != SDL_TOUCH_MOUSEID) ||
               (event->type == SDL_EVENT_MOUSE_WHEEL && event->wheel.which != SDL_TOUCH_MOUSEID)) {
        if (!SDL_CursorVisible()) SDL_ShowCursor();
    }
}

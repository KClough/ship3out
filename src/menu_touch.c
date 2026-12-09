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
            return (picture->view << 8) | (i + 1);
    }
    return 0;
}

bool menu_touch_event(MenuTouch *touch, const SDL_TouchFingerEvent *event, int width, int height, bool overlay)
{
    const SDL_FPoint point = {event->x * width, event->y * height};
    if (event->type == SDL_EVENT_FINGER_DOWN) {
        if (overlay || touch->tracking) return false;
        const uint32_t target = target_at(&touch->picture, point);
        if (!target) return false;
        touch->tracking = true;
        touch->pressed = target;
        touch->device = event->touchID;
        touch->finger = event->fingerID;
        touch->origin = point;
        return true;
    }
    if (!touch->tracking || touch->device != event->touchID || touch->finger != event->fingerID) return false;
    const float dx = point.x - touch->origin.x, dy = point.y - touch->origin.y;
    const float slop = SDL_min(touch->picture.layout.w, touch->picture.layout.h) * 0.035f;
    if (dx * dx + dy * dy > slop * slop || touch->pressed != target_at(&touch->picture, point))
        touch->pressed = 0;
    if (event->type == SDL_EVENT_FINGER_UP || event->type == SDL_EVENT_FINGER_CANCELED) {
        if (event->type == SDL_EVENT_FINGER_UP && touch->pressed) touch->pending = touch->pressed;
        touch->tracking = false;
    }
    return true;
}

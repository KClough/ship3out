#ifndef SHIP_MENU_TOUCH_H
#define SHIP_MENU_TOUCH_H

#include <SDL3/SDL.h>
#include "wipe/link.h"

typedef struct {
    SDL_FRect area, layout;
    LinkMenuTarget targets[LINK_MENU_TARGETS];
    uint32_t view, width, height;
} MenuTouchPicture;

typedef struct {
    MenuTouchPicture picture;
    SDL_TouchID device;
    SDL_FingerID finger;
    SDL_FPoint origin;
    uint32_t pressed, pending;
    float wheel;
    bool tracking;
} MenuTouch;

void menu_touch_picture(MenuTouchPicture *, SDL_FRect area, SDL_FRect layout,
                        const LinkFrame *, const LinkMenu *);
bool menu_touch_event(MenuTouch *, const SDL_TouchFingerEvent *, int width, int height, bool overlay);
void menu_mouse_event(MenuTouch *, const SDL_Event *);
uint32_t menu_pointer_take(MenuTouch *);
void menu_cursor_event(const SDL_Event *);

#endif

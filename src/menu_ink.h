#ifndef SHIP_MENU_INK_H
#define SHIP_MENU_INK_H

#include <SDL3/SDL.h>
#include "wipe/link.h"

typedef struct {
    SDL_Texture *texture, *picture;
    SDL_FRect area, layout, ink;
    int source_w, source_h;
    unsigned count;
    uint32_t frame;
    LinkMenu cached;
} MenuInk;

void menu_ink_draw(MenuInk *, SDL_Renderer *, SDL_Texture *picture, SDL_FRect area, SDL_FRect layout,
                   const LinkFrame *, const LinkMenu *);
void menu_ink_renderer_label(MenuInk *, SDL_Renderer *, SDL_FRect, bool remastered, bool pending, Uint8 alpha);
bool menu_ink_shot(const MenuInk *, const char *path, uint32_t frame);
void menu_ink_clear(MenuInk *);

#endif

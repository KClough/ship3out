/* Local RG DS Plus patch: the music page on the bottom screen (rgds_panel.c). */
#pragma once
#include <SDL3/SDL.h>
#include <stdbool.h>

bool rgds_panel_open(SDL_GPUDevice *device, SDL_Window *main);
void rgds_panel_close(void);
bool rgds_panel_event(const SDL_Event *ev); /* true: the panel's (a finger on the touch screen) */
void rgds_panel_frame(bool movie);          /* after each present */
bool rgds_panel_on(void);

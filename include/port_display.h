/* Local RG DS Plus patch: SHIP3OUT_DISPLAY (a display name such as "DSI-2") picks the screen a
 * handheld with two displays draws on; unset or not found: SDL's default. */
#pragma once
#include <SDL3/SDL.h>

static inline SDL_Window *port_create_window(const char *title, int w, int h, SDL_WindowFlags flags)
{
    const char *wanted = SDL_getenv("SHIP3OUT_DISPLAY");
    SDL_DisplayID chosen = 0;
    if (wanted && *wanted) {
        int count = 0;
        SDL_DisplayID *displays = SDL_GetDisplays(&count);
        for (int i = 0; displays && i < count; i++) {
            const char *name = SDL_GetDisplayName(displays[i]);
            SDL_Log("display %d: %s", i, name ? name : "?");
            if (!chosen && name && SDL_strstr(name, wanted)) chosen = displays[i];
        }
        SDL_free(displays);
    }
    if (!chosen) return SDL_CreateWindow(title, w, h, flags);
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, title);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X_NUMBER, SDL_WINDOWPOS_CENTERED_DISPLAY(chosen));
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, SDL_WINDOWPOS_CENTERED_DISPLAY(chosen));
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, w);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, h);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, (Sint64)flags);
    SDL_Window *made = SDL_CreateWindowWithProperties(props);
    SDL_DestroyProperties(props);
    return made;
}

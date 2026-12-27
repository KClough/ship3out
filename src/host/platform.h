#ifndef SHIP_HOST_PLATFORM_H
#define SHIP_HOST_PLATFORM_H

#include <SDL3/SDL.h>

#ifdef __ANDROID__
bool android_set_frame_rate(float rate);
extern SDL_AtomicInt android_display_event, android_flex_top, android_flex_bottom;
#endif

#endif

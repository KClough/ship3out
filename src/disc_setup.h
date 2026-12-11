#ifndef SHIP_DISC_SETUP_H
#define SHIP_DISC_SETUP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* On success returns the reusable path (empty for ZIP) and whether it will be read directly.
 * If require_image is set, only direct play is offered. */
bool disc_setup(const char *assets, char *image, size_t image_size, bool *direct, bool require_image);

struct SDL_Window;
struct SDL_Renderer;
/* Raise the host window if another launch requested activation. */
void ship_poll_activation(struct SDL_Window *window);
#ifndef __ANDROID__
typedef enum { PICK_DISC, PICK_DIRECT, PICK_MUSIC_FOLDER, PICK_MUSIC_ZIP } DiscPickerKind;
void disc_picker_open(struct SDL_Window *window, uint32_t event, DiscPickerKind kind);
#endif
bool disc_verify_image(const char *path, char error[512]);

#endif

#ifndef SHIP_HOST_WINDOW_H
#define SHIP_HOST_WINDOW_H

#include "machine.h"
#include "../classic/classic_present.h"
#include "../menu_ink.h"
#include "../menu_touch.h"
#include "devices.h"

extern MenuInk classic_menu, remastered_menu, renderer_label;

void window_size(const Config *cfg, int *w, int *h);
void set_fullscreen(SDL_Window *window, Config *cfg, bool fullscreen);
void apply_window_size(SDL_Window *window, const Config *cfg);
uint64_t refresh_period(SDL_Window *window);
uint64_t r_present_period(RFpsMode mode, uint64_t field_period, uint64_t refresh, bool vsync);
bool r_menu_picture(const LinkFrame *frame);
int r_grid_width(int width, float horizontal, int texture_limit);
int r_raster_limit(int width, int height, int texture_limit);
int r_box_limit(int grid, int height, int texture_limit, bool tiled);
Route route_for(const ViewList *view, int focus, int index);
const Machine *slowest_other(const Machine *machines, int count, int self);
const char *scanout_name(const Machine *machine);
char cell_tag(const ViewList *view, const Machine *machines, int cell);
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__) && !defined(__SWITCH__)
void set_window_icon(SDL_Window *window);
#endif
void set_window_title(SDL_Window *window, const Machine *machines, const ViewList *view, int focus);
#ifdef SHIP_TOUCH_PAD
int flex_top(int oh);
float flex_game_height(int oh, bool *moving);
#endif
SDL_FRect fit(SDL_FRect cell, AspectMode aspect);
unsigned r_view_box_limit(SDL_Renderer *renderer, AspectMode aspect, int width, int height, int texture_limit,
                          bool tiled, SDL_FRect *viewport);
bool movie_crop(const LinkFrame *frame, AspectMode aspect, SDL_FRect *source);
bool render_picture(SDL_Renderer *renderer, SDL_Texture *picture, const SDL_FRect *source, SDL_FRect destination,
                    SDL_FRect area, const LinkFrame *frame, bool responsive);
bool draw(SDL_Renderer *renderer, Machine *m, SDL_FRect cell, AspectMode aspect, MenuTouchPicture *touch, bool upload,
          uint32_t display);
void overlay(SDL_Renderer *renderer, SDL_FRect cell, const Machine *m, double fps, char tag, const char *const *lines,
             int n);
void cell_note(char *out, size_t n, const Machine *m, const Machine *other, bool paused, bool turbo);
bool render_classic(ClassicCache *cache, Machine *out, const DecodedScene *scene, double blend, bool pal,
                    ColourMode color, unsigned requested, int texture_limit);

#endif

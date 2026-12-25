#ifndef SHIP_HOST_DIRECTOR_H
#define SHIP_HOST_DIRECTOR_H

#include "../transport.h"
#include "wipe/link.h"

typedef struct {
    TransportLayout layout;
    SDL_TouchID touch;
    SDL_FingerID finger;
    bool visible;
    enum TransportAction hover, down, pressed;
    uint64_t visible_until;
    uint32_t total, preview, request;
    SDL_JoystickID pad;
    uint16_t keys;
    int direction;
    uint64_t repeat;
} Director;

void director_move(Director *d, int direction);
void director_keys(Director *d, uint16_t keys, uint32_t position, bool seeking);
void director_event(Director *d, SDL_Renderer *renderer, SDL_Event *event, uint32_t position, bool seeking);
void director_overlay(Director *d, SDL_Renderer *renderer, TransportLayout layout, uint32_t position, unsigned view,
                      bool paused);

#endif

#ifndef SHIP_PSX_GUEST_H
#define SHIP_PSX_GUEST_H

#include <stdbool.h>
#include <stdint.h>

/* Addresses in the stock 2 MB build, not pointers into the host process. */
typedef struct {
    uint32_t frontend, menu_input, load_course, restart, update, poll, flip, sound;
    uint32_t racing, ships, racers, racer_count, countdown, phase;
    uint32_t race_view;
    uint32_t screen, quit, ports, clock, random, playback;
} PsxGuest;

bool psx_guest_load(PsxGuest *guest, const char *disc);

#endif

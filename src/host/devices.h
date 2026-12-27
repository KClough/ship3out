#ifndef SHIP_HOST_DEVICES_H
#define SHIP_HOST_DEVICES_H

#include "wipe/pad.h"
#include <stdbool.h>
#include <stdint.h>

#if defined(__ANDROID__) || defined(__EMSCRIPTEN__)
#define SHIP_TOUCH_PAD
#include "../touch_pad.h"
#endif

typedef struct {
    int port;
    uint16_t blocked;
} InputRoute;

/* While a text field is up the keyboard types into it: only the arrows still
 * press buttons, and Enter, Backspace, letters, digits and Space are text,
 * never Start, Select, a hotkey or a held button once the field closes. */
#define TEXT_BUTTONS (PAD_UP | PAD_DOWN | PAD_LEFT | PAD_RIGHT)
#define TYPED_MAX 32

/* Held menu navigation repeats like a typed key: after a pause it lets go and
 * presses again at a steady rate, timed on the wall clock. Each release lasts
 * until the reference has run two fields, so the game always sees it. */
#define MENU_REPEAT_BUTTONS (PAD_UP | PAD_DOWN | PAD_L1 | PAD_R1)
#define MENU_REPEAT_MASK (MENU_REPEAT_BUTTONS | (uint32_t)MENU_REPEAT_BUTTONS << 16)
enum { MENU_REPEAT_DELAY_MS = 400, MENU_REPEAT_RATE_MS = 60, MENU_REPEAT_RELEASE = 2 };

typedef struct {
    uint32_t held, released_at;
    uint64_t next;
    bool releasing;
} MenuRepeat;

typedef struct {
    uint8_t key[TYPED_MAX];
    unsigned count;
} TypedKeys;

#endif

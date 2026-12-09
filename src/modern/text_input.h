#ifndef SHIP_MODERN_TEXT_INPUT_H
#define SHIP_MODERN_TEXT_INPUT_H
#include "wipe/link.h"
#include <ctype.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

enum {
    SHIP_TEXT_BACKSPACE = '\b',
    SHIP_TEXT_ENTER = '\n',
    SHIP_TEXT_QUEUE = 4 * LINK_TEXT_KEYS,
    /* Fields a text editor counts as up after its last pass.  Menus and race
     * updates run every `frame->period` field (2, or 1 for R's fast menu), so
     * the editor sees nothing on the fields between; this covers them. */
    SHIP_TEXT_HOLD = 4,
};

/* The keys typed on the keyboard (LinkAsk.text) that no editor has taken yet.
 * An editor drains them with ship_text_take on each pass it runs; that also
 * tells the window to send keys and to stop reading letters as buttons. */
typedef struct {
    uint8_t key[SHIP_TEXT_QUEUE];
    unsigned count;
    unsigned hold; /* fields an editor still counts as up; 0: none */
} ShipTextInput;

/* An editor is up now, before its first pass, so the window starts typing. */
static inline void ship_text_want(ShipTextInput *text)
{
    text->hold = SHIP_TEXT_HOLD;
}

/* The next typed key, or 0 once there are none. */
static inline unsigned ship_text_take(ShipTextInput *text)
{
    ship_text_want(text);
    if (!text->count) return 0;
    const unsigned key = text->key[0];
    memmove(text->key, text->key + 1, --text->count);
    return key;
}

/* One field's keys, zero after the last, queued for the editor's next pass. */
static inline void ship_text_put(ShipTextInput *text, const uint8_t keys[LINK_TEXT_KEYS])
{
    for (unsigned i = 0; i < LINK_TEXT_KEYS && keys[i] && text->count < SHIP_TEXT_QUEUE; ++i)
        text->key[text->count++] = keys[i];
}

/* Whether an editor is up (LinkFrame LINK_NATIVE_TEXT). Detached race
 * samples also report it, but only a PAL field ages the hold. */
static inline bool ship_text_turn_end(ShipTextInput *text, bool field_end)
{
    if (!text->hold) {
        text->count = 0;
        return false;
    }
    if (field_end) --text->hold;
    return true;
}

/* The entry of `alphabet` a typed key selects, or -1 for a key it cannot
 * show. Entries 0 and `last` are the editor's End and Erase controls. */
static inline int32_t ship_text_index(unsigned key, const uint8_t *alphabet, int32_t last)
{
    const uint8_t upper = (uint8_t)toupper((int)key);
    for (int32_t i = 1; i < last; ++i)
        if (alphabet[i] == upper) return i;
    return -1;
}
#endif

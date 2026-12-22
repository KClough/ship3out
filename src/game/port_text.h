#ifndef SHIP_PORT_TEXT_H
#define SHIP_PORT_TEXT_H

/* Native additions only. Retail LANG2 messages keep their original IDs. */
typedef enum {
    PORT_NONE_SELECTED = 0,
#define PORT_TEXT(key) PORT_##key,
#include "languages/keys.inc"
#undef PORT_TEXT
    PORT_TEXT_COUNT
} ShipPortText;

/* Takes the game's display_mode, not the one-based saved menu row.
 * The result is already in the font encoding and remains valid across draws. */
const char *ship_port_text(unsigned selector, ShipPortText key);

#endif

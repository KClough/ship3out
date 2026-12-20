#ifndef SHIP_GAME_MENU_TEXT_H
#define SHIP_GAME_MENU_TEXT_H

#include "text.h"
#include <stdbool.h>
#include <stddef.h>

/* Keep the same menu input, record editing and state transitions when
 * there is no presentation consumer to allocate text or play movies. */
#ifdef SHIP_NO_DISPLAY
enum { SHIP_MENU_GRAPHICS = 0 };
#else
enum { SHIP_MENU_GRAPHICS = 1 };
#endif

/* Text inputs shared by the in-race menu screens. */
typedef struct {
    ShipTextRenderer *text;           /* NULL on an update without a picture */
    const uint8_t *const *messages;   /* 8017bf1c */
    const int32_t *columns;           /* DrawConfig 80175ef8, four columns */
    const int32_t *rows;              /* DrawState 80175f08, sixteen rows */
    int32_t link_mode, font_override; /* 8018ae94, 801757a8 */
} ShipMenuText;

static inline bool ship_menu_publishing(const ShipMenuText *menu)
{
    return SHIP_MENU_GRAPHICS && menu->text != NULL;
}

/* Retail 80113bec: message ID through 80105b78. */
static inline int32_t ship_menu_message(const ShipMenuText *menu, int32_t id, int32_t x, int32_t y, int32_t mode)
{
    return ship_text_string(menu->text, menu->messages[id], x, y, mode, menu->link_mode, menu->font_override);
}

#endif

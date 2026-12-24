/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_FRONTEND_STATE_H
#define SHIP_GAME_FRONTEND_STATE_H
#include <libgte.h>
#include "wipe/link.h"
#include "roster_entry.h"
#include "player_slots.h"
#include "countdown_state.h"
#include "racer.h"
#include "text.h"

enum { SHIP_FRONTEND_EXIT = 128 };
enum {
    SHIP_FRONTEND_SINGLE_MENU = 3, SHIP_FRONTEND_SPLIT_MENU = 39,
    SHIP_FRONTEND_SPLIT_ROW = 6, SHIP_FRONTEND_SINGLE_ROW = 5,
};
enum { SHIP_QUIT_CLOSED, SHIP_QUIT_NO, SHIP_QUIT_YES };
enum {
    SHIP_MENU_QUIT = 64, SHIP_MENU_SETTINGS = 65,
    SHIP_MENU_PAUSE = 128, SHIP_MENU_PAUSE_AUDIO = 131, SHIP_MENU_PAUSE_COURSE = 132,
    SHIP_MENU_PAUSE_CONFIRM = 136, SHIP_MENU_PAUSE_SETTINGS = 160,
    SHIP_MENU_MUSIC_PICKER = 200, SHIP_MENU_PAUSE_MUSIC_PICKER,
    SHIP_MENU_UPDATE,
};
void ship_menu_target(unsigned view, unsigned row, int x, int y, int w, int h);

static inline int ship_menu_tapped_row(uint32_t tap, unsigned view)
{
    return (tap & ~LINK_MENU_CLICK) >> 8 == view ? (int)(tap & 255) - 1 : -1;
}

/* Retail 800fc888 and 80113d98. The entry argument may differ from setup. */
typedef struct {
    PlayerSlots *players;
    RosterEntry *setup;
    uint8_t *classes, *ships;
    uint32_t *random;
    int32_t split, secondary, remote_secondary;
    int16_t link_enabled;
    uint8_t link_status;
} ShipFrontendGrid;
void ship_frontend_grid(ShipFrontendGrid *);
void ship_frontend_players(ShipFrontendGrid *, RosterEntry *);

/* Retail 8011bdd0; selected is the analog-input owner. */
typedef struct {
    const Racer *racers, *selected;
    const CountdownState *countdown;
    uint16_t count;
    int32_t primary;
    uint8_t frontend;
    int8_t repeat;
    uint8_t *analog;
    uint32_t tap;
    int16_t touch_confirm; /* one-based direction; zero on the normal pad path */
} ShipMenuInput;
int32_t ship_menu_input(const ShipMenuInput *, int16_t direction);
void ship_menu_take_tap(ShipMenuInput *, uint32_t *pending);
/* Retail 8012c100 and 80117edc. */
bool ship_menu_countdown_step(CountdownState *, int32_t *level);
void ship_menu_countdown(ShipExtendedTextRenderer *,
                         const uint8_t *first, const uint8_t *second,
                         int32_t x, int32_t first_y, int32_t second_y, int32_t shade);
void ship_menu_color(Gte *, CVECTOR *, uint16_t depth);
#endif

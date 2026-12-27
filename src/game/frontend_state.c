/* Retail 800fc888, 80113d98, 8011bdd0, 8012c100, 80117edc.
 * Game-code notice: src/game/UPSTREAM_NOTICE. */
#include "frontend_state.h"
#include "effects.h"
#include "frame.h"
#include "ship_abort.h"
#include <assert.h>
#include <string.h>

void ship_menu_target(unsigned view, unsigned row, int x, int y, int w, int h)
{
    assert(row < LINK_MENU_TARGETS);
#if !defined(SHIP_PSX) && !defined(SHIP_DS)
    LinkMenu *menu = &ship_frame_current->menu_pending.menu;
    if (!menu->view) {
        memset(menu->targets, 0, sizeof menu->targets);
        menu->view = view;
    }
    assert(menu->view == view);
    menu->targets[row] = (LinkMenuTarget){x, y, w, h};
#else
    /* Console menus use pad input, not host pointer targets. */
    (void)view; (void)x; (void)y; (void)w; (void)h; (void)row;
#endif
}

void ship_frontend_grid(ShipFrontendGrid *state)
{
    int32_t players[4][2] = {{-1, -1}, {-1, -1}, {-1, -1}, {-1, -1}};
    int32_t classes[4] = {-1, -1, -1, -1};
    for (unsigned i = 0; i < 4; ++i) {
        if (state->players->cls[i] < 0) continue;
        for (unsigned j = 0; j < 4; ++j) {
            if (classes[j] == state->players->cls[i]) break;
            if (classes[j] == -1) {
                classes[j] = state->players->cls[i];
                break;
            }
        }
    }
    unsigned count = 0;
    for (unsigned i = 0; i < 4; ++i)
        if (state->players->ship[i] >= 0) {
            players[count][0] = state->players->ship[i];
            players[count++][1] = state->players->cls[i];
        }
    for (unsigned i = 0; i < 4; ++i) {
        if (classes[i] != 255 && classes[i] != -1) continue;
        bool retry;
        do {
            classes[i] = ship_effect_random(state->random) & 7;
            retry = false;
            for (unsigned j = 0; j < 4; ++j)
                if (j != i && classes[j] == classes[i]) { retry = true; break; }
        } while (retry);
    }
    int32_t n = state->setup->entrant_count - 1;
    for (unsigned i = 0; i < 4; ++i)
        if (players[i][0] != 255 && players[i][0] != -1) {
            if (n < 0 || n >= 15) abort();
            state->ships[n] = (uint8_t)players[i][0];
            state->classes[n--] = (uint8_t)players[i][1];
        }
    for (int32_t i = 0; i <= n; ++i) {
        if (i >= 15) abort();
        state->ships[i] = (uint8_t)i;
        state->classes[i] = (uint8_t)classes[ship_effect_random(state->random) & 3];
    }
    for (unsigned i = 0; i < 4; ++i) state->setup->ship_class_pool[i] = (uint8_t)classes[i];
}

void ship_frontend_players(ShipFrontendGrid *state, RosterEntry *entry)
{
    state->players->ship[0] = state->link_status == 2 || !state->link_enabled ||
                              !state->link_status ? 9 : 8;
    state->players->ship[1] = !state->split ? -1 :
                              state->link_enabled && state->link_status ? 11 : 10;
    state->players->cls[0] = entry->ship_class_pool[0];
    state->players->cls[1] = entry->ship_class_pool[1];
    if (!state->link_status) {
        uint8_t limit = state->remote_secondary != -1 || state->secondary != -1 ? 4 : 8;
        if (entry->entrant_count > limit) entry->entrant_count = limit;
        ship_frontend_grid(state);
    }
}

int32_t ship_menu_input(const ShipMenuInput *state, int16_t direction)
{
    if (state->touch_confirm && direction + 1 == state->touch_confirm) return 1;
    int32_t result = 0;
    const uint8_t *pad = state->selected->pad_sample;
    uint16_t kind = pad[0] | (uint16_t)pad[1] << 8;
    if (kind == 0x7300) {
        int32_t x = pad[6] - 128, y = pad[7] - 128;
        result = (x >= 93 && direction == 3) || (x <= -93 && direction == 2) ||
                 (y >= 93 && direction == 1) || (y <= -93 && direction == 0);
        if (result) {
            if (state->repeat) result = 0;
            *state->analog = 1;
        }
    } else *state->analog = 0;
    if (!result) {
        static const uint16_t masks[12] = {0x10, 0x40, 0x80, 0x20, 0x1000, 0x4000,
                                           8, 1, 0x2000, 0x8000, 0x400, 0x800};
        for (unsigned i = 0; i < state->count; ++i) {
            const Racer *racer = &state->racers[i];
            if ((racer->local_view_slot || (int32_t)i == state->primary) &&
                (state->frontend || state->countdown->halt != 1 ||
                 (int8_t)state->countdown->pause_owner == (int32_t)i ||
                 state->countdown->run_on) && (uint16_t)direction < 12)
                result += racer->pressed_pad_buttons & masks[direction];
        }
    }
    return (int16_t)result;
}

void ship_menu_take_tap(ShipMenuInput *input, uint32_t *pending)
{
    input->tap = *pending;
    *pending = 0;
    if (!input->tap) return;
    /* A pad edge may arrive after the host queued the tap. Check without
     * changing the analog latch used by the real input pass. */
    uint8_t analog = *input->analog;
    ShipMenuInput pad = *input;
    pad.analog = &analog;
    for (int16_t direction = 0; direction < 12; ++direction) {
        if (ship_menu_input(&pad, direction)) {
            input->tap = 0;
            break;
        }
    }
}

bool ship_menu_countdown_step(CountdownState *state, int32_t *level)
{
    if (state->countdown <= 0) return false;
    --state->countdown;
    *level = 8;
    if (state->countdown == 1) state->exit_timer = 1;
    return true;
}

void ship_menu_countdown(ShipExtendedTextRenderer *text,
                         const uint8_t *first, const uint8_t *second,
                         int32_t x, int32_t first_y, int32_t second_y, int32_t shade)
{
    ship_text_extended_string(text, first, x, first_y, 16, 0, shade);
    ship_text_extended_string(text, second, x, second_y, 16, 0, shade);
}

void ship_menu_color(Gte *gte, CVECTOR *color, uint16_t depth)
{
    for (unsigned i = 21; i < 24; ++i) gte_write_ctrl(gte, i, 0);
    gte_write_data(gte, 6, color->r | (uint32_t)color->g << 8 |
                   (uint32_t)color->b << 16 | (uint32_t)color->cd << 24);
    gte_write_data(gte, 8, depth);
    gte_execute(gte, 0x4a780010);
    uint32_t rgb = gte_read_data(gte, 22);
    *color = (CVECTOR){(uint8_t)rgb, (uint8_t)(rgb >> 8), (uint8_t)(rgb >> 16), (uint8_t)(rgb >> 24)};
}

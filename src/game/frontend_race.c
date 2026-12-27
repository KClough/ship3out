/* Retail 80129458, 8012a494, 8014bc6c.
 * Game-code notice: src/game/UPSTREAM_NOTICE. */
#include "frontend_race.h"
#include "effects.h"
#include "resident_basics.h"
#include "racer_effects.h"
#include "ship_abort.h"

void ship_weapon_sound_restore(const CallbackRecord records[30], const Racer *racers, int32_t primary,
                               ShipSoundState *sound, ShipSoundSpatial *spatial, const CountdownState *countdown)
{
    for (unsigned i = 0; i < 30; ++i) {
        const CallbackRecord *r = &records[i];
        if (r->active <= 0) continue;
        unsigned row;
        switch (r->kind) {
        case 2: row = 8; break;
        case 3: row = 9; break;
        case 5: row = 5; break;
        case 11: row = 11; break;
        default: continue;
        }
        if (r->ship_index >= 15) abort();
        if (ship_racer_type_zero_mode_one(racers, r->ship_index))
            ship_sound_spatial_update(sound, spatial, row, r->ship_index != primary, 256, 15, 15, 255,
                ship_countdown(countdown->halt, countdown->countdown_phase), 0);
    }
}

void ship_menu_restart_confirm(ShipRaceMenu *s, int32_t clock, const uint8_t *cursor)
{
    *s->level = 8;
    for (int16_t direction = 0; direction < 2; ++direction)
        if (ship_menu_input(s->input, direction)) {
            ship_sound_effect_play(s->sound, s->spatial, 22, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
            *s->selection = (int32_t)((uint32_t)*s->selection + 1) & 1;
        }
    const int target = ship_menu_tapped_row(s->input->tap, s->confirm_touch_view);
    const bool tapped = s->confirm_touch_view && target >= 0 && target <= 1;
    if (tapped) *s->selection = target;
    if (ship_menu_publishing(s->text)) {
        const ShipMenuText *menu = s->text;
        int32_t x = menu->columns[0];
        ship_menu_message(menu, 0xce, x, menu->rows[2], 15);
        ship_menu_message(menu, 0xd0, x + 22, menu->rows[3], *s->selection ? 15 : 18);
        ship_menu_message(menu, 0xcf, x + 22, menu->rows[4], *s->selection ? 18 : 15);
        if (s->publish_targets && s->confirm_touch_view) {
            const int h = menu->rows[4] - menu->rows[3];
            ship_menu_target(s->confirm_touch_view, 0, x, menu->rows[3], 140, h);
            ship_menu_target(s->confirm_touch_view, 1, x, menu->rows[4], 140, h);
        }
        if ((clock & 63) >= 33)
            ship_text_string(menu->text, cursor, x, menu->rows[*s->selection ? 4 : 3], 18,
                             menu->link_mode, menu->font_override);
    }
    if (ship_menu_input(s->input, 4)) {
        ship_sound_effect_play(s->sound, s->spatial, 7, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
        *s->confirmation = 0;
        for (unsigned i = 0; i < s->count; ++i) s->racers[i].pressed_pad_buttons = 0;
        *s->selection = 0;
    }
    if (tapped || ship_menu_input(s->input, 5) || ship_menu_input(s->input, 6)) {
        ship_sound_effect_play(s->sound, s->spatial, 7, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
        *s->confirmation = *s->selection ? 2 : 0;
        for (unsigned i = 0; i < s->count; ++i) s->racers[i].pressed_pad_buttons = 0;
        *s->selection = 0; *s->page = 0;
    }
}

void ship_menu_action(ShipRaceMenu *s, int32_t action)
{
    CountdownState *c = s->countdown;
    if (*s->fade == -1 && (action == SHIP_MENU_BACK_TO_RACE || ship_menu_input(s->input, 5) ||
                           ship_menu_input(s->input, 6) || *s->confirmation == 2 || *s->course == 2)) {
        ship_sound_effect_play(s->sound, s->spatial, 7, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
        if (*s->confirmation == 0) switch (action) {
        case 0: case SHIP_MENU_BACK_TO_RACE:
            c->halt = 0; c->halt_changed = 1; *s->page = 0;
            if ((uint32_t)s->primary >= 15) abort();
            s->racers[s->primary].pressed_pad_buttons = 0;
            ship_weapon_sound_restore(s->records, s->racers, s->primary, s->sound, s->spatial, c);
            break;
        case 1: case 2: case 4: *s->confirmation = 1; break;
        case 5: *s->statistics = 1; break;
        case 3:
            *s->music = (uint8_t)s->setup->music_volume;
            *s->effects = (uint8_t)s->setup->sfx_volume;
            *s->track = s->setup->music_selection; *s->options = 1;
            break;
        case 6: *s->course_yes = 1; if (*s->course == 0) *s->course = 1; break;
        }
        if (*s->confirmation == 2 || *s->course == 2) *s->fade = 0;
    }
    if (ship_claim_once(s->claimed)) {
        switch (action) {
        case 1:
            *s->exit_pending = 1; c->halt = 2; c->halt_changed = 1; c->run_on = 1;
            if (*s->recording_mode) *s->recording_mode = 1;
            break;
        case 2:
            *s->phase = 99; c->halt = 3; c->halt_changed = 1;
            if (*s->link) c->run_on = 1;
            c->exit_timer = 1;
            break;
        case 4:
            c->halt = 5; c->halt_changed = 1; *s->recording_mode = 2;
            c->run_on = 1; *s->exit_pending = 1;
            break;
        case 6:
            c->halt_changed = 1; c->exit_timer = 8; c->halt = 8;
            s->setup->race_menu_state = 0; c->run_on = 1;
            break;
        }
        *s->course = 0; *s->confirmation = 0; *s->course_yes = 0; *s->page = 0;
        s->setup->race_menu_state = 0;
    }
}

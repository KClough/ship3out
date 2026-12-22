/* Exercise the same input-before-draw path as the live game menu. Both
 * buttons and keyboard mappings arrive at this boundary as virtual pad bits. */
static void split_menu_frame(uint32_t pads, uint32_t tap, int screen)
{
    ShipFrontendRuntime *front = &game.host->frontend;
    ship_psyz_pad_input(0, true, (uint16_t)pads, 0, 0, false);
    ship_psyz_pad_input(1, true, (uint16_t)(pads >> 16), 0, 0, false);
    game.session.menu_tap = tap;
    ship_game_frontend_poll(&game);
    ship_game_frontend_prepare_input(&game);
    ship_game_frontend_input(&game);
    if (screen == -1) {
        assert(game.session.quit == 1);
        return;
    }
    assert(!game.session.quit && front->screen == screen);
    ship_game_frontend_draw(&game);
    const uint32_t shown = ship_psyz_display_puts();
    game.host->frame.enabled = 0;
    game.host->frame.fast_menu = true;
    ship_game_frontend_present(&game);
    game.host->frame.fast_menu = false;
    assert(ship_psyz_display_puts() != shown);
}

static const LinkMenuTarget *split_menu_target(unsigned row)
{
    const LinkMenu *shown = &game.host->frame.menu_shown.menu;
    assert(shown->view == (uint32_t)game.host->frontend.screen + 1);
    const LinkMenuTarget *target = &shown->targets[row];
    assert(target->w > 0 && target->h > 0);
    return target;
}

static void split_menu_tap(unsigned row, int next)
{
    split_menu_target(row);
    split_menu_frame(0, game.host->frame.menu_shown.menu.view << 8 | (row + 1), next);
}

static void split_menu_race(int phase)
{
    ShipFrontendMenuPage *pages = game.host->frontend.pages;
    split_menu_tap(0, 4);
    split_menu_tap((unsigned)pages[4].selected, 5);
    split_menu_tap(0, 6);
    const int p1_team = ship_challenge_track_order(pages[6].selected);
    /* Port two cannot pick for P1; after P1 confirms, only port two can
     * confirm for itself. Check released edges going both ways. */
    split_menu_frame((uint32_t)PAD_CROSS << 16, 0, 6);
    split_menu_frame(PAD_CROSS, 0, 7);
    split_menu_frame(0, 0, 7);
    split_menu_frame(PAD_CROSS, 0, 7);
    split_menu_frame((uint32_t)PAD_RIGHT << 16, 0, 7);
    assert(pages[7].selected == 1);
    const int p2_team = ship_challenge_track_order(pages[7].selected);
    split_menu_frame((uint32_t)PAD_CROSS << 16, 0, -1);
    assert(race_phase == phase && race_split_screen != 0 && race_secondary_racer_index >= 0);
    assert(race_primary_racer_index != race_secondary_racer_index);
    ship_game_frontend_end(&game);
    assert(game.host->frontend.menu_counter == phase && game.host->frontend.link_mode != 0);
    assert(game.entry.track_id == 1);
    ship_game_race_session(&game);
    ship_game_race_resources(&game);
    ship_game_race_build(&game);
    ship_game_race_trails(&game);
    ship_circuit_fix_visibility(&game.race.circuit);
    ship_circuit_clear_marks(&game.race.circuit.circuit);
    ship_game_race_begin(&game);
    ship_game_race_scene(&game);
    ship_game_race_setup(&game);
    const Racer *one = &race_racers[race_primary_racer_index];
    const Racer *two = &race_racers[race_secondary_racer_index];
    assert(game.entry.saved_race_phase == phase && game.race.frames == 2);
    assert(one->local_view_slot && two->local_view_slot && one->local_view_slot != two->local_view_slot);
    assert(race_ships[race_primary_racer_index].cls == p1_team);
    assert(race_ships[race_secondary_racer_index].cls == p2_team);
}

static void split_menu_check(bool eliminator)
{
    ShipFrontendMenuPage *pages = game.host->frontend.pages;
    split_menu_frame(0, 0, 0);
    split_menu_frame(PAD_CROSS, 0, 3);
    /* Two attached controllers don't force the two-player menu. */
    assert((game.host->frontend.connected & 3) == 3 && pages[3].selected == 0 && !race_split_screen);
    /* With a saved language there is no language-page rebuild to set the
     * initial league. A fresh Single Race and Back from class differ. */
    split_menu_tap(0, 43);
    assert(pages[43].selected == 0);
    split_menu_tap(1, 4);
    split_menu_frame(PAD_TRIANGLE, 0, 43);
    assert(pages[43].selected == 1);
    split_menu_frame(0, 0, 43);
    split_menu_frame(PAD_TRIANGLE, 0, 3);
    split_menu_tap(0, 43);
    assert(pages[43].selected == 0);
    split_menu_frame(PAD_TRIANGLE, 0, 3);
    split_menu_frame(PAD_R1, 0, 39);
    assert(pages[3].selected == 6);
    if (eliminator) {
        split_menu_tap(1, 26);
        ShipFrontendMenuItem *target = &pages[26].items[0];
        assert(target->value == 6);
        const int single_digit_width = split_menu_target(0)->w;
        for (unsigned held = 1; held <= 16; ++held) {
            split_menu_frame(PAD_RIGHT, 0, 26);
            assert(target->value == 7 + (held >= 13) + (held >= 16));
        }
        split_menu_frame(0, 0, 26);
        split_menu_frame(PAD_LEFT, 0, 26);
        assert(target->value == 8);
        for (unsigned i = 0; i < 34; ++i) split_menu_frame(PAD_LEFT, 0, 26);
        assert(target->value == 1);
        /* Seed just below the upper bound; the adjustments still use input. */
        target->value = 98;
        for (unsigned i = 0; i < 16; ++i) split_menu_frame(PAD_RIGHT, 0, 26);
        assert(target->value == 99 && split_menu_target(0)->w > single_digit_width);
        split_menu_frame(PAD_LEFT, 0, 26);
        split_menu_frame(0, 0, 26);
        assert(target->value == 98);
        split_menu_tap(0, 43);
        split_menu_race(7);
        assert(game.challenge_tallies[0x1e] == 98);
        ship_game_race_restart(&game, 0, ship_game_race_clock(&game));
        race_countdown_state.halt = race_countdown_state.countdown_phase = 0;
        race_ships[race_secondary_racer_index].flags |= 0x40;
        game.challenge_tallies[race_secondary_racer_index] = 98;
        assert(!ship_game_race_frame_finish(&game));
        ship_game_race_event_time(&game, ship_game_race_clock(&game));
        const Racer *winner = &race_racers[race_secondary_racer_index];
        assert(winner->destroyed == 2);
        ship_game_race_frame_ships(&game);
        assert(winner->replay_camera_timer == 149 && winner->camera->section);
        ship_game_race_frame_ships(&game);
        assert(winner->replay_camera_timer == 148);
        puts("native split eliminator: target bounds, phase-7 entry and player two victory camera");
        return;
    }

    split_menu_frame(PAD_L1, 0, 3);
    assert(pages[3].selected == 0 && pages[39].selected == 0);
    split_menu_tap(6, 39);
    assert(pages[3].selected == 6);
    split_menu_tap(5, 3);
    assert(pages[3].selected == 0 && pages[39].selected == 0);
    /* The existing row also works from a virtual pad, not just touch. */
    split_menu_frame(PAD_UP, 0, 3); /* wrap to the last enabled row */
    for (unsigned i = 0; pages[3].selected != 6; ++i) {
        assert(i < 4);
        split_menu_frame(0, 0, 3);
        split_menu_frame(PAD_UP, 0, 3);
    }
    split_menu_frame(PAD_CROSS, 0, 39);
    split_menu_frame(PAD_TRIANGLE, 0, 3);
    split_menu_frame(PAD_R1, 0, 39);

    /* The tournament skips track selection and returns to the proper
     * split branch when backed out. */
    split_menu_tap(2, 43);
    split_menu_tap((unsigned)pages[43].selected, 4);
    split_menu_tap((unsigned)pages[4].selected, 6);
    split_menu_frame(PAD_TRIANGLE, 0, 4);
    split_menu_frame(0, 0, 4);
    split_menu_frame(PAD_TRIANGLE, 0, 43);
    split_menu_frame(0, 0, 43);
    split_menu_frame(PAD_TRIANGLE, 0, 39);

    /* Grant one prototype track as a profile fixture. Keep mode and track
     * routing itself on the input path. */
    for (unsigned i = 0; i < 4; ++i)
        player_profile.unlocks.rows[i].tracks[ship_challenge_track(0, 2)] = 1;
    split_menu_frame(0, 0, 39);
    split_menu_tap(3, 4);
    split_menu_tap((unsigned)pages[4].selected, 32);
    split_menu_frame(PAD_TRIANGLE, 0, 4);
    split_menu_frame(0, 0, 4);
    split_menu_frame(PAD_TRIANGLE, 0, 39);

    split_menu_tap(0, 43);
    split_menu_race(0);
    puts("native split menu: shortcuts, rows, Back, tournament/prototype routes, and phase-0 entry");
}

static void split_menu_legacy_check(void)
{
    ShipFrontendRuntime *front = &game.host->frontend;
    /* Check the retained legacy player-count page without synthesizing a
     * saved split race or changing the old tape's boot checkpoints. */
    front->screen = 2;
    split_menu_frame(0, 0, 2);
    split_menu_frame(PAD_RIGHT, 0, 2);
    assert(front->pages[2].selected == 1);
    split_menu_frame(PAD_CROSS, 0, 3);
    split_menu_frame(PAD_R1, 0, 3);
    assert(front->pages[3].selected == 0 && !race_split_screen);
    split_menu_tap(6, 39);
    assert(game.host->frame.menu_shown.menu.targets[5].w == 0);
    split_menu_frame(PAD_L1, 0, 39);
    split_menu_frame(PAD_TRIANGLE, 0, 3);
    puts("native legacy menu: player-count selection, no live player-mode shortcuts or return row");
}

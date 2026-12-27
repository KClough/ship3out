/* Retail MainFeLoop 800dc0b0. Game-code notice: src/game/UPSTREAM_NOTICE. */
#include "game_main.h"
#include "frontend_language.h"
#include "sim_boot.h"
#include "game_state.h"
#include "asset.h"
#include "effects.h"
#include "resources.h"
#include "sound_reverb.h"
#include "nfe_save.h"
#include "progression.h"
#include "transform_ops.h"
#include "progression_awards.h"
#include "racer_projection.h"
#include "racer_state.h"
#include "card.h"
#include "pad_native.h"
#include "wipe/config.h"
#ifdef SHIP_DS
#include "ds_save.h"
#include "settings_game.h"
#endif
#ifdef SHIP_PSX
#include "psx.h"
#include "frontend_psx.h"
#include "nfe_state.h"
#include <kernel.h>
#include <libapi.h>
#include <stdlib.h>
#endif
#include <romio.h>
#include <libetc.h>
#include <stdio.h>
#include "ship_abort.h"
#include <string.h>

void ship_game_frontend_pages_refresh(ShipGame *game)
{
    ShipFrontendRuntime *front = &game->host->frontend;
    const ShipExecutableData *exe = &game->executable;
    sprintf(front->profile, "[%s]", game->language.strings[123]);
    const ShipFrontendPageText text = {
        .messages = (const char *const *)game->language.strings,
        .tracks = (const char (*)[64])ship_executable_at(exe, 0x801749f8, 8 * 64),
        .vehicles = (const char (*)[64])ship_executable_at(exe, 0x801751f8, 6 * 64),
        .teams = (const char (*)[64])ship_executable_at(exe, 0x80175378, 8 * 64),
        .profile = front->profile, .display_mode = (uint32_t)game->display_mode,
        .font_selection = ship_asset_u16(ship_executable_at(exe, 0x80175794, 2)),
        .font_value = *ship_executable_at(exe, 0x80175778, 1),
    };
    ship_frontend_pages_fill(front->pages, front->classes, front->medals, &text);
    if (link_player_menu(game->port_settings.values.input_devices)) {
        ShipFrontendMenuPage *split = &front->pages[SHIP_FRONTEND_SPLIT_MENU];
        ShipFrontendMenuItem *single = &split->items[SHIP_FRONTEND_SINGLE_ROW];
        *single = split->items[0];
        strcpy((char *)single->retained, text.messages[93]);
        ship_asset_put16(single->retained + 0xe0, SHIP_FRONTEND_SINGLE_MENU);
        ship_asset_put16(split->title + 0x42, SHIP_FRONTEND_SINGLE_ROW + 1);
    }
#if !defined(SHIP_PSX) && !defined(SHIP_DS)
    if (game->port_settings.values.flags & LINK_SETTINGS_GAME_MENU)
#endif
    {
        ShipFrontendMenuPage *languages = &front->pages[1];
        _Static_assert(SHIP_LANGUAGE_ROWS <= sizeof languages->items / sizeof languages->items[0],
                       "language page overflow");
        for (int row = SHIP_RETAIL_LANGUAGE_ROWS; row < SHIP_LANGUAGE_ROWS; ++row) {
            ShipFrontendMenuItem *item = &languages->items[row];
            *item = languages->items[SHIP_RETAIL_LANGUAGE_ROWS - 1];
            strcpy((char *)item->retained, ship_port_text(ship_frontend_language_selector(row), PORT_LANGUAGE_NAME));
            ship_asset_put16(item->retained + 0xda, 126 + 8 * row);
        }
        ship_asset_put16(languages->title + 0x42, SHIP_LANGUAGE_ROWS);
    }
#ifdef SHIP_PSX
    ship_game_frontend_setup_pages(game);
#elif defined(SHIP_DS)
    /* Keep the retail row numbers for navigation and translated labels. */
    front->pages[11].items[1].enabled = 0; /* Controller setup */
    front->pages[11].items[2].enabled = 0; /* Sound */
    front->pages[11].items[3].enabled = 0; /* Video */
    front->pages[11].items[5].enabled = 0; /* Serial link */
    /* DS saves contain settings and records, not time trial recordings. */
    front->pages[33].items[1].enabled = 0;
#endif
    if (game->port_settings.values.flags & LINK_SETTINGS_GAME_MENU) {
        ShipFrontendMenuPage *main = &front->pages[3];
        unsigned row = ship_asset_u16(main->title + 0x42);
        if (getenv("SHIP3OUT_RECORDINGS")) {
            const unsigned options = row - 1;
            main->items[row++] = main->items[options];
            main->items[options] = main->items[1];
            main->items[options].enabled = 1;
            strcpy((char *)main->items[options].retained, FRONTEND_TEXT(game, FE_PLAY_RECORDING));
            ship_asset_put16(main->items[options].retained + 0xe0, LINK_SCREEN_RECORDINGS);
        }
        main->items[row] = main->items[1];
        main->items[row].enabled = 1;
        strcpy((char *)main->items[row].retained, FRONTEND_TEXT(game, FE_EXIT));
        ship_asset_put16(main->items[row].retained + 0xe0, SHIP_FRONTEND_EXIT);
        ship_asset_put16(main->title + 0x42, (uint16_t)(row + 1));
    }
}

void ship_game_frontend_begin(ShipGame *game)
{
    ShipFrontendRuntime *front = &game->host->frontend;
#ifdef SHIP_DS
    front->textures = game->host->race_visual.menu.textures;
    front->lines = game->host->race_visual.menu.lines;
#endif
    ship_trial_close(&game->session.trial);
    /* 801179b8's archive feeds MainFeLoop's textures, icons and text. A
     * level load starts a fresh temp heap. The NFE code entry is linked, so
     * it is skipped. */
#ifdef SHIP_DS_MENU
    extern uint8_t __ds_menu_end[];
    ship_heap_reset(ship_temp_heap, __ds_menu_end);
#else
    ship_heap_reset(ship_temp_heap, NULL);
#endif
    ship_archive_open(&game->files, "\\WIPEOUT3\\NFE.PB;1");
    ship_archive_next();
    front->skip_present = 0;
    front->name_flash = false;
    front->card_flags = front->scene_flags = 0;
    racer_class_index = 0;
    race_split_screen = 0;
    const ShipRacerClass parameters = {
        racer_class_projection_width[0], racer_class_projection_scale_x[0], racer_class_camera_left[0],
        racer_class_camera_right[0], racer_class_projection_height[0], racer_class_projection_scale_y[0],
    };
    ship_racer_projection(&game->host->game_renderer, &parameters);
    menu_mode = 1;
    front->input_mode = 1;
    game->session.quit = front->choice = 0;
    front->quit_prompt = SHIP_QUIT_CLOSED;
    front->eliminator_repeat[0] = front->eliminator_repeat[1] = -10;
    game->session.menu_input = 1;
    front->clock = ship_controller_clock(&game->poll, &game->host->frame);
    front->idle_deadline = (int32_t)((uint32_t)front->clock + 20000u);
    front->attract_deadline = (int32_t)((uint32_t)front->idle_deadline + 20000u);
    ship_sound_reverb_depth(&game->sound, 0);
    ship_sound_scene_mute(&game->sound, &game->spatial, (ShipSoundPhase){0, 0});
    ship_view_position((ViewObject *)game->assets.root, 0, 0, 0);
    ship_transform_camera_rotation(game->assets.root, 0, 0, 0);
    ship_view_position((ViewObject *)game->assets.root->parent, 0, 0, 0);
    ship_transform_camera_rotation(game->assets.root->parent, 0, 0, 0);
    /* 80137df4 is empty in retail. */
    front->pages = ship_heap_alloc_rear(ship_temp_heap, SHIP_FRONTEND_PAGES * sizeof *front->pages);
    front->packets = ship_heap_alloc_rear(ship_temp_heap, 512 * sizeof *front->packets);
    if (!front->pages || !front->packets) abort();
    memset(front->packets, 0, 512 * sizeof *front->packets);
    ship_game_frontend_pages_refresh(game);
}

/* 800d4894: both ports into the menu copies (active-high buttons) and the
 * racers' pad records, with the one-sample disconnect grace.  While player
 * two chooses (8011767c(2)), port 1 alone drives player one's state: its
 * buttons word, its held bits and their new presses. */
static void frontend_sample_pads(ShipGame *game, bool immediate)
{
    ShipFrontendRuntime *front = &game->host->frontend;
    ship_controller_publish(&game->poll, &game->host->frame);
    while (ship_controller_take(&game->poll, &game->host->frame)) {}
    front->connected = 0;
    for (unsigned i = 0; i < 2; ++i) {
        uint8_t snapshot[8] = {0, 0, 0xff, 0xff, 0x80, 0x80, 0x80, 0x80};
        const uint8_t *pad = ship_controller_pad(&game->poll, (int32_t)i * 4);
        if (immediate) {
            ship_psyz_pad_snapshot(i, snapshot);
            pad = snapshot;
        }
        ship_controller_record((uint8_t *)&front->pads[i], pad);
        ship_controller_record(i ? race_secondary_racer->pad_sample : race_primary_racer->pad_sample, pad);
        if (front->pads[i].type == 0x2300 || front->pads[i].type == 0x4100 || front->pads[i].type == 0x7300) {
            front->disconnected[i] = 0;
            front->connected |= (uint16_t)(1u << i);
        } else if ((int16_t)++front->disconnected[i] < 2) front->connected |= (uint16_t)(1u << i);
        else front->disconnected[i] = 2;
        front->pads[i].buttons = (uint16_t)~front->pads[i].buttons;
    }
}

static void frontend_route_secondary(ShipGame *game, bool decoded)
{
    ShipFrontendRuntime *front = &game->host->frontend;
    if (!ship_frontend_return(2, front->screen, front->pages[13].selected, front->pages[12].selected)) return;
    Racer *primary = race_primary_racer, *secondary = race_secondary_racer;
#ifdef SHIP_PSX
    /* Selecting a port chooses the bindings to edit, not an exclusive
     * input owner. Merge edges only: each pad keeps its own hold history. */
    if (psx_controller_page(front->screen)) {
        primary->pressed_pad_buttons |= secondary->pressed_pad_buttons;
        return;
    }
#endif
    if (front->connected & 2) {
        memcpy(primary->pad_sample + 2, secondary->pad_sample + 2, 2);
        if (!decoded) {
            const uint16_t held = secondary->held_pad_buttons;
            secondary->held_pad_buttons = 0;
            secondary->previous_pad_buttons = held;
            ship_control_hold(secondary, &race_countdown_state);
            secondary->pressed_pad_buttons = secondary->held_pad_buttons & ~held;
        }
        primary->pressed_pad_buttons = secondary->pressed_pad_buttons;
        primary->held_pad_buttons = secondary->held_pad_buttons;
    } else {
        memset(primary->pad_sample + 2, 0, 2);
        primary->pressed_pad_buttons = 0;
        primary->held_pad_buttons = 0;
    }
}

void ship_game_roster_begin(ShipGame *game)
{
    game->entry.saved_music_selection = game->entry.music_selection;
    game->race.base_textures = (uint16_t)game->textures.count;
    for (unsigned i = 0; i < 15; ++i) race_racers[i].local_view_slot = 0;
}

void ship_game_frontend_assets(ShipGame *game)
{
    ShipFrontendRuntime *front = &game->host->frontend;
    ShipFrontendMenuPage *pages = front->pages;
    uint8_t player = (uint8_t)race_primary_racer_index;
    ship_frontend_card_import(&game->entry, front->card, &player, &event_script_flags, "Game");
    ship_game_roster_begin(game);

    ship_active_heap = ship_temp_heap;
    for (unsigned i = 0; i < 2; ++i) {
        ship_texture_unpack(&game->texture_batch, ship_archive_entry(0));
        ship_texture_publish(&game->textures, &game->texture_batch);
        ship_archive_next();
    }
    ship_active_heap = ship_main_heap;
    texture_slot_count = (uint16_t)game->textures.count;
    memcpy(front->textures, game->texture_table + game->race.base_textures, 218 * sizeof *front->textures);
    ship_frame_color(&game->host->frame, 107, 99, 90);
    front->replay_names[0][0] = front->replay_names[1][0] = 0;
    front->replay_state = 0;
    if (game->session.attract_shown == 1 || front->attract_phase) front->screen = 0;
    if (front->race_mode == 2) {
        bool refresh = false;
        switch (front->menu_counter) {
        case 6:
            refresh = true; front->screen = 3; pages[3].selected = 3;
            break;
        case 7:
            refresh = true; front->screen = 3;
            break;
        case 8:
            refresh = true; front->screen = 3; pages[3].selected = 2;
            if (game->challenge.kind < 4) {
                static const int16_t selections[4] = {0, 2, 1, 3};
                pages[8].selected = selections[game->challenge.kind];
            }
            break;
        default:
            if ((uint32_t)front->screen >= 2) front->screen = 3;
            break;
        }
        if (refresh) {
            const ShipFrontendSelection selection = {
                .screen = pages[3].selected, .option = pages[39].selected, .link_option = pages[40].selected,
                .speed = pages[43].selected, .track = pages[5].selected, .challenge_track = pages[32].selected,
                .link_status = race_link_mode,
            };
            int32_t mode = ship_frontend_mode(&selection);
            ship_frontend_challenge_page(pages, &player_profile, front->screen, mode);
            ship_frontend_class_page(pages, &player_profile, front->screen, mode, race_link_mode);
            pages[9].selected = 0;
            while (pages[9].selected + 1 < 8 && pages[9].items[pages[9].selected + 1].enabled) ++pages[9].selected;
            pages[4].selected = 0;
            while (pages[4].selected + 1 < 4 && pages[4].items[pages[4].selected + 1].enabled) ++pages[4].selected;
        }
    } else if (front->race_mode == 0 || front->race_mode == 1) {
        race_link_mode = (uint8_t)front->race_mode;
        front->screen = front->race_mode ? 41 : 40;
        front->link_selection = 7;
        pages[3].selected = front->link_mode ? 6 : 7;
    } else front->screen = 0;
    frontend_sample_pads(game, false);
    frontend_route_secondary(game, false);
    pages[3].items[6].enabled = (front->connected & 3) == 3;
    front->dialog = 0;
    /* 800c0430: both card icons into temp-owned records and VRAM; the second
     * replaces the first. */
    ship_active_heap = ship_temp_heap;
    for (unsigned i = 0; i < 2; ++i) {
        front->icon = ship_texture_upload_indexed(ship_archive_entry(0), 1);
        ship_archive_next();
    }
    ship_active_heap = ship_main_heap;
    /* 800e0260: the lines point into the archive-owned text, which lives
     * until the race's archive replaces NFE.PB. */
    front->line_count = ship_frontend_text_lines(front->lines, 171,
                                                 ship_archive_entry(0), ship_archive_entry_size());
    ship_archive_next();
    front->input_active = 0;
    strcpy((char *)pages[22].title + 0x24, (const char *)game->language.strings[87]);
    if (game->session.result_pending) {
        game->session.result_pending = 0;
        pages[3].selected = 1;
        front->screen = 33;
    }
    ship_frontend_controls_pack(front->card, &game->controls);
    memcpy(front->controls, front->card + 0x34, sizeof front->controls);
}

void ship_game_frontend_finish(ShipGame *game)
{
    ShipFrontendRuntime *front = &game->host->frontend;
    ShipFrontendMenuPage *pages = front->pages;
    ship_controller_calibrate(&game->poll, 0, 0, 6, 80, 0, 255);
    ship_controller_calibrate(&game->poll, 4, 0, 6, 80, 0, 255);
    if (race_phase == 6) game->entry.track_id = 1;
    front->presentation_mode = 2;
    front->attract_phase = 0;
    ship_control_latch(race_racers, race_racer_count);
    ship_loading_finish_pair(&game->host->loading);
    ship_resources_finish(ship_game_resources(game));
    ship_display_dither(&game->host->display, 0);
    ship_frame_color(&game->host->frame, 107, 99, 90);
    game->sound_mode = game->entry.mono_audio ? 1 : 2;
    ship_sound_engine_stop(&game->sound, &game->spatial, &game->sound_engine, 107);
    ship_sound_output_mode(&game->sound, game->sound_mode, (ShipSoundExternal){0});
    ship_sound_engine_start(&game->sound, &game->spatial, &game->sound_geometry, &game->sound_engine);
    ship_sound_cd_volume(&game->sound, game->entry.music_volume * 255 / 100);
    ship_sound_master_volume(&game->sound, game->entry.sfx_volume, game->entry.sfx_volume);
    ship_heap_report(ship_main_heap, "About to MainFeLoop");
    ship_heap_report(ship_temp_heap, "About to MainFeLoop");
    bool classic = game->entry.track_group == 0;
    /* Only the first frontend visit loads the card. Returning from a race
     * must not replace unsaved settings or progress. */
    if (front->loaded) {
        front->loaded = 0;
#ifdef SHIP_PSX
        ship_game_autoload(game);
        /* A saved language skips the page rebuild that normally selects
         * Wipeout 3. Only restore the previous league after a race. */
        classic = false;
#elif defined(SHIP_DS)
        ship_game_autoload(game);
#else
        front->cards.flags[0] = 1;
        ship_frontend_card_poll(&front->cards, &game->host->frame, 0, front->card_flags);
        if (front->card_auto) ship_game_autoload(game);
#endif
    }
    pages[43].selected = classic;
    pages[4].selected = (int8_t)game->entry.speed_class;
    if (game->entry.track_group == 2) {
        pages[3].selected = 5;
        pages[40].selected = 3;
    }
    if (front->link_mode) {
        pages[3].selected = 6;
        pages[39].selected = 0;
        if (front->menu_counter == 7) pages[40].selected = pages[39].selected = 1;
        else if (front->menu_counter == 6) pages[40].selected = pages[39].selected = 2;
        if (game->entry.track_group == 2) pages[39].selected = 3;
        if (front->screen == SHIP_FRONTEND_SINGLE_MENU &&
            link_player_menu(game->port_settings.values.input_devices))
            front->screen = SHIP_FRONTEND_SPLIT_MENU;
    }
    if (game->entry.track_group == 2) {
        int32_t status;
        pages[32].selected = (int16_t)ship_challenge_class(game->entry.track_id - 1, &status);
    }
}

/* 800d4ae8: expose only the negotiated device's controller pages. */
static void frontend_device_pages(ShipGame *game)
{
    ShipFrontendRuntime *front = &game->host->frontend;
    ShipFrontendMenuPage *pages = front->pages;
    ship_asset_put16(pages[14].title + 0x42, 10);
    pages[13].items[2].enabled = ship_controller_actuators(&game->host->controller, 0) ||
                                  ship_controller_actuators(&game->host->controller, 4);
#ifdef SHIP_PSX
    /* Don't navigate an empty binding page or wait for input from a
     * disconnected second pad. The editor only commits on Exit. */
    if (psx_controller_page(front->screen) && !(front->connected & (1u << pages[13].selected)))
        front->screen = 13;
#endif
    for (unsigned port = 0; port < 2; ++port) {
        const uint16_t type = front->pads[port].type;
        if (type == 0x4100 || type == 0x7300 || type == 0x2300) {
            const bool buttons = type != 0x2300;
            ship_asset_put16(pages[13].items[port].retained + 0xe0, buttons ? 14 : 21);
            if (front->screen == 14 && pages[13].selected == (int16_t)port) {
                ship_asset_put16(pages[14].items[9].retained + 0xe0, buttons ? 13 : 21);
                pages[14].items[2].enabled = pages[14].items[7].enabled = buttons;
            }
        } else if (ship_frontend_return(port + 1, front->screen, pages[13].selected, pages[12].selected)) {
#ifndef SHIP_PSX
            ship_asset_put16(pages[14].title + 0x42, 0);
#endif
        }
    }
}

/* 800dbd88: roster-owned player names override the persistent credits rows. */
static void frontend_names(ShipGame *game)
{
    RosterEntry *entry = &game->entry;
    ShipFrontendRuntime *front = &game->host->frontend;
    const char *first = entry->local_p1_name, *second = entry->local_p2_name;
    if (race_link_mode == 0) {
        if (strncmp(entry->remote_p1_name, "PLAYER ", 7) == 0)
            strcpy(entry->remote_p1_name, front->pages[3].selected == 6 ? "PLAYER 3" : "PLAYER 2");
        if (strncmp(entry->remote_p2_name, "PLAYER ", 7) == 0)
            strcpy(entry->remote_p2_name, front->pages[3].selected == 6 ? "PLAYER 4" : "PLAYER 3");
    } else if (race_link_mode == 1) {
        /* Link display aliases must not overwrite saved local defaults. */
        if (strcmp(first, "PLAYER 1") == 0) first = front->movie_state ? "PLAYER 3" : "PLAYER 2";
        if (strcmp(second, "PLAYER 2") == 0) second = front->movie_state ? "PLAYER 4" : "PLAYER 3";
    }
    char (*names)[9] = game->session.player_names;
    strcpy(names[8], "A WALKER");
    strcpy(names[9], "G MCKILL");
    strcpy(names[10], "JOSEE");
    strcpy(names[11], "BEN");
    strcpy(names[race_primary_racer_index], first);
    if (race_secondary_racer_index >= 0) strcpy(names[race_secondary_racer_index], second);
    if (race_remote_primary_index >= 0) strcpy(names[race_remote_primary_index], entry->remote_p1_name);
    if (race_remote_secondary_index >= 0) strcpy(names[race_remote_secondary_index], entry->remote_p2_name);
}

void ship_game_frontend_poll(ShipGame *game)
{
    ShipFrontendRuntime *front = &game->host->frontend;
    ShipFrontendMenuPage *pages = front->pages;
    const ShipExecutableData *exe = &game->executable;
    ship_frame_claim(&game->host->frame);
    ship_game_music_update(game);
    front->clock = ship_controller_clock(&game->poll, &game->host->frame);
    front->input_active = 0;
    for (unsigned i = 0; i < 512; ++i) front->packets[i].active = 0;
#if defined(SHIP_DS3D) && !defined(DS_SCRIPTED_INPUT)
    /* The DS driver publishes one captured transition per menu poll.
     * Decode it now, not the previous PAL controller transfer. */
    const bool fast = true;
#else
    const bool fast = (game->port_settings.values.flags & LINK_SETTINGS_FAST_MENU) != 0;
#endif
    race_primary_racer_index = race_link_mode == 2 || !race_link_enabled || race_link_mode == 0 ? 9 : 8;
    race_primary_racer = &race_racers[race_primary_racer_index];
    race_secondary_racer = &race_racers[10];
    if (fast) frontend_sample_pads(game, true);
    ship_control_latch(race_racers, race_racer_count);
    ship_control_hold(race_primary_racer, &race_countdown_state);
    ship_control_hold(race_secondary_racer, &race_countdown_state);
    /* NFE's 8011ac04 calls pass cleared scalar masks, not the racer's
     * ControlState address (lw a2 at 800dcc90/800dcce8). They do not update
     * these racers. Menu input uses the held-button state populated above. */
    ship_racer_input_edges(race_racers, race_racer_count, &game->session.input_pending, &game->session.input_latched);
    if (!fast) frontend_sample_pads(game, false);
    frontend_route_secondary(game, fast);
    frontend_device_pages(game);
    /* Native local play has no PSX serial-link transport. */
    if (race_link_enabled != 0) abort();
    frontend_names(game);
    const ShipFrontendSelection selection = {
        .screen = pages[3].selected, .option = pages[39].selected,
        .link_option = pages[40].selected, .speed = pages[43].selected,
        .track = pages[5].selected, .challenge_track = pages[32].selected,
        .link_status = race_link_mode,
    };
    const int32_t mode = ship_frontend_mode(&selection);
    if (front->screen == 43) {
        const uint16_t next = pages[3].selected == 2 ? 8 : 4;
        ship_asset_put16(pages[43].items[0].retained + 0xe0, next);
        ship_asset_put16(pages[43].items[1].retained + 0xe0, next);
        const uint8_t *tracks = ship_executable_at(exe, 0x8017be44, 4);
        pages[5].selected = tracks[mode];
        pages[6].selected = tracks[3];
    }
    if (race_link_mode == 2) {
        const ShipProgressionAwards awards = {
            .profile = &player_profile, .entry = &frontend_code_state, .notes = &game->session.notes,
            .messages = (const uint8_t *const *)game->language.strings,
            .class_ranges = ship_executable_at(exe, 0x80175ca0, 9),
            .special_reward = &game->session.special_reward,
            .class_rewards = ship_executable_at(exe, 0x80175eec, 2), .mode = race_phase,
        };
        ship_progression_awards(&awards);
        ship_frontend_record_pages(pages, &player_profile, mode);
        pages[3].items[2].enabled = 1;
        ship_frontend_challenge_page(pages, &player_profile, front->screen, mode);
        pages[40].items[2].enabled = pages[39].items[2].enabled = pages[3].items[3].enabled = 1;
    }
    ship_frontend_class_availability(pages, &player_profile, mode);
    ship_frontend_class_page(pages, &player_profile, front->screen, mode, race_link_mode);
    const bool unlocked = ship_frontend_unlock_refresh(&player_profile, (uint8_t *)&race_cheat_flags,
                                                       pages, &race_link_mode) ||
                            ((const uint8_t *)&race_cheat_flags)[4] != 0;
    pages[40].items[3].enabled = pages[39].items[3].enabled = pages[3].items[5].enabled = unlocked;
    if (race_link_mode < 2) {
        const uint8_t *profile = (const uint8_t *)&player_profile;
        for (unsigned track = 0; track < 8; ++track) {
            bool available = false;
            for (unsigned player = 0; player < 2 && !available; ++player) {
                for (unsigned speed = 0; speed < 4; ++speed) {
                    if (profile[0x1e58 + track + player * 8 + speed * 40] == 1) {
                        available = true;
                        break;
                    }
                }
            }
            pages[6].items[track].enabled = pages[7].items[track].enabled = available;
        }
    }
}

void ship_game_frontend_end(ShipGame *game)
{
    ShipFrontendRuntime *front = &game->host->frontend;
    /* Retail's exit local: only the attract demo leaves with a phase. */
    const bool attract = front->attract_phase != 0;
    if (!game->session.quit) {
        fprintf(stderr, "[G] frontend: exit without a race selection\n");
        abort();
    }
    game->frontend_result = attract;
    game->session.menu_input = 0;
    front->menu_counter = race_phase;
    front->race_mode = race_link_mode;
    front->link_mode = race_split_screen;
    ship_frame_color(&game->host->frame, 0, 0, 0);
    game->host->loading.label = (const uint8_t *)game->language.strings[168];
    game->host->loading.link_mode = race_split_screen;
    game->host->loading.font_override = game->session.quit;
    ship_resources_begin(ship_game_resources(game), &game->host->display, ship_loading_screen);
    const RosterEntry *entry = &game->entry;
    ship_controller_calibrate(&game->poll, 0, (int8_t)entry->p1_twist_center_offset, entry->p1_twist_dead_zone, entry->p1_twist_endpoint, 0, 255);
    ship_controller_calibrate(&game->poll, 4, entry->p2_twist_center_offset, entry->p2_twist_dead_zone, entry->p2_twist_endpoint, 0, 255);
    ship_active_heap = ship_temp_heap;
    for (int32_t i = game->race.base_textures; i < (int32_t)texture_slot_count; ++i)
        ship_heap_free(ship_active_heap, (uintptr_t)game->texture_table[i]);
    game->host->resources.phase = 0;
    ship_active_heap = ship_main_heap;
    DrawSync(0);
    front->input_mode = 0;
    if (attract) {
        /* MainFeLoop's attract tail: a random class picks the demo course
         * (80104aa0, 80117c08, 80117cf4) for an unlinked mode-0 race. */
        RosterEntry *setup = &game->entry;
        setup->entrant_count = setup->configured_grid_size;
        const int32_t pick = ship_effect_random(&cosmetic_random) % 2;
        const uint8_t course = front->attract_course;
        setup->speed_class = 1;
        setup->track_id = (uint8_t)(ship_challenge_track(course, pick) + 1);
        setup->ship_class_pool[0] = (uint8_t)ship_challenge_track_order(course);
        setup->ship_class_pool[3] = 3;
        setup->ship_class_pool[1] = 1;
        setup->ship_class_pool[2] = 2;
        race_phase = 0;
        race_split_screen = 0;
        race_secondary_racer_index = -1;
        /* The next course advances only while its class-1 row unlock is set.
         * At course 7 retail reads past its eight-entry stack copy, then
         * wraps to 0 whatever it read; that read is skipped. */
        if (course + 1 >= 8 || !player_profile.unlocks.rows[1].tracks[ship_challenge_track(course + 1, pick)])
            front->attract_course = 0;
        else
            front->attract_course = course + 1;
        race_roster_ready = 0;
        return;
    }
    /* 80137df4 is empty; VSync, not a host sleep, owns these five fields. */
    for (unsigned i = 0; i < 5; ++i) VSync(0);
}

#ifndef SHIP_DS
/* Retail transfers a 0x100-byte header and 0x3000-byte payload in a two-block
 * card file. Even when overwriting a save, it never transfers the last 0xf00 bytes. */
enum { SAVE_HEADER = 0x100, SAVE_TRANSFER_BYTES = SAVE_HEADER + 0x3000,
       SAVE_BYTES = CARD_GAME_BYTES, SAVE_PROFILE = 0x24, PROFILE_BYTES = 0x2270, SAVE_CONTROLS = 0x2294 };
static const char game_save[] = "bu00:" CARD_GAME_FILE;
_Static_assert(offsetof(PlayerProfile, best[2]) == PROFILE_BYTES, "retail profile payload");

#ifdef SHIP_PSX
/* File offset 0x3100, outside both retail transfers. Extend S3V1 in
 * place: older files have zeros after the video pairs. Check the language
 * independently so damage to either setting doesn't invalidate the other. */
static const uint8_t video_tag[4] = {'S', '3', 'V', 1};
enum { SAVE_VIDEO_BYTES = 8, SAVE_LANGUAGE_BYTES = SAVE_VIDEO_BYTES + 2,
       SAVE_SETTINGS_BYTES = SAVE_LANGUAGE_BYTES + 4 };
_Static_assert(SAVE_TRANSFER_BYTES + SAVE_SETTINGS_BYTES <= SAVE_BYTES, "settings fit card");
#endif

bool ship_game_save_exists(void)
{
    int fd = psyz_open(game_save, FREAD);
    return fd >= 0 && psyz_close(fd) >= 0;
}

static void copy_saved_name(void *to, const void *from)
{
    const uint8_t *name = from;
    const uint8_t *end = memchr(name, 0, 8);
    const size_t length = end ? (size_t)(end - name) : 8;
    memcpy(to, name, length);
    ((uint8_t *)to)[length] = 0;
}

static void merge_progress_bytes(void *destination, const void *source, size_t size)
{
    uint8_t *to = destination;
    const uint8_t *from = source;
    for (size_t i = 0; i < size; ++i)
        if (from[i] > to[i]) to[i] = from[i];
}

static void merge_profile(const uint8_t source[PROFILE_BYTES])
{
    PlayerProfile saved;
    memcpy(&saved, source, PROFILE_BYTES);
    PlayerProfile *dst = &player_profile;
    for (unsigned mode = 0; mode < 2; ++mode)
        for (unsigned track = 0; track < 22; ++track)
            for (unsigned kind = 0; kind < 2; ++kind)
                for (unsigned rank = 0; rank < 4; ++rank) {
                    RecordEntry *to = &dst->records[mode][track][kind][rank];
                    const RecordEntry *from = &saved.records[mode][track][kind][rank];
                    if (from->time < to->time) {
                        to->time = from->time;
                        to->ship_class = from->ship_class;
                        copy_saved_name(to->name, from->name);
                    }
                }
    merge_progress_bytes(dst->race_awards, saved.race_awards, sizeof dst->race_awards);
    /* 800c11ac compares row pointers for the first two mode flags. The card
     * reader allocates below the live profile, so it never imports those flags. */
    const size_t tracks = offsetof(UnlockRow, tracks);
    for (unsigned row = 0; row < 4; ++row) {
        merge_progress_bytes(dst->unlocks.slots[row] + tracks, saved.unlocks.slots[row] + tracks,
                             sizeof(UnlockRow) - tracks);
    }
    const size_t results = offsetof(PlayerProfile, challenge_results);
    merge_progress_bytes((uint8_t *)dst + results, source + results, offsetof(PlayerProfile, best) - results);
    for (unsigned mode = 0; mode < 2; ++mode)
        for (unsigned cup = 0; cup < 4; ++cup) {
            BestRound *to = &dst->best[mode][cup];
            const BestRound *from = &saved.best[mode][cup];
            if (from->points > to->points ||
                (from->points == to->points && from->points == (cup == 3 ? 80 : 40) &&
                 from->time < to->time)) {
                copy_saved_name(to->name, from->name);
                memcpy(to->rounds, from->rounds, sizeof to->rounds);
                to->points = from->points;
                to->time = from->time;
            }
        }
}
#endif

void ship_game_frontend_apply_controls(ShipGame *game, const uint8_t *bindings)
{
    static const uint8_t actions[] = {5, 1, 0, 2, 4, 3, 6, 7};
    ShipFrontendRuntime *front = &game->host->frontend;
    for (unsigned p = 0; p < 2; ++p)
        for (unsigned mode = 0; mode < 3; ++mode) {
            /* Digital and DualShock use the same physical buttons. */
            const uint8_t *row = bindings + p * 54 + (mode == 1 ? 18 : 0);
            memcpy(front->controls + p * 54 + mode * 18, row, 18);
            for (unsigned i = 0; i < sizeof actions; ++i)
                game->controls.action[actions[i]][p][mode] = ship_asset_u16(row + 2 * i);
        }
    memcpy(front->card + 0x34, front->controls, sizeof front->controls);
}

#ifdef SHIP_DS
/* The DS owns both the original settings and progress. Keep the complete
 * profile, including the class unlock flags the retail merge skips. */
typedef struct {
    LinkOriginal original;
    uint8_t language, flip_unlocked, class_rewards[2];
    uint8_t rumble[2], reserved[2];
} DsSettings;

typedef struct {
    DsSettings settings;
    PlayerProfile profile;
} DsSave;

_Static_assert(sizeof(DsSettings) == 84 && sizeof(PlayerProfile) == 0x2330, "DS save v1");

bool ship_game_save_exists(void)
{
    return ds_save_exists();
}

/* Called on menu transitions and in races, when the menu overlay and icon
 * no longer exist. Hash the live profile rather than keeping a second copy. */
static bool ds_write_game(const ShipGame *game, bool manual)
{
    DsSettings settings = {
        .language = ship_frontend_language_row(game->display_mode),
        .flip_unlocked = race_cheat_flags.unlock_cheats[0],
        .rumble = {game->entry.p1_rumble_enabled, game->entry.p2_rumble_enabled},
    };
    ship_settings_original_read(game, &settings.original);
    memcpy(settings.class_rewards, ship_executable_at(&game->executable, 0x80175eec, 2), 2);
    return ds_save_store(&settings, sizeof settings, &player_profile, sizeof player_profile, manual);
}

bool ship_game_autosave(const ShipGame *game)
{
    return ds_write_game(game, false);
}

ShipSaveStatus ship_game_save(ShipGame *game, bool write)
{
    if (write) return ds_write_game(game, true) ? SHIP_SAVE_WRITTEN : SHIP_SAVE_ERROR;
    DsSave save;
    enum DsSaveLoad result = ds_save_load(&save, sizeof save);
    if (result != DS_SAVE_LOADED) return result == DS_SAVE_EMPTY ? SHIP_SAVE_MISSING : SHIP_SAVE_ERROR;

    ShipFrontendRuntime *front = &game->host->frontend;
    const DsSettings *settings = &save.settings;
    ship_settings_original_apply(game, &settings->original);
    game->entry.p1_rumble_enabled = settings->rumble[0];
    game->entry.p2_rumble_enabled = settings->rumble[1];
    race_cheat_flags.unlock_cheats[0] = settings->flip_unlocked;
    memcpy(ship_executable_at(&game->executable, 0x80175eec, 2), settings->class_rewards, 2);
    player_profile = save.profile;
    /* Keep language selection accessible at boot with the saved row selected. */
    if (settings->language < SHIP_LANGUAGE_ROWS) {
        int change = settings->language - ship_frontend_language_row(game->display_mode);
        if (change) ship_game_step_language(game, change, false);
        front->pages[1].selected = settings->language;
    }
    ship_frontend_controls_pack(front->card, &game->controls);
    memcpy(front->controls, front->card + 0x34, sizeof front->controls);
    game->sound_mode = game->entry.mono_audio ? 1 : 2;
    ship_sound_output_mode(&game->sound, game->sound_mode, (ShipSoundExternal){0});
    ship_sound_cd_volume(&game->sound, (uint8_t)(game->entry.music_volume * 255 / 100));
    ship_sound_master_volume(&game->sound, game->entry.sfx_volume, game->entry.sfx_volume);
    return SHIP_SAVE_LOADED;
}

void ship_game_autoload(ShipGame *game)
{
    ShipSaveStatus result = ship_game_save(game, false);
    if (result == SHIP_SAVE_ERROR) fprintf(stderr, "[G] %s\n", ds_save_status());
#ifdef DS_SAVE_PROBE
    /* Two independent boots on the same test SD. The second must restore
     * the newer autosave, not the older manually saved generation. */
    RecordEntry *record = &player_profile.records[0][0][0][0];
    const char *message = "failed";
    if (result == SHIP_SAVE_MISSING) {
        game->entry.sfx_volume = 40;
        strcpy(game->entry.local_p1_name, "PROBE");
        record->time = 1234;
        player_profile.race_awards[0][0][0] = 1;
        player_profile.unlocks.rows[3].modes[1] = 1;
        if (ship_game_save(game, true) == SHIP_SAVE_WRITTEN) {
            game->entry.sfx_volume = 60;
            if (ship_game_autosave(game)) message = "written";
        }
    } else if (result == SHIP_SAVE_LOADED && !strcmp(game->entry.local_p1_name, "PROBE") &&
               record->time == 1234 && player_profile.race_awards[0][0][0] == 1 &&
               player_profile.unlocks.rows[3].modes[1] == 1) {
        if (game->entry.sfx_volume == 60) message = "verified";
        if (game->entry.sfx_volume == 40) message = "recovered";
    }
    fprintf(stderr, "DS_SAVE_PROBE %s\n", message);
#endif
}
#else
/* Shared progress; automatic saves keep the card's retail settings while
 * ship3out.cfg owns the PC and console settings. */
static void save_progress(const ShipGame *game, uint8_t *data)
{
    memcpy(data + 18, game->entry.local_p1_name, 9);
    memcpy(data + 27, game->entry.local_p2_name, 9);
    memcpy(data + SAVE_PROFILE, &player_profile, PROFILE_BYTES);
    data[0x232c] = race_cheat_flags.unlock_cheats[0];
    memcpy(data + 0x232d, ship_executable_at(&game->executable, 0x80175eec, 2), 2);
}

static void load_progress(ShipGame *game, const uint8_t *data)
{
    RosterEntry *entry = &game->entry;
    memcpy(entry->local_p1_name, data + 18, 9);
    memcpy(entry->local_p2_name, data + 27, 9);
    entry->local_p1_name[8] = entry->local_p2_name[8] = 0;
    ship_challenge_encode(&frontend_code_state, (const uint8_t *)entry->local_p1_name, (uint8_t *)&frontend_code_state + 0x12);
    ship_challenge_encode(&frontend_code_state, (const uint8_t *)entry->local_p2_name, (uint8_t *)&frontend_code_state + 0x1b);
    merge_profile(data + SAVE_PROFILE);
    race_cheat_flags.unlock_cheats[0] = data[0x232c];
    memcpy(ship_executable_at(&game->executable, 0x80175eec, 2), data + 0x232d, 2);
}

/* The payload after the header; `card` is MainFeLoop's card record with the
 * controls packed. Bytes it does not name stay as the caller zeroed them. */
static void save_payload(const ShipGame *game, const uint8_t *card, uint8_t *data)
{
    const RosterEntry *entry = &game->entry;
    ship_asset_put16(data, entry->music_volume);
    ship_asset_put16(data + 2, entry->sfx_volume);
    ship_asset_put16(data + 4, entry->display_offset_x);
    ship_asset_put16(data + 6, entry->display_offset_y);
    data[0x08] = entry->music_selection;
    data[0x09] = entry->mono_audio;
    data[0x0a] = entry->weapons_enabled;
    data[0x0b] = entry->camera_preset;
    data[0x0c] = entry->split_vertical;
    data[0x0d] = entry->widescreen;
    data[0x0e] = entry->configured_grid_size;
    data[0x0f] = entry->checkpoints_enabled;
    data[0x10] = entry->p1_rumble_enabled;
    data[0x11] = entry->p2_rumble_enabled;
    save_progress(game, data);
    memcpy(data + SAVE_CONTROLS, card + 0x34, sizeof game->host->frontend.controls);
    data[0x2326] = entry->p1_twist_center_offset;
    data[0x2327] = entry->p1_twist_dead_zone;
    data[0x2328] = entry->p1_twist_endpoint;
    data[0x2329] = (uint8_t)entry->p2_twist_center_offset;
    data[0x232a] = entry->p2_twist_dead_zone;
    data[0x232b] = entry->p2_twist_endpoint;
}

static ShipSaveStatus load_image(ShipGame *game, const uint8_t *image, long bytes)
{
    if (bytes < SAVE_TRANSFER_BYTES) return SHIP_SAVE_ERROR;
    const uint8_t *data = image + SAVE_HEADER;
    if (image[0] != 'S' || image[1] != 'C' || image[3] != 2 ||
        ship_asset_u16(data) > 100 || ship_asset_u16(data + 2) > 255) return SHIP_SAVE_ERROR;
    RosterEntry *entry = &game->entry;
    ShipFrontendRuntime *front = &game->host->frontend;
    entry->music_volume = ship_asset_u16(data);
    entry->sfx_volume = ship_asset_u16(data + 2);
    entry->display_offset_x = ship_asset_u16(data + 4);
    entry->display_offset_y = ship_asset_u16(data + 6);
    entry->music_selection = data[0x08];
    entry->mono_audio = data[0x09];
    entry->weapons_enabled = data[0x0a];
    entry->camera_preset = data[0x0b];
    entry->split_vertical = data[0x0c];
    entry->widescreen = data[0x0d];
    entry->configured_grid_size = data[0x0e];
    entry->checkpoints_enabled = data[0x0f];
    entry->p1_rumble_enabled = data[0x10];
    entry->p2_rumble_enabled = data[0x11];
    entry->saved_music_selection = entry->music_selection;
    game->music_extended = 0;
    entry->p1_twist_center_offset = data[0x2326];
    entry->p1_twist_dead_zone = data[0x2327];
    entry->p1_twist_endpoint = data[0x2328];
    entry->p2_twist_center_offset = (int8_t)data[0x2329];
    entry->p2_twist_dead_zone = data[0x232a];
    entry->p2_twist_endpoint = data[0x232b];
    load_progress(game, data);
    ship_game_frontend_apply_controls(game, data + SAVE_CONTROLS);
    front->presentation_mode = 2;
    game->sound_mode = entry->mono_audio ? 1 : 2;
    ship_sound_output_mode(&game->sound, game->sound_mode, (ShipSoundExternal){0});
    ship_sound_cd_volume(&game->sound, (uint8_t)(entry->music_volume * 255 / 100));
    ship_sound_master_volume(&game->sound, entry->sfx_volume, entry->sfx_volume);
#ifdef SHIP_PSX
    /* Keep retail's position PAL-compatible, even when saving in NTSC. */
    if ((unsigned)entry->display_offset_x > 32 || (unsigned)(entry->display_offset_y - 2) > 32) {
        entry->display_offset_x = 16;
        entry->display_offset_y = 18;
    }
    psx_ntsc_position = (PsxPosition){16, 18};
    PsxFps fps = psx_fps;
    bool ntsc = psx_ntsc;
    const uint8_t *video = image + SAVE_TRANSFER_BYTES;
    if (bytes >= SAVE_TRANSFER_BYTES + SAVE_VIDEO_BYTES && !memcmp(video, video_tag, sizeof video_tag)) {
        if (video[4] < PSX_FPS_COUNT && video[5] <= 1 &&
            (video[4] ^ video[6]) == 0xff && (video[5] ^ video[7]) == 0xff) {
            fps = (PsxFps)video[4];
            ntsc = video[5];
        }
        if (bytes >= SAVE_TRANSFER_BYTES + SAVE_SETTINGS_BYTES &&
            video[10] <= 32 && video[11] >= 10 && video[11] <= 26 &&
            (video[10] ^ video[12]) == 0xff && (video[11] ^ video[13]) == 0xff)
            psx_ntsc_position = (PsxPosition){video[10], video[11]};
        if (bytes >= SAVE_TRANSFER_BYTES + SAVE_LANGUAGE_BYTES &&
            video[8] >= 1 && video[8] <= SHIP_LANGUAGE_ROWS && (video[8] ^ video[9]) == 0xff) {
            ship_game_frontend_set_language(game, video[8] - 1);
            if (front->screen == 1) front->screen = 0;
        }
    }
    psx_video_apply(fps, ntsc, ntsc ? psx_ntsc_position :
                    (PsxPosition){entry->display_offset_x, entry->display_offset_y});
#endif
    return SHIP_SAVE_LOADED;
}

/* Screen 20's manual Load and Save. */
ShipSaveStatus ship_game_save(ShipGame *game, bool write)
{
    if (!ship_psyz_card_present(0)) return SHIP_SAVE_ERROR;
    uint8_t image[SAVE_BYTES];
    ShipFrontendRuntime *front = &game->host->frontend;
    if (write) {
        memset(image, 0, sizeof image);
        ship_frontend_save_header(image, "Game", front->icon, false);
        ship_frontend_controls_pack(front->card, &game->controls);
        save_payload(game, front->card, image + SAVE_HEADER);
#ifdef SHIP_PSX
        uint8_t *video = image + SAVE_TRANSFER_BYTES;
        memcpy(video, video_tag, sizeof video_tag);
        video[4] = psx_fps;
        video[5] = psx_ntsc;
        video[6] = (uint8_t)~video[4];
        video[7] = (uint8_t)~video[5];
        video[8] = ship_frontend_language_row(game->display_mode) + 1;
        video[9] = (uint8_t)~video[8];
        video[10] = psx_ntsc_position.x;
        video[11] = psx_ntsc_position.y;
        video[12] = (uint8_t)~video[10];
        video[13] = (uint8_t)~video[11];
#endif
        return ship_psyz_card_replace(game_save, image, sizeof image) ? SHIP_SAVE_WRITTEN : SHIP_SAVE_ERROR;
    }
    const int fd = psyz_open(game_save, FREAD);
    if (fd < 0) return SHIP_SAVE_MISSING;
    const long bytes = psyz_read(fd, image, sizeof image);
    psyz_close(fd);
    return load_image(game, image, bytes);
}

#ifdef SHIP_PSX
/* BIOS reads whole 128-byte sectors. Stop after the sector containing
 * the video and language settings; don't reserve a buffer in the race image. */
enum { AUTOLOAD_BYTES = SAVE_TRANSFER_BYTES + 128 };
static uint8_t *autoload_image;
static int autoload_fd;

void psx_autoload_begin(ShipGame *game)
{
    ShipFrontendRuntime *front = &game->host->frontend;
    if (!front->loaded) return;
    ShipFrontendCards *cards = &front->cards;
    InitCARD(0);
    StartCARD();
    _bu_init();
    ship_frontend_card_events_open(cards->software, cards->hardware);
    cards->flags[0] = 1;
    ship_frontend_card_poll(cards, NULL, 0, 0);
    if (!ship_psyz_card_present(0)) return;

    /* Async completion reports status, not length. Check the two-block
     * directory entry before trusting a successful transfer. */
    struct DIRENTRY entry;
    if (!firstfile((char *)game_save, &entry) || entry.size != SAVE_BYTES) return;
    int fd = psyz_open(game_save, FREAD | FASYNC);
    if (fd < 0) return;
    uint8_t *image = malloc(AUTOLOAD_BYTES);
    ship_frontend_card_events_clear(cards->software);
    if (!image || psyz_read(fd, image, AUTOLOAD_BYTES) < 0) {
        psyz_close(fd);
        free(image);
        return;
    }
    autoload_fd = fd;
    autoload_image = image;
}

void ship_game_autoload(ShipGame *game)
{
    if (!autoload_image) return;
    const int status = ship_frontend_card_wait(game->host->frontend.cards.software);
    psyz_close(autoload_fd);
    if (status == 0) load_image(game, autoload_image, AUTOLOAD_BYTES);
    free(autoload_image);
    autoload_image = NULL;
}
#else
/* The card save as last loaded or written. Its settings stay as they were
 * on the card, or as retail defaults in a new save: ship3out.cfg keeps
 * ship3out's. `ready` once the front end has loaded the save or, without
 * one, made the header a new save gets. */
static struct {
    uint8_t image[SAVE_BYTES];
    bool ready;
} autosave;

void ship_game_card_defaults(const ShipGame *game)
{
    uint8_t card[sizeof game->host->frontend.card] = {0};
    ship_frontend_controls_pack(card, &game->controls);
    memset(autosave.image, 0, sizeof autosave.image);
    save_payload(game, card, autosave.image + SAVE_HEADER);
}

void ship_game_autoload(ShipGame *game)
{
    if (!ship_psyz_card_present(0)) return;
    const int fd = psyz_open(game_save, FREAD);
    if (fd >= 0) {
        uint8_t image[SAVE_BYTES];
        const long bytes = psyz_read(fd, image, sizeof image);
        psyz_close(fd);
        if (bytes < SAVE_TRANSFER_BYTES || image[0] != 'S' || image[1] != 'C' || image[3] != 2) {
            fprintf(stderr, "[G] the card's game save is unreadable; it is kept and not saved over\n");
            return;
        }
        memset(image + bytes, 0, sizeof image - bytes);
        memcpy(autosave.image, image, sizeof image);
        load_progress(game, image + SAVE_HEADER);
    } else {
        ship_frontend_save_header(autosave.image, "Game", game->host->frontend.icon, false);
    }
    /* What a save would write now: only later changes reach the card. */
    save_progress(game, autosave.image + SAVE_HEADER);
    autosave.ready = true;
}

bool ship_game_autosave(const ShipGame *game)
{
    if (!autosave.ready) return true;
    uint8_t image[SAVE_BYTES];
    memcpy(image, autosave.image, sizeof image);
    save_progress(game, image + SAVE_HEADER);
    if (!memcmp(image, autosave.image, sizeof image)) return true;
    memcpy(autosave.image, image, sizeof image);
    return ship_psyz_card_replace(game_save, autosave.image, sizeof autosave.image);
}
#endif
#endif

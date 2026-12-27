#include "movie_stream.h"
#include "progression.h"
#include "str.h"

static unsigned movie_scanouts, movie_scanout_serial;
static bool movie_dismiss;

/* Observe real decoded scanout, then dismiss that movie with the controller. */
static void frontend_movie_field(void)
{
    uint32_t stamp, pitch;
    const uint8_t *pixels = ship_video_display(&stamp, &pitch, 320, 256);
    const bool visible = pixels != NULL;
    const unsigned serial = str_stream_serial();
    if (visible && serial != movie_scanout_serial) {
        movie_scanout_serial = serial;
        ++movie_scanouts;
        bytes(pixels, (size_t)pitch * 256);
    }
    ship_psyz_pad_input(0, true, visible && movie_dismiss ? PAD_CROSS : 0, 0, 0, false);
}

static void frontend_movies_check(void)
{
    ShipFrontendRuntime *front = &game.host->frontend;
    ShipPortSettings *settings = &game.port_settings;
    static const uint8_t hitomi[9] = "HITOMI\n";
    static const uint8_t regular[LINK_TEXT_KEYS] = "PILOT\n";
    const unsigned initial_stream = str_stream_serial();
    const uint8_t volume = game.entry.music_volume * 255 / 100;
    movie_dismiss = true;
    bool missing;
    ShipFile *raw = ship_file_open(&game.files, "\\psyg.str;1", &missing);
    assert(raw && !missing);
    uint8_t blocks[2 * SHIP_FILE_SECTOR];
    for (unsigned i = 0; i < 3; ++i) {
        assert(ship_file_read(raw, blocks, 2) == 2);
        bytes(blocks, sizeof blocks);
    }
    ship_file_close(raw);
    movie_scanout_serial = initial_stream;
    ship_psyz_field_boundary(frontend_movie_field);

    settings->values.flags = LINK_SETTINGS_CATEGORIES | LINK_SETTINGS_NAME_EDITOR | LINK_SETTINGS_FAST_MENU;
    front->screen = 11;
    settings->open = true;
    settings->page = SHIP_SETTINGS_NAME_1;
    ship_text_put(&game.text, regular);
    ship_game_frontend_input(&game);
    assert(strcmp(game.entry.local_p1_name, "PILOT") == 0 && cdda_playing());
    assert(str_stream_serial() == initial_stream);
    settings->name_length = 0;
    ship_game_frontend_draw(&game);
    ship_game_frontend_present(&game);

    settings->page = SHIP_SETTINGS_NAME_1;
    ship_game_frontend_poll(&game);
    ship_text_put(&game.text, hitomi);
    ship_game_frontend_input(&game);
    assert(str_stream_serial() == initial_stream + 2 && movie_scanouts == 2);
    assert(strcmp(game.entry.local_p1_name, "HITOMI") == 0);
    assert(settings->page == SHIP_SETTINGS_GAME && front->screen == 11);
    assert(game.sound.cd_volume == volume);
    ship_game_frontend_present(&game);
    ship_game_frontend_poll(&game);
    assert(cdda_playing());
    const uint32_t display_puts = ship_psyz_display_puts();
    ship_game_frontend_draw(&game);
    game.host->frame.enabled = 0;
    game.host->frame.fast_menu = true;
    ship_game_frontend_present(&game);
    game.host->frame.fast_menu = false;
    assert(ship_psyz_display_puts() > display_puts);

    /* The retail-style frontend uses a different name editor. Commit its
     * entered name with the same confirm edge that the controller supplies. */
    settings->values.flags = 0;
    front->screen = 36;
    front->pages[12].selected = 4;
    front->pages[36].selected = 0;
    ship_game_frontend_poll(&game);
    ship_game_frontend_draw(&game);
    uint8_t encoded[9];
    ship_challenge_encode(&frontend_code_state, hitomi, encoded);
    memcpy(frontend_code_state.edit_indices, encoded, 6);
    frontend_code_state.character_count = 6;
    frontend_code_state.confirm_selected = 1;
    race_primary_racer->pressed_pad_buttons = PAD_CROSS;
    ship_game_frontend_input(&game);
    assert(str_stream_serial() == initial_stream + 4 && movie_scanouts == 4);
    ship_game_frontend_present(&game);
    ship_game_frontend_poll(&game);
    ship_game_frontend_draw(&game);
    ship_game_frontend_input(&game);
    ship_game_frontend_present(&game);
    assert(front->screen == 12 && cdda_playing() && game.sound.cd_volume == volume);

    settings->values.flags = LINK_SETTINGS_CATEGORIES | LINK_SETTINGS_NAME_EDITOR |
                             LINK_SETTINGS_FAST_MENU | LINK_SETTINGS_SKIP_MOVIES;
    for (unsigned i = 0; i < 3; ++i) assert(ship_game_movie(&game, i) == 1);
    assert(str_stream_serial() == initial_stream + 4);
    front->screen = 11;
    settings->page = SHIP_SETTINGS_GAME;
    settings->game_row = 0;
    ship_game_frontend_poll(&game);
    assert((front->connected & 3) == 1);
    /* With no second pad, wrap from the first Game row past Done to Player 2 Name. */
    race_primary_racer->pressed_pad_buttons = PAD_UP;
    ship_game_frontend_input(&game);
    ship_game_frontend_input(&game);
    race_primary_racer->pressed_pad_buttons = PAD_CROSS;
    ship_game_frontend_input(&game);
    assert(settings->page == SHIP_SETTINGS_NAME_2);
    race_primary_racer->pressed_pad_buttons = 0;
    ship_text_put(&game.text, hitomi);
    ship_game_frontend_input(&game);
    ship_game_frontend_present(&game);
    ship_game_frontend_poll(&game);
    assert(strcmp(game.entry.local_p2_name, "HITOMI") == 0 && settings->page == SHIP_SETTINGS_GAME);
    assert(str_stream_serial() == initial_stream + 6 && movie_scanouts == 6 && cdda_playing());

    /* The code still does not play movies from pause. */
    const ShipMenuInput input = {.selected = race_primary_racer, .analog = &game.session.input_pending};
    settings->name[0] = 0;
    settings->name_length = 0;
    ship_text_put(&game.text, hitomi);
    assert(ship_port_settings_input(&game, SHIP_SETTINGS_NAME_1, &input, true) == SHIP_SETTINGS_BACK);
    assert(strcmp(game.entry.local_p1_name, "HITOMI") == 0 && cdda_playing());
    assert(str_stream_serial() == initial_stream + 6);

    /* Skip Intro must not suppress an earned movie. The results menu shares
     * both reward bytes with progression and the loaded card. */
    uint8_t *rewards = ship_executable_at(&game.executable, 0x80175eec, 2);
    rewards[0] = 1;
    rewards[1] = 0;
    game.session.special_reward = 1;
    game.entry.track_group = 1;
    game.entry.race_menu_state = 11;
    ship_game_race_results(&game);
    assert(game.entry.race_menu_state == 2 && !game.session.special_reward);
    assert(rewards[0] == 1 && rewards[1] == 1);
    assert(str_stream_serial() == initial_stream + 7 && movie_scanouts == 7);

    /* A previously rewarded class and Prototype have no movie to play. */
    for (int group = 0; group <= 2; group += 2) {
        game.entry.track_group = group;
        game.entry.race_menu_state = 11;
        ship_game_race_results(&game);
        assert(game.entry.race_menu_state == 2 && str_stream_serial() == initial_stream + 7);
    }
    movie_dismiss = false;

    /* Let the adjacent logos finish naturally: a read stopped at their
     * file boundary can restart the clip while its fade is still active. */
    settings->values.flags &= ~LINK_SETTINGS_SKIP_MOVIES;
    game.movie_buttons = 0;
    ship_psyz_pad_input(0, true, 0, 0, 0, false);
    ship_game_movie(&game, 2);
    ship_game_movie(&game, 0);
    assert(str_stream_serial() == initial_stream + 9);
    ship_psyz_field_boundary(NULL);
    puts("native logos: both complete without restarting at the STR boundary");
    puts("native movies: Skip Intro skips intros, not HITOMI or earned rewards; pause does not stream");
}

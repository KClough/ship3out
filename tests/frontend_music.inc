#include "settings_game.h"

/* The retail shuffle fixture owns the disc tracks, not the player's extra
 * music folders. Keep the actual decoder paths and LBAs from discovery. */
static void frontend_music_disc(ShipMusicPlaylist *playlist)
{
    if (playlist->count <= 13) return;
    unsigned kept = 0;
    for (unsigned i = 0; i < playlist->count; ++i) {
        ShipMusicTrack *track = &playlist->tracks[i];
        if (!track->disc_track) {
            SDL_free(track->path);
            continue;
        }
        assert(track->disc_track == kept + 2);
        track->folder_first = 2;
        if (kept != i) playlist->tracks[kept] = *track;
        ++kept;
    }
    assert(kept == 13);
    playlist->count = kept;
    playlist->retail_order = true;
}

/* Stream extracted music or a disc image through the PAL-owned CD/SPU path. */
static void frontend_music_check(void)
{
    assert(cdda_playing());
    const unsigned random_track = game.music_track;
    const uint32_t random = game.sound_random;
    /* Retail's first draw with seed 0x1234a5a5 and an unused playlist. */
    assert(random_track == 5 && random == 0x98bf7ffau);
    const ShipDiscEntry *random_entry = &game.disc.entries[game.disc.audio_tracks[5]];
    assert(cdda_position() >= random_entry->lba && cdda_position() - random_entry->lba < random_entry->sectors);
    ship_game_music_update(&game);
    assert(game.music_track == random_track && game.sound_random == random);

    game.entry.music_selection = 2;
    ship_game_music_update(&game);
    assert(game.music_track == 2 && game.sound_random == random);
    /* Samples mint per PAL field (~886 frames): one second covers 49 or 50
     * fields, 73-76 sectors after flooring. */
    const uint32_t start = cdda_position();
    assert(start == game.disc.entries[game.disc.audio_tracks[2]].lba);
    ship_psyz_advance_by(44100u * 768u);
    const uint32_t first = cdda_position();
    assert(first - start >= 73 && first - start <= 76);
    uint8_t capture[2048];
    spu_read_ram(0, capture, sizeof capture);
    bool audible = false;
    for (size_t i = 0; i < sizeof capture; ++i) audible |= capture[i] != 0;
    assert(audible);

    ship_game_music_update(&game);
    assert(cdda_position() == first && game.music_track == 2 && game.sound_random == random);
    ship_psyz_advance_by(44100u * 768u);
    assert(cdda_position() - first >= 73 && cdda_position() - first <= 76);
    cdda_stop();
    ship_game_music_update(&game);
    assert(cdda_playing() && cdda_position() == start && game.sound_random == random);

    game.entry.music_selection = 1;
    ship_game_music_update(&game);
    const unsigned next = game.music_track;
    assert(next >= 2 && next <= 14 && next != 2);
    cdda_stop();
    ship_game_music_update(&game);
    assert(cdda_playing() && game.music_track != next);
    /* Compare real stereo PCM across a read-ahead refill, not just playback
     * position or a nonzero SPU capture. */
    assert(cdda_play_track(&game.playlist, 2));
    int16_t pcm[2 * 997];
    for (unsigned i = 0; i < 23; ++i) {
        assert(cdda_take_raw(pcm, 997) == 997);
        bytes(pcm, sizeof pcm);
    }
    printf("native music: fixed playback continuous, %u sectors/second, real CD capture, playlist advances\n",
           first - start);

    char folder[24];
    ship_game_music_label(&game, 2, SHIP_MUSIC_FOLDER, folder, sizeof folder);
    assert(!strcmp(folder, "ORIGINAL"));
    /* The Audio page is shared by the frontend and the in-race pause menu. */
    Racer pad = {0};
    uint8_t analog = 0;
    const ShipMenuInput input = {.racers = &pad, .selected = &pad, .count = 1, .frontend = 1, .analog = &analog};
    const unsigned saved_row = game.port_settings.row;
    game.port_settings.row = 3; /* Music Track */
    for (unsigned paused = 0; paused <= 1; ++paused) {
        game.entry.music_selection = 1;
        pad.pressed_pad_buttons = paused ? 0x400 : 0x800;
        ship_port_settings_input(&game, SHIP_SETTINGS_AUDIO, &input, paused);
        assert(game.entry.music_selection == 2 && game.entry.saved_music_selection == 2);
        pad.pressed_pad_buttons = 0x20;
        ship_port_settings_input(&game, SHIP_SETTINGS_AUDIO, &input, paused);
        assert(game.entry.music_selection == 3);
        pad.pressed_pad_buttons = 0x800;
        ship_port_settings_input(&game, SHIP_SETTINGS_AUDIO, &input, paused);
        assert(game.entry.music_selection == 3);
        pad.pressed_pad_buttons = 0x4000; /* Cross: shuffle within the selected track's folder. */
        ship_port_settings_input(&game, SHIP_SETTINGS_AUDIO, &input, paused);
        char label[32];
        ship_game_music_label(&game, game.entry.music_selection, SHIP_MUSIC_TITLE, label, sizeof label);
        assert(!strcmp(label, "RANDOM IN FOLDER"));
        LinkOriginal saved;
        ship_settings_original_read(&game, &saved);
        ship_game_music_select(&game, 1);
        game.music_folder = 0;
        ship_settings_original_apply(&game, &saved);
        assert(ship_game_music_selected(&game) == 0 && game.music_folder == 2);
        ship_game_music_update(&game);
        assert(cdda_playing() && ship_music_track(&game.playlist, game.music_track)->folder_first == 2);
        pad.pressed_pad_buttons = 8; /* Start: restore global shuffle. */
        ship_port_settings_input(&game, SHIP_SETTINGS_AUDIO, &input, paused);
        assert(game.entry.music_selection == 1 && game.entry.saved_music_selection == 1);
    }
    game.port_settings.row = saved_row;

    /* A native selection above the old memory-card range must make it from
     * host settings all the way to the CD stream without wrapping. */
    const ShipMusicPlaylist retail = game.playlist;
    const unsigned last = 301;
    game.playlist.tracks = SDL_calloc(last - 1, sizeof *game.playlist.tracks);
    assert(game.playlist.tracks);
    game.playlist.count = last - 1;
    game.playlist.retail_order = false;
    game.playlist.tracks[last - 2] = retail.tracks[0];
    LinkOriginal original = {.present = 1u << LINK_ORIGINAL_MUSIC_TRACK};
    link_original_set_music_track(&original, last);
    ship_settings_original_apply(&game, &original);
    ship_game_music_update(&game);
    assert(game.music_track == last && cdda_playing() && cdda_position() == start);
    cdda_stop();
    SDL_free(game.playlist.tracks);
    game.playlist = retail;
    ship_game_music_select(&game, 1);

    if (game.disc.image) return;
    ShipMusicTrack *missing = ship_music_track(&game.playlist, 3);
    missing->unavailable = true;
    game.entry.music_selection = 3;
    ship_game_music_update(&game);
    assert(!cdda_playing());
    game.entry.music_selection = 2;
    ship_game_music_update(&game);
    assert(cdda_playing() && cdda_position() == start);
}

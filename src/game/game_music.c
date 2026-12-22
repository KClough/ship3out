/* Select from the files and disc tracks feeding the native CD-input mix.
 * Game-code notice: src/game/UPSTREAM_NOTICE. */
#include "game_main.h"
#include "cdda.h"
#include "frontend_language.h"
#include <libetc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MUSIC_UNAVAILABLE = 0 };

unsigned ship_game_music_selected(const ShipGame *game)
{
    return game->music_extended ? game->music_extended : game->entry.music_selection;
}

void ship_game_music_select(ShipGame *game, unsigned track)
{
    game->music_extended = track > UINT8_MAX ? track : 0;
    game->entry.music_selection = game->music_extended ? 1 : (uint8_t)track;
}

static unsigned find_track(const ShipMusicPlaylist *playlist, const ShipMusicTrack *old)
{
    if (old) {
        for (unsigned i = 0; i < playlist->count; ++i) {
            const ShipMusicTrack *track = &playlist->tracks[i];
            if (old->path && track->path ? !strcmp(old->path, track->path) :
                !old->path && !track->path && old->disc_track == track->disc_track) return i + 2;
        }
    }
    return 1;
}

void ship_game_music_reload(ShipGame *game, const char *assets)
{
    const char *user = getenv("SHIP3OUT_MUSIC_ASSETS");
    ShipMusicPlaylist list;
    ship_music_playlist_open(&list, &game->disc, game->disc.image && user ? NULL : assets, user, true);
    const unsigned folder = find_track(&list, ship_music_track(&game->playlist, game->music_folder));
    const unsigned old = ship_game_music_selected(game);
    const unsigned selected = !old && folder >= 2 ? 0 :
        find_track(&list, ship_music_track(&game->playlist, old));
    const unsigned playing = find_track(&list, ship_music_track(&game->playlist, game->music_track));
    cdda_stop();
    ship_music_playlist_close(&game->playlist);
    game->playlist = list;
    ship_game_music_select(game, selected);
    game->entry.saved_music_selection = game->entry.music_selection ? game->entry.music_selection : 1;
    game->music_folder = folder >= 2 ? ship_music_track(&game->playlist, folder)->folder_first : 0;
    game->music_track = playing >= 2 ? playing : MUSIC_UNAVAILABLE;
    game->music_mode = selected == 0 ? 1 : 0;
    game->shuffle_remaining = 0;
    game->port_settings.music_scroll_fields = 0;
}

/* Zero selects folder shuffle; one selects global shuffle; tracks start at two. */
bool ship_game_music_choose(ShipGame *game, const ShipMenuInput *input)
{
    const unsigned last = game->playlist.count + 1;
    if (last == 1) return false;
    const unsigned old = ship_game_music_selected(game);
    const unsigned old_folder = game->music_folder;
    const unsigned track = old <= last && (old || ship_music_track(&game->playlist, old_folder)) ? old : 1;
    unsigned next = track;
    const int folder_step = ship_menu_input(input, 10) ? -1 : ship_menu_input(input, 11) ? 1 : 0;
    if (ship_menu_input(input, 6)) {
        next = 1;
    } else if (ship_menu_input(input, 5)) {
        if (track == 0) next = 1;
        else {
            const unsigned anchor = track >= 2 ? track : game->music_track >= 2 ? (unsigned)game->music_track : 2;
            game->music_folder = ship_music_track(&game->playlist, anchor)->folder_first;
            next = 0;
        }
#ifndef SHIP_PSX
    } else if (folder_step) {
        const unsigned target = ship_music_folder_step(&game->playlist, track ? track : old_folder, folder_step);
        if (track) next = target;
        else game->music_folder = target;
#endif
    } else if (ship_menu_input(input, 2)) {
        next = track == 0 ? old_folder : track == 1 ? last : track - 1;
    } else if (ship_menu_input(input, 3)) {
        next = track == 0 ? old_folder : track == last ? 1 : track + 1;
    }
    if (next == old && game->music_folder == old_folder) return false;
    ship_game_music_select(game, next);
    if (game->host) game->host->frontend.presentation_mode = 2;
    game->port_settings.music_scroll_fields = 0;
    return true;
}

static unsigned shuffle_track(ShipGame *game, unsigned folder)
{
    if (!folder && game->playlist.retail_order) {
        game->music.random = game->sound_random;
        unsigned track;
        do {
            track = (unsigned)ship_music_select(&game->music);
        } while (track == game->music_track);
        game->sound_random = game->music.random;
        return track;
    }

    if (game->shuffle_folder != folder) {
        game->shuffle_folder = folder;
        game->shuffle_remaining = 0;
    }
    if (!game->shuffle_remaining) {
        if (game->shuffle_capacity < game->playlist.count) {
            unsigned *order = realloc(game->shuffle_order, game->playlist.count * sizeof *order);
            if (!order) return 0;
            game->shuffle_order = order;
            game->shuffle_capacity = game->playlist.count;
        }
        for (unsigned i = 0; i < game->playlist.count; ++i)
            if (!folder || game->playlist.tracks[i].folder_first == folder)
                game->shuffle_order[game->shuffle_remaining++] = i + 2;
    }
    uint32_t seed = game->sound_random;
    game->sound_random = (seed >> 1) ^ (seed << 3);
    unsigned pick = game->sound_random % game->shuffle_remaining;
    if (game->shuffle_order[pick] == game->music_track && game->shuffle_remaining > 1)
        pick = (pick + 1) % game->shuffle_remaining;
    unsigned track = game->shuffle_order[pick];
    game->shuffle_order[pick] = game->shuffle_order[--game->shuffle_remaining];
    return track;
}

void ship_game_music_update(ShipGame *game)
{
    unsigned mode = ship_game_music_selected(game);
    const ShipMusicTrack *anchor = ship_music_track(&game->playlist, game->music_folder);
    if ((!mode && !anchor) || mode > game->playlist.count + 1) mode = 1;
    if (game->music_mode == mode && game->host->frontend.presentation_mode != 2 &&
        (mode != 0 || game->shuffle_folder == anchor->folder_first) &&
        (cdda_playing() || game->music_track == MUSIC_UNAVAILABLE)) return;

    game->music_mode = mode;
    game->host->frontend.presentation_mode = 0;
    if (mode <= 1) {
        const unsigned folder = mode == 0 ? anchor->folder_first : 0;
        unsigned attempts = game->playlist.count + (game->playlist.retail_order && !folder ? 12 : game->shuffle_remaining);
        if (folder) {
            attempts = game->shuffle_folder == folder ? game->shuffle_remaining : 0;
            for (unsigned i = folder; i <= game->playlist.count + 1 &&
                 ship_music_track(&game->playlist, i)->folder_first == folder; ++i) ++attempts;
        }
        while (attempts--) {
            const unsigned track = shuffle_track(game, folder);
            if (!track) break;
            if (cdda_play_track(&game->playlist, track)) {
                game->music_track = track;
                return;
            }
        }
        const ShipMusicTrack *playing = ship_music_track(&game->playlist, game->music_track);
        if (playing && (!folder || playing->folder_first == folder) &&
            cdda_play_track(&game->playlist, (unsigned)game->music_track)) return;
    } else if (cdda_play_track(&game->playlist, mode)) {
        game->music_track = mode;
        return;
    }
    cdda_stop();
    game->music_track = MUSIC_UNAVAILABLE;
}

static void music_label(const ShipGame *game, unsigned track, ShipMusicLabel kind, char *text, size_t size,
                        bool uppercase)
{
    ShipMusicTrack *entry = ship_music_track(&game->playlist, track);
    const bool folder_random = !track && ship_music_track(&game->playlist, game->music_folder);
    if (folder_random && kind == SHIP_MUSIC_FOLDER)
        entry = ship_music_track(&game->playlist, game->music_folder);
    const char *label = "";
    const char *end = NULL;
    const bool artist = kind == SHIP_MUSIC_ARTIST;
#ifdef SHIP_PSX
    const bool cyrillic = true;
#else
    const bool cyrillic = game->host && game->host->fonts.cyrillic;
#endif
    if (kind == SHIP_MUSIC_FOLDER) {
        if (entry && entry->path) {
            end = strrchr(entry->relative, '/');
            label = end;
            while (label > entry->relative && label[-1] != '/') --label;
        } else if (entry) {
            snprintf(text, size, "%s", FRONTEND_TEXT(game, ORIGINAL));
            return;
        }
#ifndef SHIP_PSX
    } else if (entry && entry->path) {
        const ShipMusicTags *tags = ship_music_track_labels(entry);
        label = artist ? tags->artist : tags->title;
#endif
    } else if (!game->playlist.count) {
        snprintf(text, size, "%s", artist ? "" : FRONTEND_TEXT(game, NO_TRACKS));
        return;
    } else if (track <= 1) {
        snprintf(text, size, "%s", artist ? "" : folder_random ? FRONTEND_TEXT(game, RANDOM_FOLDER) :
                                                                  FRONTEND_TEXT(game, RANDOM_GLOBAL));
        return;
    } else if (!entry || entry->disc_track <= 15) {
        const uint32_t table = artist ? 0x80175c64 : 0x80175bec;
        label = ship_executable_string(&game->executable,
            ship_executable_word(&game->executable, table + (entry ? entry->disc_track - 1 : 0) * 4));
    } else if (!artist) {
        snprintf(text, size, "%s %02u", FRONTEND_TEXT(game, TRACK), entry->disc_track);
        return;
    }
    /* One atlas byte per supported character. Parentheses take brackets. */
    size_t n = 0;
    for (; label != end && *label && n + 1 < size; ++label) {
        unsigned char c = (unsigned char)*label;
        if ((c & 0xc0) == 0x80) continue;
        if (c >= 0xd0 && c <= 0xd1 && cyrillic) {
            uint8_t letter = ship_russian_pair(c, (uint8_t)label[1], uppercase);
            if (letter) {
                text[n++] = (char)letter;
                ++label;
                continue;
            }
        }
        if (uppercase && c >= 'a' && c <= 'z') c -= 'a' - 'A';
        if (c == '(') c = '[';
        else if (c == ')') c = ']';
        else if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                   (c >= '0' && c <= '9') || strchr(" :./+-%[]_=?", c))) c = '_';
        text[n++] = (char)c;
    }
    text[n] = '\0';
}

void ship_game_music_label(const ShipGame *game, unsigned track, ShipMusicLabel kind, char *text, size_t size)
{
    music_label(game, track, kind, text, size, true);
}

void ship_game_music_song(const ShipGame *game, unsigned track, char *text, size_t size, bool uppercase)
{
    music_label(game, track, SHIP_MUSIC_ARTIST, text, size / 2, uppercase);
    size_t used = strlen(text);
    if (used) {
        memcpy(text + used, " - ", 3);
        used += 3;
    }
    music_label(game, track, SHIP_MUSIC_TITLE, text + used, size - used, uppercase);
    if (used && !text[used]) text[used - 3] = '\0';
}

void ship_game_music_fade(ShipGame *game)
{
    for (unsigned i = 0; i < 4; ++i) {
        ship_sound_scale(&game->sound, (uint8_t)((3 - i) * 64));
        VSync(0);
    }
    cdda_stop();
    VSync(4);
    VSync(4);
    ship_sound_scale(&game->sound, 255);
}

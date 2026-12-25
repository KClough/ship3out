/* Direct race entry, with the same progression and roster setup as a menu pick. */
#include "race_entry.h"
#include "game_state.h"
#include "race_selection.h"
#include "settings_game.h"
#include <string.h>

void ship_race_demo_capture(const ShipGame *game, LinkRaceSetup *setup)
{
    *setup = (LinkRaceSetup){0};
    if (game->frontend_result) return; /* attract demo */
    switch (race_phase) {
    case 0: setup->mode = LINK_RACE_SINGLE; break;
    case 1: setup->mode = LINK_RACE_TRIAL; break;
    case 6: setup->mode = LINK_RACE_TOURNAMENT; break;
    case 8: setup->mode = LINK_RACE_CHALLENGE; break;
    default: return;
    }
    setup->league = (uint8_t)game->entry.track_group;
    setup->team[0] = game->entry.ship_class_pool[0];
    setup->team[1] = race_split_screen ? game->entry.ship_class_pool[1] : LINK_RACE_NO_TEAM;
    setup->grid_seed = cosmetic_random;
    if (setup->mode == LINK_RACE_TOURNAMENT) {
        setup->team[0] = game->league[0xa8];
        if (race_split_screen) setup->team[1] = game->league[0xa9];
        setup->round = game->race.round;
    }
    if (setup->mode == LINK_RACE_CHALLENGE) {
        setup->challenge_kind = game->challenge.kind;
        setup->challenge_slot = game->challenge.slot;
    }
}

void ship_race_demo_prepare(ShipGame *game, LinkRaceSetup *take, const LinkRaceSetup *use, bool capture)
{
    if (use) {
        game->random_master = use->master_seed;
        game->random_pickup = (int32_t)use->pickup_seed;
        game->random_query = (int32_t)use->query_seed;
        cosmetic_random = use->effects_seed;
    } else {
        take->master_seed = game->random_master;
        take->pickup_seed = (uint32_t)game->random_pickup;
        take->query_seed = (uint32_t)game->random_query;
        take->effects_seed = cosmetic_random;
        if (!capture || !take->mode) return;
    }
    /* Independently playable attempts cannot inherit the previous track's pulses. */
    ShipGameRace *race = &game->race;
    for (int32_t i = 0; i < race->section_marker_count; ++i)
        game->assets.markers[i].angle = 0;
    memset(race->pad_phases, 0, sizeof race->pad_phases);
    race->glow_level = (int32_t)ship_executable_word(&game->executable, 0x80175ec0);
    race->glow_step = (int32_t)ship_executable_word(&game->executable, 0x80175ec4);
}

void ship_race_demo_line(const ShipGame *game, LinkRaceSetup *setup)
{
    const ShipTrial *trial = &game->session.trial;
    setup->speed = game->entry.speed_class;
    setup->track = game->entry.track_id;
    setup->entrants = game->entry.entrant_count;
    if (setup->mode == LINK_RACE_CHALLENGE) setup->team[0] = game->challenge.player_ship;
    setup->page = game->host->presentation.page;
    setup->rules = (race_cheat_flags.boosted_handling ? LINK_RACE_BOOSTED : 0) |
                   (race_cheat_flags.mirror_and_craft_cheats[1] ? LINK_RACE_STRONG_PADS : 0) |
                   (race_cheat_flags.unlimited_pickups ? LINK_RACE_REDRAW : 0) |
                   (race_roster_ready ? LINK_RACE_MARKERS : 0) |
                   (trial->loaded && trial->detached ? LINK_RACE_DETACHED_GHOST : 0);
    setup->ghost_bytes = trial->loaded && setup->mode == LINK_RACE_TRIAL
        ? (uint32_t)(LINK_TRIAL_IMAGE_BYTES + trial->pose_count * sizeof *trial->poses) : 0;
    ship_settings_original_read(game, &setup->original);
}

void ship_race_demo_select(ShipGame *game, const LinkRaceSetup *setup)
{
    RosterEntry *entry = &game->entry;
    entry->track_id = (uint8_t)setup->track;
    entry->speed_class = (uint8_t)setup->speed;
    entry->track_group = (int8_t)setup->league;
    entry->entrant_count = (uint8_t)setup->entrants;
    entry->ship_class_pool[0] = (uint8_t)setup->team[0];
    entry->ship_class_pool[1] = setup->team[1] != LINK_RACE_NO_TEAM ? (uint8_t)setup->team[1] : 1;
    const int phases[] = {[LINK_RACE_SINGLE] = 0, [LINK_RACE_TRIAL] = 1,
                         [LINK_RACE_TOURNAMENT] = 6, [LINK_RACE_CHALLENGE] = 8};
    race_phase = phases[setup->mode];
    race_split_screen = setup->team[1] == LINK_RACE_NO_TEAM ? 0 : entry->split_vertical ? 2 : 1;
    racer_class_index = ship_race_projection_class(&game->port_settings.values, race_split_screen, entry->widescreen);
    race_primary_racer_index = ship_racer_primary(race_link_mode, race_link_enabled);
    race_secondary_racer_index = ship_racer_secondary(race_split_screen, race_link_enabled, race_link_mode);
    race_roster_ready = (setup->rules & LINK_RACE_MARKERS) != 0;
    race_cheat_flags.boosted_handling = (setup->rules & LINK_RACE_BOOSTED) != 0;
    race_cheat_flags.mirror_and_craft_cheats[1] = (setup->rules & LINK_RACE_STRONG_PADS) != 0;
    race_cheat_flags.unlimited_pickups = (setup->rules & LINK_RACE_REDRAW) != 0;
    game->challenge.kind = (uint8_t)setup->challenge_kind;
    game->challenge.slot = (uint8_t)setup->challenge_slot;
    game->session.quit = 1; /* the normal race transition, not the attract path */
    memcpy(game->session.player_names[race_primary_racer_index], entry->local_p1_name, 9);
    if (race_split_screen)
        memcpy(game->session.player_names[race_secondary_racer_index], entry->local_p2_name, 9);
}

void ship_race_demo_progress(ShipGame *game, const LinkRaceSetup *setup)
{
    cosmetic_random = setup->grid_seed;
    if (setup->mode != LINK_RACE_TOURNAMENT) return;
    const uint8_t *range = ship_executable_at(&game->executable, 0x80175ca0 + setup->speed * 3, 2);
    game->league[0xa5] = range[0];
    game->league[0xa6] = range[1];
    game->league[0xa7] = (uint8_t)(setup->track - 1);
    game->league[0xa8] = game->entry.ship_class_pool[0];
    game->league[0xa9] = game->entry.ship_class_pool[1];
    game->race.round = (uint8_t)setup->round;
}

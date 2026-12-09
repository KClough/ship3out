/* Retail 800fcc1c, 800fd484, 800ce1c8 and 800c3f58.
 * Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "frontend_race.h"
#include "asset.h"
#include "effects.h"
#include "progression.h"
#include "race_selection.h"
#include "ship_abort.h"
#include "wipe/config.h"

int32_t ship_race_projection_class(const LinkSettings *settings, int32_t split, bool retail_wide)
{
    const bool wide = settings ? link_race_widescreen(settings, retail_wide) : retail_wide;
    if (split == 1)
        return wide && settings && link_video_v3(settings->input_devices) ? SHIP_RACER_CLASS_WIDE_HORIZONTAL : 6;
    return split == 2 ? (wide ? 11 : 8) : (wide ? 3 : 0);
}

void ship_race_entrants(ShipRaceSetup *s, int32_t first, int32_t second, RosterEntry *entry)
{
    int32_t classes[4], counts[8] = {0}, flags[8];
    int32_t count = entry->entrant_count, ship = 0;
    if ((uint32_t)first >= 8 || (s->split && (uint32_t)second >= 8) ||
        (uint32_t)s->primary >= 15 || (s->split && (uint32_t)s->secondary >= 15)) abort();
    if (!s->split && s->phase == 1) {
        if ((uint32_t)s->selected >= 15 || count > 2) abort();
        for (unsigned i = 0; i < 15; ++i) s->ships[i].flags_ec = 0x8000;
        s->classes[0] = s->classes[1] = (uint8_t)first;
        s->entrants[0] = (uint8_t)s->primary;
        s->entrants[1] = (uint8_t)s->selected;
        s->ships[s->primary].flags_ec = s->ships[s->selected].flags_ec = 0x40;
        for (unsigned i = 0; i < 4; ++i) classes[i] = first;
    } else {
        if (count < (s->split ? 2 : 1) || count > (s->split ? 8 : 12)) abort();
        for (unsigned i = 0; i < 15; ++i) {
            s->ships[i].flags_ec = 0x8000;
            if (ship == s->primary) ++ship;
            if (s->split && ship == s->secondary) ++ship;
            s->entrants[i] = (uint8_t)ship++;
        }
        classes[0] = first;
        unsigned filled = 1;
        if (s->split && first != second) classes[filled++] = second;
        for (unsigned k = filled; k < 4; ++k) {
            bool retry;
            do {
                retry = false;
                classes[k] = ship_effect_random(s->random) & 7;
                for (unsigned i = 0; i < k; ++i) if (classes[i] == classes[k]) retry = true;
            } while (retry);
        }
        if (!s->split) {
            s->entrants[count - 1] = (uint8_t)s->primary;
            s->classes[count - 1] = (uint8_t)first;
            s->ships[s->primary].flags_ec = 0x40;
            for (unsigned i = 0; i < 8; ++i) flags[i] = 0x40;
            ++counts[first];
            for (int32_t i = 0; i < count - 1; ++i) {
                unsigned cls;
                do { cls = classes[ship_effect_random(s->random) & 3]; s->classes[i] = (uint8_t)cls; }
                while (counts[cls] >= 3);
                s->ships[s->entrants[i]].flags_ec = flags[cls];
                flags[cls] = flags[cls] == 0x40 ? 0x20 : 0x10;
                ++counts[cls];
            }
        } else {
            ++counts[first]; ++counts[second];
            for (int32_t i = 0; i < count - 2; ++i) {
                unsigned cls;
                do { cls = classes[ship_effect_random(s->random) & 3]; s->classes[i] = (uint8_t)cls; }
                while (counts[cls] >= 2);
                s->ships[s->entrants[i]].flags_ec = counts[cls] ? 0x20 : 0x40;
                ++counts[cls];
            }
            s->entrants[count - 2] = (uint8_t)s->primary;
            s->entrants[count - 1] = (uint8_t)s->secondary;
            s->classes[count - 2] = (uint8_t)first;
            s->classes[count - 1] = (uint8_t)second;
            s->ships[s->primary].flags_ec = s->ships[s->secondary].flags_ec = 0x40;
        }
    }
    for (unsigned i = 0; i < 4; ++i) entry->ship_class_pool[i] = (uint8_t)classes[i];
    for (int32_t i = 0; i < count; ++i) s->ships[s->entrants[i]].cls = s->classes[i];
}

void ship_race_configure(ShipRaceSetup *s, RosterEntry *entry)
{
    *s->recording_mode = 1;
    *s->result_mode = s->mirrored ? 0 : 1;
    bool copy = false;
    switch (s->phase) {
    case 7:
        *s->result_mode = 3;
        if (s->link_status == 2) {
            entry->track_id = s->race[0x1f]; entry->speed_class = s->race[0x20];
            ship_race_entrants(s, s->race[0x21], s->race[0x22], entry);
        } else { copy = true; *s->roster_ready = 1; }
        break;
    case 6:
        if (s->link_status == 2) {
            entry->track_id = s->championship[0xa7] + 1;
            ship_race_entrants(s, s->championship[0xa8], s->championship[0xa9], entry);
        } else { entry->track_id = s->remote_track + 1; copy = true; }
        break;
    case 8: {
        if ((uint8_t)entry->track_group >= 2 || s->challenge->kind >= 4 || s->challenge->slot >= 8) abort();
        const ChallengeSettings *r = &s->settings[(uint8_t)entry->track_group][s->challenge->kind][s->challenge->slot];
        ChallengeResult *c = s->challenge;
        c->speed_class = r->speed_class; c->track = r->track; c->player_ship = r->player_ship;
        c->laps = r->laps; c->count = r->count;
        for (unsigned i = 0; i < 3; ++i) c->score[i] = r->score[i];
        for (unsigned i = 0; i < 3; ++i) c->place[i] = r->place[i];
        for (unsigned i = 0; i < 3; ++i) c->time[i] = (uint16_t)(r->time[i] * 100);
        entry->track_id = (uint8_t)(c->track + (entry->track_group == 0 ? 14 : 0));
        entry->speed_class = c->speed_class; *s->result_mode = c->laps;
        entry->ship_class_pool[0] = c->player_ship; entry->entrant_count = c->count;
        s->link_status = 2;
        ship_race_entrants(s, entry->ship_class_pool[0], entry->ship_class_pool[1], entry);
        break;
    }
    case 1:
        entry->entrant_count = 2;
        ship_race_entrants(s, entry->ship_class_pool[0], entry->ship_class_pool[1], entry);
        break;
    case 2: copy = true; break;
    default:
        if (s->link_status != 2) copy = true;
        else {
            if (s->split && entry->entrant_count >= 9) entry->entrant_count = 8;
            ship_race_entrants(s, entry->ship_class_pool[0], entry->ship_class_pool[1], entry);
        }
        break;
    }
    if (copy) {
        if (entry->entrant_count > 15) abort();
        for (unsigned i = 0; i < entry->entrant_count; ++i) {
            if (s->entrants[i] >= 15) abort();
            s->ships[s->entrants[i]].cls = s->classes[i];
        }
    }
    *s->speed_flag = (uint32_t)(entry->track_id - 13) < 2;
    for (unsigned i = 0; i < 4; ++i) s->limits[i] = *s->speed_flag ? 5 : (int8_t)(i + 2);
    *s->pickup_level = *s->speed_flag ? (int8_t)entry->speed_class + 3 : 1;
}

void ship_frontend_challenge_start(ShipRaceSetup *race, RosterEntry *entry,
                                    const ShipFrontendMenuPage *pages,
                                    const ShipFrontendSelection *selection)
{
    race->phase = 8;
    /* Retail reads only the low byte of the selected slot halfword. */
    race->challenge->slot = (uint8_t)pages[9].selected;
    switch (pages[8].selected) {
    case 1: race->challenge->kind = 2; break;
    case 2: race->challenge->kind = 1; break;
    case 3: race->challenge->kind = 3; break;
    default: race->challenge->kind = 0; break;
    }
    entry->track_group = (int8_t)ship_frontend_mode(selection);
    ship_race_configure(race, entry);
}

/* 800c05b0/800c066c read the live link status, which 800c3f58 may change. */
static ShipFrontendSelection race_start_selection(const ShipFrontendRaceStart *s)
{
    const ShipFrontendMenuPage *p = s->pages;
    return (ShipFrontendSelection){
        .screen = p[3].selected, .option = p[39].selected, .link_option = p[40].selected,
        .speed = p[43].selected, .track = p[5].selected, .challenge_track = p[32].selected,
        .link_status = *s->link_status,
    };
}

static int32_t race_start_mode(const ShipFrontendRaceStart *s)
{
    const ShipFrontendSelection selection = race_start_selection(s);
    return ship_frontend_mode(&selection);
}

/* The championship tail shared by menu modes 3 and 6/2. */
static void race_start_league(const ShipFrontendRaceStart *s, RosterEntry *entry)
{
    const ShipFrontendMenuPage *p = s->pages;
    const unsigned course = (uint16_t)p[4].selected < 4 ? (unsigned)p[4].selected : 0;
    s->league[0xa5] = s->class_ranges[course * 3];
    s->league[0xa6] = s->class_ranges[course * 3 + 1];
    s->league[0xa8] = (uint8_t)ship_challenge_track_order(p[6].selected);
    s->league[0xa9] = (uint8_t)ship_challenge_track_order(p[7].selected);
    entry->entrant_count = 8;
}

void ship_frontend_race_start(const ShipFrontendRaceStart *s, RosterEntry *entry)
{
    const ShipFrontendMenuPage *p = s->pages;
    s->tracks[race_start_mode(s)] = (uint8_t)p[5].selected;
    s->tracks[3] = (uint8_t)p[6].selected;
    ship_asset_put16(s->font_selection, p[3].selected == 6);
    entry->entrant_count = entry->configured_grid_size;
    *s->roster_ready = 0;
    switch (p[3].selected) {
    case 1:
        *s->link_status = 2;
        *s->phase = 1;
        break;
    case 2:
        *s->link_status = 2;
        *s->phase = 8;
        s->challenge->slot = (uint8_t)p[9].selected;
        switch (p[8].selected) {
        case 1: s->challenge->kind = 2; break;
        case 2: *s->roster_ready = 1; s->challenge->kind = 1; break;
        case 3: *s->roster_ready = 1; s->challenge->kind = 3; break;
        default: s->challenge->kind = 0; break;
        }
        break;
    case 3:
        *s->link_status = 2;
        *s->phase = 6;
        race_start_league(s, entry);
        break;
    case 6:
        switch (p[39].selected) {
        case 1: {
            *s->roster_ready = 1;
            *s->phase = 7;
            const uint8_t value = (uint8_t)p[26].items[0].value;
            s->tallies[0x1e] = value;
            *s->font_value = value;
            s->tallies[0x1f] = (uint8_t)(ship_challenge_track(p[5].selected, race_start_mode(s)) + 1);
            s->tallies[0x20] = (uint8_t)p[4].selected;
            s->tallies[0x21] = (uint8_t)ship_challenge_track_order(p[6].selected);
            s->tallies[0x22] = (uint8_t)ship_challenge_track_order(p[7].selected);
            s->tallies[0x23] = entry->configured_grid_size == 1 ? 4 : entry->configured_grid_size;
            break;
        }
        case 2:
            *s->link_status = 2;
            *s->phase = 6;
            race_start_league(s, entry);
            break;
        case 0: case 3:
            *s->phase = 0;
            break;
        default: /* Retail leaves the phase unchanged. */
            break;
        }
        break;
    default:
        *s->phase = 0;
        break;
    }
    entry->speed_class = (uint8_t)p[4].selected;
    entry->track_group = (int8_t)race_start_mode(s);
    const ShipFrontendSelection selection = race_start_selection(s);
    entry->track_id = (uint8_t)ship_frontend_track(&selection);
    *s->primary = ship_racer_primary(*s->link_status, s->link);
    entry->ship_class_pool[0] = (uint8_t)ship_challenge_track_order(p[6].selected);
    entry->ship_class_pool[1] = (uint8_t)ship_challenge_track_order(p[7].selected);
    entry->ship_class_pool[2] = 2;
    entry->ship_class_pool[3] = 3;
    if (p[3].selected != 6) {
        *s->split = 0;
    } else {
        if (entry->entrant_count < 2) entry->entrant_count = 2;
        if (entry->entrant_count >= 9) entry->entrant_count = 8;
        *s->split = entry->split_vertical == 0 ? 1 : 2;
    }
    *s->class_index = ship_race_projection_class(s->settings, *s->split, entry->widescreen);
    *s->primary = ship_racer_primary(*s->link_status, s->link);
    *s->secondary = ship_racer_secondary(*s->split, s->link, *s->link_status);
}

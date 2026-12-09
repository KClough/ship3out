/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "race_rules.h"
#include "race_selection.h"

extern const uint16_t challenge_time_limits[4][2];

void ship_challenge_start(const ShipChallengeStart *in)
{
    const uint8_t cls = in->challenge_class;
    if (cls > 3) abort(); /* retail reads past challenge_time_limits */
    for (unsigned k = 0; k < 15; ++k) {
        in->racers[k].checkpoint_time_remaining = (int16_t)challenge_time_limits[cls][0];
        for (unsigned i = 0; i < 3; ++i) in->racers[k].checkpoint_bonus_last_laps[i] = 0;
    }
    for (unsigned i = 0; i < 3; ++i) {
        const FaceSlot *bonus = &in->bonuses[cls][i];
        if (bonus->face != in->origin_route) continue;
        for (unsigned k = 0; k < 15; ++k) {
            Racer *racer = &in->racers[k];
            racer->checkpoint_time_remaining = (int16_t)((uint32_t)(uint16_t)racer->checkpoint_time_remaining + (uint32_t)bonus->count * 100u);
            racer->checkpoint_bonus_last_laps[i] = 1;
        }
    }
    /* Retail also scans start's faces for flag 1 and discards the result. */
    const Section *section = in->start->prev;
    bool alternate = ship_track_alternate(in->track);
    const uint8_t count = in->phase == 1 ? 1 : in->entrants;
    for (unsigned i = 0; i < count; ++i) {
        TrackFace *face = &in->circuit->faces[section->face];
        while (!(face->flags & 1)) ++face;
        if (alternate) ++face;
        face->texture_index = 2;
        alternate = !alternate;
        if (!ship_track_alternate(in->track) || !alternate) section = section->prev;
        section = section->prev;
    }
}

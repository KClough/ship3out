/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "progression.h"
#include <stddef.h>
#include "ship_abort.h"
extern const int32_t challenge_track_order_one[8];
static uint8_t flat(const PlayerProfile *profile, int64_t at)
{
    if (at < 0 || at >= (int64_t)sizeof *profile)
        abort();
    return ((const uint8_t *)profile)[at];
}
static int32_t track_of(int32_t slot, int32_t class_id)
{
    if (class_id == 1 && (slot < 0 || slot > 7))
        abort();
    return ship_challenge_track(slot, class_id);
}
int32_t ship_next_course(const PlayerProfile *profile, const RosterEntry *setup, int32_t advance, ShipCourseMenu *menu)
{
    const int32_t mode = (int8_t)setup->speed_class, class_id = setup->track_group, id = setup->track_id - 1;
    menu->page = 8;
    menu->mode = (int16_t)mode;
    if (id < 0)
        abort();
    int32_t start_class;
    const int32_t first = ship_challenge_class(id, &start_class);
    const int32_t start = ship_challenge_class(ship_progression_track(first, start_class, challenge_track_order_one),
                                               &start_class);
    const int32_t craft = ship_challenge_craft_order(setup->ship_class_pool[0]);
    menu->craft = (int16_t)craft;
    const int64_t tracks = offsetof(PlayerProfile, unlocks.rows[0].tracks), groups = offsetof(PlayerProfile, unlocks.rows[0].groups),
                  awards = offsetof(PlayerProfile, race_awards);
    int32_t i = advance;
    for (; i < 9; ++i) {
        const int32_t slot = (int32_t)((uint32_t)start + (uint32_t)i) % 8;
        menu->slot = (int16_t)slot;
        if (flat(profile, tracks + track_of(slot, class_id) + mode * (int64_t)sizeof(UnlockRow)) != 1)
            continue;
        int32_t awarded = 0;
        if (flat(profile, groups + menu->craft + class_id * 8 + mode * (int64_t)sizeof(UnlockRow)) != 0)
            awarded = flat(profile, awards + ship_challenge_track_order(menu->craft) + mode * 8 +
                                        (int64_t)track_of(menu->slot, class_id) * 32) == 3;
        if (awarded && advance == 0) {
            if (i == 8)
                return 0;
            continue;
        }
        break;
    }
    /* Retail compares and restores the mode and craft stored above, which always match. */
    return i != 0;
}

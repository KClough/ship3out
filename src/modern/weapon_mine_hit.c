/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "sound_game.h"
#include <stdbool.h>
#include "ship_abort.h"

void ship_weapon_mine_hit(ShipSoundState *sound, const ShipSoundSpatial *spatial,
                          CallbackRecord *weapon, CallbackRecord others[30], SceneNodeEntry entries[92],
                          const ViewCamera *first, const ViewCamera *second)
{
    for (unsigned i = 0; i < 30; ++i) {
        CallbackRecord *mine = &others[i];
        if (mine->kind != 6 || mine->active <= 0) {
            continue;
        }
        const VECTOR offset = {
            (int32_t)((uint32_t)mine->x - (uint32_t)weapon->x) >> 2,
            (int32_t)((uint32_t)mine->y - (uint32_t)weapon->y) >> 2,
            (int32_t)((uint32_t)mine->z - (uint32_t)weapon->z) >> 2, 0};
        const bool far = ship_sound_distance(offset) >= 120;
        if (far)
            continue;
        if (mine->scene_slot < 0 || mine->scene_slot >= 92 || weapon->scene_slot < 0 || weapon->scene_slot >= 92)
            abort(); /* past the 92 scene entries */
        mine->active = 0;
        entries[mine->scene_slot].reserved = 0;
        weapon->active = -2;
        entries[weapon->scene_slot].reserved = 0;
        const VECTOR position = {weapon->x, weapon->y, weapon->z, weapon->pos_pad};
        ship_sound_position_play(sound, spatial, 4, 0, position, first, 8160);
        if (second)
            ship_sound_position_play(sound, spatial, 4, 0, position, second, 8160);
        return;
    }
}

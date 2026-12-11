/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "record_models.h"
#include "weapon_dispatch.h"
#include "effects.h"
#include "model_instances.h"
#include "transform_ops.h"
#include <stdbool.h>
#include "ship_abort.h"

void ship_racer_clone_stamp_draw(CallbackRecord *record, const ShipWeapons *weapons)
{
    if (record->scene_slot < 0 || record->scene_slot > 91 || record->ship_index > 14)
        abort(); /* past the 92 scene entries or the 15 ships */
    const Ship *ship = &weapons->ships[record->ship_index];
    ObjectHeader *node = weapons->entries[record->scene_slot].node;
    TransformObject *transform = node->transform;
    ship_view_position((ViewObject *)transform, record->x, record->y, record->z);
    ship_effect_rotation((MATRIX *)transform, (ViewObject *)transform, ship->angle[0],
                         ship->angle[1], ship->angle[2]);
    const bool timed = weapons->timers5[record->ship_index] != 0;
    const int16_t flash = (int16_t)weapons->timers11[record->ship_index];
    const bool stamped =
        !(timed && (weapons->control & 4)) &&
        ship_model_texture_stamp(&node->list, flash,
                                 weapons->control, weapons->stamp_base, weapons->textures,
                                 weapons->texture_count) != 0;
    const bool own_view = (ship->flags & 4) && record->ship_index == weapons->viewed_ship;
    if (stamped && !own_view) {
        ShipModelLater later = {0};
        if (ship_scene_on && weapons->step.count > 1 && !flash && !timed) {
            const uint32_t clock = weapons->control;
            const unsigned index = weapons->stamp_base + ((clock / 6 + 1) & 15);
            const QuadTextureResource *next = index < weapons->texture_count ? weapons->textures[index] : NULL;
            if (next) {
                /* The stamp selects a frame every six clock units. Detached
                 * PAL advances by four, so the holds alternate 2 and 1 updates. */
                const unsigned offset = clock % 6;
                later.done = offset / 4;
                later.total = later.done + (9 - offset) / 4;
                later.stamp_tpage = GetTPage(next->header.component_0_or_depth, 1, next->pixel_x, next->pixel_y);
                later.stamp_clut = next->header.component_2_or_clut;
            }
        }
        ship_weapon_scene_shell(record, ship, node, SCENE_SHIP_EFFECT_REFLECTOR, later.total ? &later : NULL);
        ship_model_queue_push(weapons->game, weapons->queue, node, 0, 0,
            ship_scene_native ? SCENE_OWNER_SHIP_EFFECT + record->ship_index*2 + SCENE_SHIP_EFFECT_REFLECTOR : 0);
    }
}

/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "record_models.h"
#include "weapon_dispatch.h"
#include "animation_assets.h"
#include "effects.h"
#include "transform_ops.h"
#include "ship_abort.h"

/* PAL 2X-8X, not retail (to be validated): the shield shell's state at the
 * next update, for R to ramp its colour and fade each texture frame into the
 * next across the frame's hold. Per update the clock advances by twice the
 * speed scale (race_timing.c) and the status timer drops by 4, floored at 0
 * (pickup5_status.c). */
static const ShipModelLater *shell_later(const VariableRecordList *list, const ShipWeapons *weapons,
                                         unsigned ship, bool visible)
{
    static ShipModelScratch next_scratch, fade_scratch;
    static ShipModelLater later;
    static struct { int16_t selector; int32_t start; } frames[15]; /* selector + 1; 0: none yet */
    const int32_t step = 2 * weapons->speed_scale, clock = (int32_t)weapons->control;
    const int32_t timer = (int16_t)weapons->timers5[ship];
    if (step <= 0) return NULL;
    const int16_t now = ship_material_selector(timer, clock);
    if (frames[ship].selector != now + 1 || clock < frames[ship].start) {
        frames[ship].selector = (int16_t)(now + 1);
        frames[ship].start = clock;
    }
    if (!visible) return NULL;
    const int32_t done = (clock - frames[ship].start) / step;
    int32_t ahead = 0, value = timer, fade_value = 0;
    for (int32_t k = 1; k <= 64 && !ahead; k++) {
        value = value > 4 ? value - 4 : 0;
        if (k == 1) fade_value = value;
        if (ship_material_selector(value, clock + k * step) != now) ahead = k, fade_value = value;
    }
    later = (ShipModelLater){ 0 };
    VariableRecordList next = ship_model_records_scratch(list, &next_scratch);
    ship_material_animate(&next, timer > 4 ? timer - 4 : 0, clock + step, weapons->animate_base,
                          weapons->textures, weapons->texture_count);
    later.records = next_scratch.bytes;
    if (ahead && done + ahead <= 255) {
        VariableRecordList fade = ship_model_records_scratch(list, &fade_scratch);
        ship_material_animate(&fade, fade_value, clock + ahead * step, weapons->animate_base,
                              weapons->textures, weapons->texture_count);
        later.fade = fade_scratch.bytes;
        later.done = (uint8_t)done;
        later.total = (uint8_t)(done + ahead);
    }
    return &later;
}

void ship_racer_clone_animate_draw(CallbackRecord *record, const ShipWeapons *weapons)
{
    if (record->scene_slot < 0 || record->scene_slot > 91 || record->ship_index > 14)
        abort(); /* past the 92 scene entries or the 15 ships */
    const Ship *ship = &weapons->ships[record->ship_index];
    ObjectHeader *node = weapons->entries[record->scene_slot].node;
    TransformObject *transform = node->transform;
    ship_view_position((ViewObject *)transform, record->x, record->y, record->z);
    ship_effect_rotation((MATRIX *)transform, (ViewObject *)transform, ship->angle[0],
                         ship->angle[1], ship->angle[2]);
    ship_material_animate(&node->list, (int16_t)weapons->timers5[record->ship_index],
                          (int32_t)weapons->control, weapons->animate_base, weapons->textures,
                          weapons->texture_count);
    const bool visible = (ship->flags & 4) == 0 || record->ship_index != weapons->viewed_ship;
    const ShipModelLater *later = ship_scene_on ?
        shell_later(&node->list, weapons, (unsigned)record->ship_index, visible) : NULL;
    if (visible) {
        ship_weapon_scene_shell(record, ship, node, SCENE_SHIP_EFFECT_SHIELD, later);
        ship_model_queue_push(weapons->game, weapons->queue, node, 0, 0,
            ship_scene_native ? SCENE_OWNER_SHIP_EFFECT + record->ship_index*2 + SCENE_SHIP_EFFECT_SHIELD : 0);
    }
}

/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "weapon_dispatch.h"
#include "animation_assets.h"
#include "game_renderer_internal.h"
#include "model_instances.h"

const CallbackRecord *ship_weapon_notify_next(const ShipWeapons *weapons, unsigned *next)
{
    while (*next < 30) {
        CallbackRecord *record = &weapons->records[(*next)++];
        if (record->active <= 0 || !record->notify) continue;
        weapons->output->kind = SHIP_WEAPON_NONE;
        record->notify(record, weapons);
        return record;
    }
    return NULL;
}

/* Status shells are drawn on the owner, not on the last callback position.
 * Keep their classic model queue intact; only the R scene uses this pose. */
static inline void ship_weapon_scene_shell(const CallbackRecord *record, const Ship *ship,
                                           const ObjectHeader *node, unsigned layer,
                                           const ShipModelLater *later)
{
    if (!ship_scene_on) return;
    SceneInstance instance = { .owner = SCENE_OWNER_SHIP_EFFECT + record->ship_index * 2 + layer,
        .mode = SCENE_MODEL_ORIENTED, .translation = {ship->pos.vx, ship->pos.vy, ship->pos.vz} };
    const MATRIX *pose = (const MATRIX *)node->transform;
    for (unsigned k = 0; k < 9; k++) instance.rotation[k] = pose->m[k / 3][k % 3];
    ship_game_model_detail(&node->list, &instance, NULL, later);
}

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

static void emit_missile(const ShipWeaponView *view, const ShipWeapons *weapons,
                         const CallbackRecord *record, ObjectHeader *node, unsigned drag)
{
    const TransformObject *transform = node->transform;
    const uint32_t owner = ship_weapon_scene_owner(weapons, record);
    if (ship_scene_on && !ship_scene_classic && owner) {
        SceneInstance instance = { .owner = owner, .mode = SCENE_MODEL_ORIENTED,
            .translation = { record->x, record->y, record->z } };
        const MATRIX *pose = (const MATRIX *)transform;
        for (unsigned k = 0; k < 9; k++) instance.rotation[k] = pose->m[k / 3][k % 3];
        const int32_t velocity[3] = {record->vel_x, record->vel_y, record->vel_z};
        for (unsigned a = 0; a < 3; a++) {
            const int32_t v = (int32_t)((uint32_t)velocity[a] + record->dir[a]);
            instance.travel[a] = (int32_t)((uint32_t)v - (v >> drag));
        }
        /* PAL 2X-8X: the missiles' shared red pulse ramps to the shade the
         * next update writes (to be validated). */
        const ShipModelLater later = {
            .records = weapons->step.count > 1 ? ship_model_shade_pulse_later(&node->list) : NULL};
        ship_game_model_detail(&node->list, &instance, NULL, later.records ? &later : NULL);
        /* The floor it rides above may not hide it. */
        if (weapons->missile) ship_scene_floor_contacts(owner, record->section, weapons->missile->circuit);
    }
    ship_model_queue_push(view->game, view->queue, node, 0, 0, ship_scene_classic ? owner : 0);
}

static void emit_pulse(const ShipWeaponView *view, const ShipWeapons *weapons,
                       const CallbackRecord *record, ObjectHeader *node)
{
    ship_model_queue_push(view->game, view->queue, node, 0, 0, ship_weapon_scene_owner(weapons, record));
    /* PAL 2X-8X: the mines' shared red pulse ramps to the shade the next
     * update writes (to be validated). */
    const uint8_t *next = ship_scene_on && weapons->step.count > 1 ? ship_model_shade_pulse_later(&node->list) : NULL;
    if (next) ship_model_queue_later(view->queue, &(ShipModelLater){ .records = next });
}

static void emit_gate(const ShipWeaponView *view, const CallbackRecord *record, ObjectHeader *node)
{
    ship_model_queue_push(view->game, view->queue, node, 0, 0, SCENE_OWNER_WEAPON + 1);
    if (ship_scene_on) {
        /* PAL 2X-8X: the wall's light ramps to the pulse the next update
         * writes at the record's current life (to be validated). */
        static ShipModelScratch scratch;
        VariableRecordList next = ship_model_records_scratch(&node->list, &scratch);
        ship_model_light_pulse(&next, record->active);
        ship_model_queue_later(view->queue, &(ShipModelLater){ .records = scratch.bytes });
    }
}

static void emit_reflector(const ShipWeaponView *view, const ShipWeapons *weapons,
                           const CallbackRecord *record, ObjectHeader *node)
{
    const Ship *ship = &weapons->ships[record->ship_index];
    const int16_t flash = (int16_t)weapons->timers11[record->ship_index];
    const bool timed = weapons->timers5[record->ship_index] != 0;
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
    ship_model_queue_push(view->game, view->queue, node, 0, 0,
        ship_scene_classic ? SCENE_OWNER_SHIP_EFFECT + record->ship_index*2 + SCENE_SHIP_EFFECT_REFLECTOR : 0);
}

static void emit_shield(const ShipWeaponView *view, const ShipWeapons *weapons,
                        const CallbackRecord *record, ObjectHeader *node)
{
    const Ship *ship = &weapons->ships[record->ship_index];
    const bool visible = (ship->flags & 4) == 0 || record->ship_index != weapons->viewed_ship;
    const ShipModelLater *later = ship_scene_on ?
        shell_later(&node->list, weapons, (unsigned)record->ship_index, visible) : NULL;
    if (visible) {
        ship_weapon_scene_shell(record, ship, node, SCENE_SHIP_EFFECT_SHIELD, later);
        ship_model_queue_push(view->game, view->queue, node, 0, 0,
            ship_scene_classic ? SCENE_OWNER_SHIP_EFFECT + record->ship_index*2 + SCENE_SHIP_EFFECT_SHIELD : 0);
    }
}

void ship_weapon_emit(const ShipWeaponView *view, const ShipWeapons *weapons,
                      const CallbackRecord *record, const ShipWeaponOutput *output)
{
    switch (output->kind) {
    case SHIP_WEAPON_NONE:
        break;
    case SHIP_WEAPON_MISSILE:
    case SHIP_WEAPON_TARGETED_MISSILE:
        emit_missile(view, weapons, record, output->node, output->kind == SHIP_WEAPON_TARGETED_MISSILE ? 2 : 6);
        break;
    case SHIP_WEAPON_PULSE:
        emit_pulse(view, weapons, record, output->node);
        break;
    case SHIP_WEAPON_GATE:
        emit_gate(view, record, output->node);
        break;
    case SHIP_WEAPON_REFLECTOR:
        emit_reflector(view, weapons, record, output->node);
        break;
    case SHIP_WEAPON_SHIELD:
        emit_shield(view, weapons, record, output->node);
        break;
    case SHIP_WEAPON_DRAIN:
        ship_effect_marker(view->effects, view->markers, weapons->ships, output->target, 1);
        break;
    case SHIP_WEAPON_BURST:
        ship_effect_burst_billboards(view, weapons, record, &output->burst);
        break;
    }
}

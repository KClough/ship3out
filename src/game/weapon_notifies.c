/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "weapon_dispatch.h"
#include "animation_assets.h"
#include "game_renderer_internal.h"
#include "model_instances.h"
#include "ship_abort.h"

const CallbackRecord *ship_weapon_notify_next(const ShipWeapons *weapons, unsigned *next)
{
    while (*next < 30) {
        CallbackRecord *record = &weapons->records[(*next)++];
        if (record->active <= 0 || !record->notify) continue;
        weapons->output->kind = SHIP_WEAPON_NONE;
        if (record->notify == ship_effect_expanding_burst) {
            const ShipBurstStep *step = &weapons->burst->completed[*next - 1];
            if (step->active)
                *weapons->output = (ShipWeaponOutput){.kind = SHIP_WEAPON_BURST, .burst = *step};
        } else {
            record->notify(record, weapons);
        }
        return record;
    }
    return NULL;
}

/* PAL 2X-8X, not retail (to be validated): the shield shell's state at the
 * next update, for R to ramp its colour and fade each texture frame into the
 * next across the frame's hold. Per update the clock advances by twice the
 * speed scale (race_timing.c) and the status timer drops by 4, floored at 0
 * (pickup5_status.c). */
static ShipModelLater shell_later(const VariableRecordList *list, const ShipWeapons *weapons,
                                  unsigned ship, bool visible)
{
    static ShipModelScratch next_scratch, fade_scratch;
    ShipModelLater later = {0};
    static struct { int16_t selector; int32_t start; } frames[15]; /* selector + 1; 0: none yet */
    const int32_t step = 2 * weapons->speed_scale, clock = (int32_t)weapons->control;
    const int32_t timer = (int16_t)weapons->timers5[ship];
    if (step <= 0) return later;
    const int16_t now = ship_material_selector(timer, clock);
    if (frames[ship].selector != now + 1 || clock < frames[ship].start) {
        frames[ship].selector = (int16_t)(now + 1);
        frames[ship].start = clock;
    }
    if (!visible) return later;
    const int32_t done = (clock - frames[ship].start) / step;
    int32_t ahead = 0, value = timer, fade_value = 0;
    for (int32_t k = 1; k <= 64 && !ahead; k++) {
        value = value > 4 ? value - 4 : 0;
        if (k == 1) fade_value = value;
        if (ship_material_selector(value, clock + k * step) != now) ahead = k, fade_value = value;
    }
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
    return later;
}

static ShipModelLater reflector_later(const ShipWeapons *weapons, const CallbackRecord *record)
{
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
    return later;
}

static int32_t burst_divide(int32_t numerator, int32_t divisor)
{
    if (!divisor || (numerator == INT32_MIN && divisor == -1))
        abort(); /* Retail break 7 / break 6. */
    return numerator / divisor;
}

void ship_weapon_sample(ShipWeaponSample *sample, const ShipWeapons *weapons,
                        const CallbackRecord *record, const ShipMarkerEffects *markers)
{
    const ShipWeaponOutput *output = weapons->output;
    sample->kind = output->kind;
    switch (output->kind) {
    case SHIP_WEAPON_NONE:
        return;
    case SHIP_WEAPON_DRAIN:
        ship_marker_sample(&sample->marker, markers, weapons->ships, output->target, 1);
        return;
    case SHIP_WEAPON_BURST: {
        const ShipExpandingBurst *in = weapons->burst;
        ShipBurstSample *burst = &sample->burst;
        *burst = (ShipBurstSample){.face = output->burst.face, .depth = output->burst.depth,
            .size = 0x200, .circuit = in->circuit, .owner = ship_weapon_scene_owner(weapons, record),
            .origin = {record->x, record->y, record->z}, .angle = (int16_t)((uint16_t)record->active << 4),
            .alternation = output->burst.alternation};
        if (!burst->face) {
            const int32_t n = (int32_t)((uint32_t)record->active - (uint32_t)in->start * 5u);
            const int32_t d = (int32_t)(((uint32_t)in->length - (uint32_t)in->start) * 5u);
            burst->multiplier = burst_divide((int32_t)((uint32_t)n << 4), d);
            burst->depth = burst_divide((int32_t)((uint32_t)n << 12), d);
            burst->size = burst_divide((int32_t)((uint32_t)n << 9), d);
        }
        /* Launch clears this byte; the projectile update sets it on release. */
        if (burst->owner && record->active > 0 && record->kind_data[0])
            burst->released_section = record->section;
        return;
    }
    default:
        break;
    }

    ShipWeaponModel *model = &sample->model;
    const ObjectHeader *node = output->node;
    model->pose = (ShipModelPose){node, *(const MATRIX *)node->transform};
    if (output->kind == SHIP_WEAPON_GATE) {
        model->owner = SCENE_OWNER_WEAPON + 1;
        model->life = record->active;
        return;
    }
    if (output->kind == SHIP_WEAPON_PULSE) {
        model->owner = ship_weapon_scene_owner(weapons, record);
        model->pulse = weapons->step.count > 1;
        return;
    }

    /* The native queue uses the callback pose. The oriented scene uses the
     * shell owner's position or the flying record's position and travel. */
    SceneInstance *instance = &model->detail.instance;
    model->owner = 0;
    if (output->kind == SHIP_WEAPON_SHIELD || output->kind == SHIP_WEAPON_REFLECTOR) {
        const bool shield = output->kind == SHIP_WEAPON_SHIELD;
        const unsigned index = record->ship_index;
        const Ship *ship = &weapons->ships[index];
        const bool visible = !shield || !(ship->flags & 4) || index != weapons->viewed_ship;
        if (ship_scene_on)
            model->detail.later = shield ? shell_later(&node->list, weapons, index, visible)
                                         : reflector_later(weapons, record);
        if (!visible) {
            sample->kind = SHIP_WEAPON_NONE;
            return;
        }
        if (!ship_scene_on) return;
        const unsigned layer = shield ? SCENE_SHIP_EFFECT_SHIELD : SCENE_SHIP_EFFECT_REFLECTOR;
        const uint32_t owner = SCENE_OWNER_SHIP_EFFECT + index * 2 + layer;
        if (ship_scene_classic) {
            model->owner = owner;
            return;
        }
        *instance = (SceneInstance){.owner = owner, .mode = SCENE_MODEL_ORIENTED,
            .translation = {ship->pos.vx, ship->pos.vy, ship->pos.vz}};
        model->detail.circuit = NULL;
    } else {
        const uint32_t owner = ship_weapon_scene_owner(weapons, record);
        if (ship_scene_classic) model->owner = owner;
        if (!ship_scene_on || ship_scene_classic) return;
        *instance = (SceneInstance){.owner = owner, .mode = SCENE_MODEL_ORIENTED,
            .translation = {record->x, record->y, record->z}};
        if (!owner) return;
        const unsigned drag = output->kind == SHIP_WEAPON_TARGETED_MISSILE ? 2 : 6;
        const int32_t velocity[3] = {record->vel_x, record->vel_y, record->vel_z};
        for (unsigned a = 0; a < 3; ++a) {
            const int32_t v = (int32_t)((uint32_t)velocity[a] + record->dir[a]);
            instance->travel[a] = (int32_t)((uint32_t)v - (v >> drag));
        }
        model->detail.later = (ShipModelLater){
            .records = weapons->step.count > 1 ? ship_model_shade_pulse_later(&node->list) : NULL};
        model->detail.circuit = weapons->missile ? weapons->missile->circuit : NULL;
        model->detail.section = record->section;
    }
    for (unsigned k = 0; k < 9; ++k) instance->rotation[k] = model->pose.local.m[k / 3][k % 3];
}

void ship_weapon_emit(const ShipWeaponView *view, const ShipWeaponSample *sample)
{
    const ShipWeaponModel *model = &sample->model;
    switch (sample->kind) {
    case SHIP_WEAPON_NONE:
        return;
    case SHIP_WEAPON_DRAIN:
        ship_effect_marker(view->effects, &sample->marker);
        return;
    case SHIP_WEAPON_BURST:
        ship_effect_burst_billboards(view, &sample->burst);
        return;
    case SHIP_WEAPON_PULSE:
    case SHIP_WEAPON_GATE:
        break;
    default:
        if (ship_scene_on && !ship_scene_classic && model->detail.instance.owner) {
            const ShipModelLater *later = &model->detail.later;
            ship_game_model_detail(&model->pose.node->list, &model->detail.instance, NULL,
                                   later->records || later->total ? later : NULL);
            if (model->detail.circuit)
                ship_scene_floor_contacts(model->detail.instance.owner, model->detail.section, model->detail.circuit);
        }
        break;
    }
    ship_model_queue_pose(view->game, view->queue, &model->pose, 0, model->owner);
    /* Do not overwrite a preceding pulse's scratch before a capacity flush. */
    if (!ship_scene_on) return;
    if (sample->kind == SHIP_WEAPON_GATE) {
        static ShipModelScratch scratch;
        VariableRecordList next = ship_model_records_scratch(&model->pose.node->list, &scratch);
        ship_model_light_pulse(&next, model->life);
        ship_model_queue_later(view->queue, &(ShipModelLater){.records = scratch.bytes});
    } else if (sample->kind == SHIP_WEAPON_PULSE && model->pulse) {
        const uint8_t *next = ship_model_shade_pulse_later(&model->pose.node->list);
        if (next) ship_model_queue_later(view->queue, &(ShipModelLater){.records = next});
    }
}

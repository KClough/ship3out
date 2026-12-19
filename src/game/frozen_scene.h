/* The machine is stopped at its link boundary. Re-record only presentation
 * data: never re-enter the race loop, update a stamp or touch a live OT. */
#ifndef SHIP_GAME_FROZEN_SCENE_H
#define SHIP_GAME_FROZEN_SCENE_H

#include "frozen_models.h"
#include "scene_submit.h"

static void frozen_emit(const void *record, size_t bytes)
{
    ship_scene_frozen_emit(record, bytes);
}

#include "frozen_packets.h"

static void frozen_view(const ShipFrozenView *source)
{
    SceneView view = *source->view;
    view.classic_live = ship_scene_classic && view.screen;
    view.classic_full = ship_scene_classic_full && view.screen;
    view.classic_flares = 0;
    if (ship_scene_classic) frozen_packets_begin(&view);
    const SceneEffectCamera *anchor = NULL;
    const SceneModel *model = NULL;
    unsigned ribbons = 0;
    for (size_t at = 0; at < source->bytes;) {
        if (at == source->world_first && source->sample->section) {
            ship_game_frozen_world(&game.host->game_renderer, source->sample);
            at = source->world_end;
            if (at == source->bytes) break;
        }
        const SceneHeader *h = (const void *)(source->records + at);
        at += h->bytes;
        switch (h->type) {
        case SCENE_MESH: case SCENE_TRACK: /* old sky tessellation */
        case SCENE_CLASSIC_RUN: case SCENE_CLASSIC_FRUSTUM: case SCENE_CLASSIC_GLOW:
            continue;
        case SCENE_SKY:
            ship_scene_record_sky(&scene_grid_primitives[0], (const void *)h);
            continue;
        case SCENE_CLASSIC_MODEL: case SCENE_MODEL:
            model = (const void *)h;
            continue;
        case SCENE_INSTANCE: case SCENE_CLASSIC_INSTANCE: {
            const SceneInstance *instance = (const void *)h;
            const unsigned trail = instance->owner - SCENE_OWNER_TRAIL;
            if (trail < SCENE_SHIP_COUNT && (ribbons & (1u << trail))) continue;
            if (h->type == SCENE_INSTANCE && !ship_scene_classic) {
                /* Classic can already carry a resolved R cockpit. */
                frozen_emit(model, model->head.bytes);
                frozen_emit(instance, h->bytes);
            } else {
                frozen_model(model, instance);
                /* Expanding a Classic ribbon emits its own effect camera. */
                if (anchor && trail < SCENE_SHIP_COUNT) frozen_emit(anchor, sizeof *anchor);
            }
            model = NULL;
            continue;
        }
        case SCENE_CLASSIC_SHADOW:
            continue;
        case SCENE_SHADOW: {
            const SceneShadow *shadow = (const void *)h;
            frozen_emit(h, h->bytes);
            if (ship_scene_classic)
                ship_effect_frozen_shadow(&game.race.circuit.circuit, &game.race.visual->shadows[shadow->ship],
                                          shadow, game.host->display.dither_bits);
            continue;
        }
        case SCENE_EFFECT_CAMERA:
            anchor = (const void *)h;
            break;
        case SCENE_EFFECT: {
            const SceneEffect *effect = (const void *)h;
            const unsigned key = effect->motion_key, layer = (key >> 20) & 255;
            const unsigned ship = layer / SCENE_EXHAUST_LAYERS;
            if ((key & 0xf0000000u) == SCENE_EFFECT_KEY_EXHAUST && ship < SCENE_SHIP_COUNT) {
                if (layer % SCENE_EXHAUST_LAYERS == SCENE_EXHAUST_RIBBON) ribbons |= 1u << ship;
                if (ship_scene_classic && layer % SCENE_EXHAUST_LAYERS <= SCENE_EXHAUST_CORE)
                    view.classic_flares |= 1u << ship;
            }
            break;
        }
        case SCENE_OVERLAY: case SCENE_ANCHORED_OVERLAY:
            if (ship_scene_classic) frozen_overlay((const void *)h, h->type == SCENE_OVERLAY ? NULL : anchor);
            break;
        case SCENE_HUD_DIGITS:
            if (ship_scene_classic) frozen_digits((const void *)h);
            break;
        }
        frozen_emit(h, h->bytes);
    }
    if (ship_scene_classic) frozen_environment(&view);
    frozen_emit(&view, sizeof view);
}

#endif

/* Retail 8011f628; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "output_list.h"
#ifndef SHIP_NO_DISPLAY
#include "effect_simulation.h"
#include "scene_effect.h"
#include <stdio.h>
#include "ship_abort.h"

static const uint8_t colors[2][4][3] = {
    {{255,64,64},{192,192,92},{32,192,64},{0,0,0}},
    {{128,96,192},{192,192,128},{192,192,0},{0,0,0}}
};

void ship_output_sample(ShipOutputSample *sample, const ShipOutputList *list, const Racer *racer,
                        uint32_t state, const ShipWatchVisibility *watch)
{
    sample->count = 0;
    if (list->count <= 0 || !list->section) return;
    sample->eligible = ship_effect_eligible(racer, ship_game_watch_stamp(watch, list->section), state);
    if (!sample->eligible && !(ship_scene_on && (ship_scene_classic_full || ship_scene_full_world()))) return;
    for (int32_t i = 0; i < list->count; ++i) {
        const OutputListEntry *entry = &list->records[i];
        unsigned kind = entry->kind;
        if (kind != 3 && kind != 5 && kind != 6 && kind != 7) continue;
        ShipOutputSprite *sprite = &sample->records[sample->count++];
        sprite->kind = kind;
        for (unsigned a = 0; a < 3; ++a) sprite->position[a] = entry->position[a];
        sprite->fade = kind == 3 ? (uint8_t)entry->lifetime * 4 : entry->fade_parameters[0];
        if (kind == 6) {
            /* Retail uses mode|128, not mode&128: scaling is unconditional. */
            sprite->size = ((entry->fade_parameters[2] & 127) * sprite->fade) >> 8;
            for (unsigned a = 0; a < 3; ++a) sprite->color[a] = entry->color[a];
        } else {
            sprite->color[0] = entry->color[kind != 3];
        }
    }
}

static void render_entries(const ShipOutputSample *list, ShipEffects *effects,
                           const ViewCamera *camera, bool extra)
{
    uint16_t vertex[3];
    uint32_t relative[3];
    const bool observe = ship_scene_on;
    bool assigned = false;
    const ViewObject *view = camera->object;
    const int32_t origin[3] = {view->x, view->y, view->z};
    ShipRenderer *renderer = effects->renderer;
    Gte *gte = renderer->gte;
    for (int32_t i = 0; i < list->count; ++i) {
        const ShipOutputSprite *entry = &list->records[i];
        unsigned kind = entry->kind;
        if (kind == 7 && !assigned) {
            fputs("ship_output_render: kind 7 precedes any assigned vertex\n", stderr);
            abort();
        }
        for (unsigned axis = 0; axis < 3; ++axis) {
            uint16_t position = (uint32_t)entry->position[axis] + (uint32_t)origin[axis];
            vertex[axis] = kind == 7 ? vertex[axis] + position : position;
            if (observe) {
                const uint32_t value = (uint32_t)entry->position[axis] + (uint32_t)origin[axis];
                relative[axis] = kind == 7 ? relative[axis] + value : value;
            }
        }
        assigned = true;
        if (extra && ship_scene_classic_full &&
            ((int32_t)relative[0] != (int16_t)vertex[0] || (int32_t)relative[1] != (int16_t)vertex[1] ||
             (int32_t)relative[2] != (int16_t)vertex[2])) continue;
        ship_gte_vector(gte, 0, vertex[0], vertex[1], vertex[2]);
        gte_execute(gte, 0x4a180001);
        int32_t xy = gte_read_data(gte, 14), depth = gte_read_data(gte, 19);
        if ((!extra || ship_scene_classic_full) && (gte_read_ctrl(gte, 31) & 0x80460000u))
            continue;
        int32_t x = (int16_t)xy, y = (int16_t)(xy >> 16);
        int32_t anchor[3];
        if (observe)
            for (unsigned a = 0; a < 3; a++) anchor[a] = relative[a];
        /* Approved G-only CODE=0 for the original helper's unwritten byte.
         * The helper writes RGB through DPCS and the packet opcode separately. */
        if (kind == 3) {
            ship_effect_screen_sprite(effects,x,y,depth,8,(CVECTOR){128,64,0,0},255,observe ? anchor : NULL);
            ship_effect_screen_sprite(effects,x,y,depth,4,(CVECTOR){128,128,128,0},255,observe ? anchor : NULL);
            const uint8_t *color = colors[0][entry->color[0]];
            ship_effect_screen_sprite(effects,x,y,depth,16,(CVECTOR){color[0],color[1],color[2],0},
                                      entry->fade, observe ? anchor : NULL);
        } else if (kind == 6) {
            int32_t size = entry->size;
            CVECTOR color = {entry->color[0],entry->color[1],entry->color[2],0};
            ship_effect_screen_sprite(effects,x,y,depth,size,color,entry->fade,observe ? anchor : NULL);
            VECTOR position = {entry->position[0],entry->position[1],entry->position[2],0};
            ship_effect_flare(effects,&position,size * 16,color,entry->fade,SHIP_FLARE_BOTH);
        } else {
            LINE_F2 *line = (void *)renderer->packets;
            renderer->packets += sizeof *line;
            setLineF2(line);
            setSemiTrans(line,1);
            setRGB0(line,192,192,192);
            setXY2(line,x,y,x,y);
            addPrim(&renderer->ot[depth >> 6],line);
            if (observe) {
                SceneEffect draw = ship_scene_effect_rect(anchor, 0, 0, 1, 1);
                draw.flags = SCENE_DRAW_SEMI;
                draw.tpage = 1u << 5;
                ship_scene_effect_flat(&draw, 0xc0c0c0);
                const uint32_t packed = xy;
                ship_scene_effect_gte(gte, &draw, &packed, "output spark");
            }
            const uint8_t *color = colors[1][entry->color[0]];
            unsigned fade = entry->fade;
            ship_effect_screen_sprite(effects,x,y,depth,4,(CVECTOR){color[0],color[1],color[2],0},fade,observe ? anchor : NULL);
            if (fade >> 5)
                ship_effect_screen_sprite(effects,x,y,depth,fade >> 5,(CVECTOR){128,128,32,0},fade >> 1,observe ? anchor : NULL);
        }
    }
}

void ship_output_render(const ShipOutputSample *list, ShipEffects *effects, const ViewCamera *camera)
{
    if (!list->count) return;
    if (list->eligible) {
        render_entries(list, effects, camera, false);
        return;
    }
    if (!ship_scene_on || !(ship_scene_classic_full || ship_scene_full_world())) return;

    /* Reuse native materials, fades and flare geometry without touching the
     * game's GTE, packet allocator or ordering table. At most 127 entries. */
    static _Alignas(OT_TYPE) uint8_t packets[127 * (3 * sizeof(POLY_FT4) + 4 * sizeof(POLY_G3))];
    ShipOrderingTag ot[SCENE_CLASSIC_BUCKETS] = {0};
    Gte gte = *effects->renderer->gte;
    ShipRenderer renderer = {.gte = &gte, .ot = ot, .packets = packets};
    ShipEffects copy = *effects;
    copy.renderer = &renderer;
    render_entries(list, &copy, camera, true);
    if (ship_scene_classic_full) ship_scene_classic_extra(ot);
}
#endif
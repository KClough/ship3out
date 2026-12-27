/* Convert the waiting scene's dynamic models without running the game draw. */
#ifndef SHIP_GAME_FROZEN_MODELS_H
#define SHIP_GAME_FROZEN_MODELS_H

#include "asset.h"
#include "scene_record.h"
#include "ship_abort.h"
#include "wipe/model_record.h"
#include <stdlib.h>
#include <string.h>

/* Inverse of model_renderer.c's model_face. The recorded RGB already includes
 * the flat tint. Use the current PAL material, not the next ramp/fade target. */
static unsigned frozen_primitive(uint8_t *record, const SceneModelFace *face)
{
    const bool textured = face->flags & SCENE_DRAW_TEXTURED;
    bool gouraud = false;
    for (unsigned k = 1; k < face->corners; ++k) {
        if (memcmp(face->color[k], face->color[0], 3)) {
            gouraud = true;
            break;
        }
    }
    const unsigned kind = 1 + textured + 2 * (face->corners == 4) + 4 * gouraud;
    const unsigned indices = ship_model_indices[kind];
    memset(record, 0, ship_model_stride[kind]);
    record[0] = kind;
    record[1] = (face->flags & SCENE_DRAW_CULL ? 1 : 0) | (face->flags & SCENE_DRAW_SEMI ? 4 : 0);
    if (textured) {
        /* GT3 alone puts the page before its UVs and the CLUT after them. */
        ship_asset_put16(record + (kind == 6 ? 2 : 6), face->tpage);
        ship_asset_put16(record + (kind == 6 ? 10 : 4), face->clut);
        for (unsigned k = 0; k < face->corners; ++k)
            ship_asset_put16(record + (kind == 6 ? 4 : 8) + 2 * k, face->uv[k]);
    }
    memcpy(record + indices, face->indices, face->corners);
    for (unsigned k = 0; k < (gouraud ? face->corners : 1); ++k)
        memcpy(record + indices + 4 + 4 * k, face->color[k], 3);
    return ship_model_stride[kind];
}

static void frozen_classic_model(const SceneModel *model, const SceneInstance *pose)
{
    const int16_t (*xyz)[3] = (const void *)(model + 1);
    int16_t pairs[SCENE_MODEL_VERTICES / 2][6];
    for (unsigned i = 0; i < model->vertices; i += 2) {
        int16_t *pair = pairs[i / 2];
        memcpy(pair, xyz[i], sizeof *xyz);
        if (i + 1 < model->vertices) {
            pair[3] = xyz[i + 1][2];
            pair[4] = xyz[i + 1][0];
            pair[5] = xyz[i + 1][1];
        } else {
            memset(pair + 3, 0, sizeof *xyz);
        }
    }

    /* Face count is independent of the vertex limit. Keep one reusable
     * high-water buffer so a large mesh still has just one pose and owner. */
    static uint8_t *records;
    static size_t capacity;
    const SceneModelFace *faces = (const void *)(pose + 1);
    const unsigned count = (pose->head.bytes - sizeof *pose) / sizeof *faces;
    if (count > capacity) {
        capacity = capacity ? capacity * 2 : 256;
        if (capacity < count) capacity = count;
        free(records);
        records = malloc(capacity * ship_model_stride[8]);
        if (!records) abort();
    }
    uint8_t *out = records;
    for (unsigned i = 0; i < count; ++i) out += frozen_primitive(out, faces + i);

    const ShipModel mesh = {.vertices = pairs, .primitives = records,
        .vertex_count = model->vertices, .primitive_count = count};
    /* Recover the queue's ordering bias. The cockpit hull bypasses it. */
    const uint32_t group = pose->owner & 0xffff0000u;
    const ShipModelSettings settings = {.depth_bias =
        group == SCENE_OWNER_SHIP && pose->mode != SCENE_MODEL_HULL ? 5 :
        group == SCENE_OWNER_ANIMATION || group == SCENE_OWNER_TRACK ? 20 : 0};
    ship_scene_classic_model(pose, &mesh, &settings, NULL);
}

static void frozen_model(const SceneModel *model, const SceneInstance *pose)
{
    if (pose->head.type == SCENE_INSTANCE) {
        frozen_classic_model(model, pose);
        return;
    }

    const SceneClassicInstance *inst = (const void *)pose;
    const uint8_t *p = (const void *)(inst + 1);
    SceneInstance draw = *pose;
    if (inst->has_world) {
        /* Apply ship/weapon substeps to the world basis, never to the
         * resolved PAL eye. The trail recorder also needs a world anchor. */
        const SceneClassicBasis *basis = (const void *)p;
        draw.mode = SCENE_MODEL_ORIENTED;
        memcpy(draw.rotation, basis->rotation, sizeof draw.rotation);
        memcpy(draw.translation, basis->position, sizeof draw.translation);
        p += sizeof *basis;
    }
    /* R requires a nonzero owner. The gap above the signed scenery indices
     * and below the first animated owner is neither cached nor interpolated. */
    if (!draw.owner) draw.owner = SCENE_OWNER_SHIP - 1;
    const int16_t *packed;
    unsigned vertices;
    if (inst->inline_vertices) {
        packed = (const void *)p;
        vertices = inst->inline_vertices;
        p += (vertices + 1) / 2 * sizeof(int16_t[6]);
    } else {
        packed = (const void *)(model + 1);
        vertices = model->vertices;
    }
    if (!ship_scene_model_begin(&draw, packed, vertices)) return;
    const ShipModelSettings settings = {.color = inst->tint, .override_color = inst->tinted,
        .observe = ship_scene_model_face};
    ship_renderer_model_faces(p, inst->primitives, &settings);
    ship_scene_model_end();
}

#endif

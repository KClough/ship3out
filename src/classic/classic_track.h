#ifndef SHIP_CLASSIC_TRACK_H
#define SHIP_CLASSIC_TRACK_H

#include "renderer.h"
#include "../scene/scene.h"
#include <string.h>

/* One circuit strip. Indices stay local to the strip as in the circuit asset;
 * consecutive faces share their projected trailing/leading pair. */
static inline size_t classic_strip_count(const SceneDraw *draw, size_t remaining)
{
    size_t n = 1;
    while (n < remaining && draw[n].mesh < SCENE_MESH_BATCH && !(draw[n].mesh & 1) &&
           draw[n].mesh / 2 == draw[n-1].mesh / 2 + 1 && draw[n].strip_selector == draw[0].strip_selector) ++n;
    return n;
}

/* Compile once when the displayed PAL scene changes, never per presentation.
 * Storage: count faces and 2 + 2*count points. */
static inline void classic_strip_compile(const DecodedScene *scene, const SceneDraw *draw, unsigned count,
                                    ShipTrackFace *faces, ShipTrackPoint *points)
{
    const SceneMesh *first = &scene->meshes[draw->mesh];
    memcpy(points, first->xyz[0], sizeof *points);
    memcpy(points + 1, first->xyz[2], sizeof *points);
    for (unsigned i = 0; i < count; ++i) {
        const SceneMesh *mesh = &scene->meshes[draw[i].mesh];
        const unsigned p = i * 2;
        memcpy(points + p + 2, mesh->xyz[1], sizeof *points);
        memcpy(points + p + 3, mesh->xyz[3], sizeof *points);
        faces[i] = (ShipTrackFace){.point = {p + 2, p + 3, p + 1, p},
            .texture = draw[i].bank >> 1, .flags = (draw[i].bank & 1) << 2};
        memcpy(faces[i].color, draw[i].color[0], sizeof faces[i].color);
    }
}

/* Build the original renderer's table only on bank changes. Mirrored banks
 * are separate authored materials, not UVs synthesized from the high LOD. */
static inline void classic_track_materials(const DecodedScene *scene, SceneTextureTile table[SCENE_TRACK_BANKS][21])
{
    for (unsigned b = 0; b < SCENE_TRACK_BANKS; ++b) {
        if (!scene->bank_present[b]) continue;
        memcpy(table[b], scene->classic.track_coarse[b], sizeof *scene->classic.track_coarse);
        memcpy(table[b] + SCENE_TRACK_COARSE_TILES, scene->track_banks[b], sizeof *scene->track_banks);
    }
}

#endif

/* Presentation camera, before either renderer projects geometry. The view owns
 * framing and lens; live substep rotations retain their fractional precision. */
#ifndef SHIP_SCENE_CAMERA_H
#define SHIP_SCENE_CAMERA_H

#include "scene.h"
#include <SDL3/SDL_stdinc.h>
#include <string.h>

static inline double scene_camera_blend(const DecodedScene *scene, double blend)
{
    return scene->previous && scene->motion.steps > 1 ? (double)scene->motion.phase / scene->motion.steps : blend;
}

/* Returns the live rotation, or NULL to use the sampled view's rotation.
 * Only write scratch when the retained view can't be used directly. */
static inline const float *scene_camera_sample(const DecodedScene *scene, unsigned v, double blend,
                                               SceneView *scratch, const SceneView **result)
{
    const SceneView *view = &scene->views[v].view;
    for (unsigned p = 0; p < SCENE_RACE_PLAYERS; ++p) {
        const SceneRacePlayer *live = &scene->motion.player[p];
        if (live->view != v + 1) continue;
        *scratch = *view;
        memcpy(scratch->position, live->camera, sizeof scratch->position);
        if (live->camera_screen) {
            scratch->screen = live->camera_screen;
            scratch->aspect = live->camera_aspect;
            scratch->distance = live->camera_distance;
        }
        *result = scratch;
        return live->camera_rotation;
    }
    if (blend < 1 && scene->previous) {
        const SceneView *old = &scene->previous_views[v].view;
        *scratch = *view;
        for (unsigned a = 0; a < 3; a++)
            scratch->position[a] = (int32_t)SDL_round(old->position[a] + ((double)view->position[a] - old->position[a]) * blend);
        for (unsigned a = 0; a < 9; a++)
            scratch->rotation[a] = (int16_t)SDL_round(old->rotation[a] + (view->rotation[a] - old->rotation[a]) * blend);
        scratch->distance = (int32_t)SDL_round(old->distance + ((double)view->distance - old->distance) * blend);
        scratch->screen = (int32_t)SDL_round(old->screen + ((double)view->screen - old->screen) * blend);
        scratch->aspect = (int32_t)SDL_round(old->aspect + ((double)view->aspect - old->aspect) * blend);
        view = scratch;
    }
    *result = view;
    return NULL;
}

/* Rebase the previous sky transform onto the current sector's mesh before
 * blending. The first column has double X, unlike the rest of the cylinder. */
static inline void sky_transform(float matrix[2][3][4], const SceneSky *sky, const SceneSky *old, float t)
{
    const int delta = old ? (sky->cell - old->cell + 96) % 64 - 32 : 0;
    const float angle = delta * (SDL_PI_F / 32), c = delta ? SDL_cosf(angle) : 1, s = delta ? SDL_sinf(angle) : 0;
    for (unsigned a = 0; a < 3; a++) {
        const int16_t *m = sky->rotation + a * 3;
        for (unsigned edge = 0; edge < 2; edge++) {
            float *out = matrix[edge][a];
            out[0] = m[0];
            out[1] = m[1];
            out[2] = m[2];
            out[3] = sky->translation[a];
            if (old) {
                const int16_t *p = old->rotation + a * 3;
                const float x = p[0] * c - p[2] * s * (edge ? 0.5f : 1.0f);
                const float z = p[2] * c + p[0] * s * (edge ? 2.0f : 1.0f);
                out[0] = x + (out[0] - x) * t;
                out[1] = p[1] + (out[1] - p[1]) * t;
                out[2] = z + (out[2] - z) * t;
                out[3] = old->translation[a] + (out[3] - old->translation[a]) * t;
            }
            for (unsigned j = 0; j < 3; j++) out[j] *= 1.0f / 4096;
        }
    }
}
/* Rebase the live eye onto the retained texture sector, not the retained
 * rotation. Including the authored azimuth keeps the strip in place when
 * the texture sector rolls over at a different yaw than the old matrix. */
static inline void sky_live_camera(float matrix[3][4], const SceneSky *sky,
                            const SceneView *view, const float rotation[9])
{
    const int angle = sky->azimuth - sky->cell * 64;
    const float radians = angle * (SDL_PI_F / 2048);
    const float c = SDL_cosf(radians), s = SDL_sinf(radians);
    for (unsigned a = 0; a < 3; ++a) {
        const float *m = rotation + a * 3;
        const float scale = a == 1 ? view->aspect * (1.0f / (256 * 4096)) : 1.0f / 4096;
        matrix[a][0] = (m[0] * c + m[2] * s) * scale;
        matrix[a][1] = m[1] * scale;
        matrix[a][2] = (m[2] * c - m[0] * s) * scale;
        /* The backdrop turns with the eye but ignores world translation. */
        matrix[a][3] = a == 2 ? view->distance : 0;
    }
}
#endif

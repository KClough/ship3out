/* Model transforms sampled before projection, in half-unit camera space. */
#ifndef SHIP_SCENE_POSE_H
#define SHIP_SCENE_POSE_H

#include "scene.h"
#include <SDL3/SDL_stdinc.h>

/* Map a retained PAL view-space pose into the live view, in native units.
 * The second endpoint is used only when blending the previous scene. */
typedef struct { float row[3][4]; } ResolvedView;
typedef struct {
    float row[3][4];             /* local basis and camera-relative origin */
    uint32_t first, previous;    /* resident point offsets; UINT32_MAX means no morph */
    float blend;
    uint32_t flags;              /* view space, attached shell; RContacts range: first << 8 | count << 16 */
} ModelPose;
enum { POSE_RESOLVED = 1, POSE_SHELL = 1u << 5 };
/* Native model matrices include vertical aspect and full-scale Z bias.
 * Rebase a retained pose: remove the old bias, rotate between the eyes,
 * then add the live eye's translation and projection bias. */
static inline void resolved_camera_delta(ResolvedView *delta, const SceneView *base,
                                  const SceneView *live, const float rotation[9])
{
    for (unsigned a = 0; a < 3; ++a) {
        const float scale = a == 1 ? live->aspect * (1.0f / 256) : 1;
        for (unsigned k = 0; k < 3; ++k) {
            double dot = a == k ? 4096 * 4096 : 0;
            for (unsigned j = 0; j < 3; ++j)
                dot += ((double)rotation[a * 3 + j] - base->rotation[a * 3 + j]) * base->rotation[k * 3 + j];
            delta->row[a][k] = (float)dot * (scale / (4096 * 4096)) * (k == 1 ? 256.0f / base->aspect : 1);
        }
        double shift = (a == 2 ? live->distance : 0) - delta->row[a][2] * base->distance;
        for (unsigned k = 0; k < 3; k++)
            shift += (double)rotation[a * 3 + k] * (scale / 4096) *
                     ((int64_t)live->position[k] - base->position[k]);
        delta->row[a][3] = (float)shift;
    }
}

static inline void pose_model(ModelPose *out, const DecodedScene *scene, const SceneView *camera,
                       const SceneInstance *instance, const SceneRacePose *live,
                       const ResolvedView live_view[2], double blend, bool ship_pose)
{
    const DecodedModel *mesh = instance->mesh == UINT32_MAX ? NULL : &scene->models[instance->mesh];
    const bool resolved = instance->mode == SCENE_MODEL_RESOLVED;
    const bool projectile = (instance->owner & 0xffff0000u) == SCENE_OWNER_WEAPON &&
                            instance->mode == SCENE_MODEL_ORIENTED;
    const float phase = scene->motion.steps > 1 ? (float)scene->motion.phase / scene->motion.steps : 0;
    if (scene->motion.steps > 1 && (!resolved || ship_pose))
        blend = projectile ? 1 : phase;
    const SceneInstance *old = !live && blend < 1 ? scene_previous_pose(scene, camera->view, instance->owner) : NULL;
    *out = (ModelPose){ .first = mesh ? mesh->first : 0, .previous = UINT32_MAX, .blend = (float)blend,
                        .flags = resolved ? POSE_RESOLVED : 0 };
    if (old && old->mode != instance->mode) old = NULL;
    if (old && old->mesh != instance->mesh) {
        /* A gull changes its mesh ID with its wing shape, not its topology. */
        if (instance->owner >= SCENE_OWNER_BIRD && instance->owner < SCENE_OWNER_ANIMATION &&
            mesh && old->mesh != UINT32_MAX && scene->models[old->mesh].count == mesh->count)
            out->previous = scene->models[old->mesh].first;
        else old = NULL;
    }
    if (resolved && live_view) {
        /* Interpolate object poses, not the PAL eye that captured each one. */
        for (unsigned a = 0; a < 3; a++) {
            const float *now = live_view[0].row[a], *past = live_view[1].row[a];
            for (unsigned k = 0; k < 4; k++) {
                const bool translation = k == 3;
                const float scale = translation ? 1 : 1.0f / 4096;
                float n = translation ? now[3] : 0, p = old && translation ? past[3] : 0;
                for (unsigned b = 0; b < 3; b++) {
                    n += now[b] * (translation ? instance->translation[b] : instance->rotation[b * 3 + k]);
                    if (old) p += past[b] * (translation ? old->translation[b] : old->rotation[b * 3 + k]);
                }
                out->row[a][k] = (old ? p + (n - p) * (float)blend : n) * (0.5f * scale);
            }
        }
        return;
    }
    const bool hull = instance->mode == SCENE_MODEL_HULL;
    const float step = hull ? 1.0f : 0.5f;
    const bool live_delta = live && (scene->motion.phase || live->pitch_fraction) && !resolved;
    /* A projectile that flew this substep is drawn where it is; otherwise
     * it is extrapolated along its PAL travel. */
    const SceneRaceWeapon *flown = projectile && scene->motion.phase &&
        scene->motion.weapon[instance->owner & 31u].owner == instance->owner ?
        &scene->motion.weapon[instance->owner & 31u] : NULL;
    for (unsigned a = 0; a < 3; a++) {
        double position = flown ? flown->position[a] :
            instance->translation[a] + (projectile ? instance->travel[a] * phase : 0);
        if (live_delta) {
            position = live->position[a];
            for (unsigned j = 0; j < 3; ++j)
                position += live->rotation[a * 3 + j] * (1.0 / 4096) *
                            ((double)instance->translation[j] - live->origin[j]);
        }
        if (old) position = old->translation[a] + (position - old->translation[a]) * blend;
        out->row[a][3] = step * (float)(position + (resolved ? 0 : camera->position[a]));
        if (instance->mode == SCENE_MODEL_WORLD) {
            out->row[a][a] = 0.5f;
        } else {
            for (unsigned k = 0; k < 3; k++) {
                const unsigned j = a * 3 + k;
                float n = instance->rotation[j];
                if (live_delta) {
                    float dot = 0;
                    for (unsigned b = 0; b < 3; ++b) dot += live->rotation[a * 3 + b] * instance->rotation[b * 3 + k];
                    n = dot * (1.0f / 4096);
                }
                const float weight = old ? (float)(old->rotation[j] + (n - old->rotation[j]) * blend) : n;
                out->row[a][k] = weight * (step / 4096);
            }
        }
    }
    /* The recorded part already includes phase zero's hinge angle. Apply
     * only the change, about its own Y axis, after moving it with the hull. */
    const uint32_t slot = instance->owner - SCENE_OWNER_SHIP, part = slot % 4;
    if (live_delta && slot < SCENE_SHIP_COUNT * 4 && (part == 1 || part == 2)) {
        const int turn = live->brake_turn[part - 1];
        if (turn) {
            const float angle = turn * (SDL_PI_F / 2048);
            const float c = SDL_cosf(angle), s = SDL_sinf(angle);
            for (unsigned a = 0; a < 3; ++a) {
                const float x = out->row[a][0], z = out->row[a][2];
                out->row[a][0] = x * c + z * s;
                out->row[a][2] = z * c - x * s;
            }
        }
    }
}
#endif

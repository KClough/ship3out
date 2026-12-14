#ifndef SHIP_CLASSIC_CAMERA_H
#define SHIP_CLASSIC_CAMERA_H

#include "camera_projection.h"
#include "../scene/scene_camera.h"

/* Operates on the presentation renderer's GTE, never the game's GTE. */
static inline void classic_set_camera(ShipRenderer *renderer, const SceneView *view, const float *live)
{
    int16_t rotation[3][3];
    for (unsigned r = 0; r < 3; ++r)
        for (unsigned c = 0; c < 3; ++c)
            rotation[r][c] = live ? (int16_t)SDL_roundf(live[3*r+c]) : view->rotation[3*r+c];
    ship_world_projection(renderer->gte, rotation, view->aspect, view->screen, view->distance);
    gte_write_ctrl(renderer->gte, 24, (uint32_t)view->geometry[0] << 16);
    gte_write_ctrl(renderer->gte, 25, (uint32_t)view->geometry[1] << 16);
    memcpy(renderer->translation, view->position, sizeof renderer->translation);
}

/* The retained visibility list and backdrop cover this camera's hemisphere.
 * On a cut, change them with the camera, not a substep after it. */
static inline const float *classic_sample_camera(const DecodedScene *scene,unsigned v,double *blend,
                                            SceneView *scratch,const SceneView **view)
{
    const SceneView *now=&scene->views[v].view;
    const int16_t *forward=now->rotation+6;
    if (scene->previous) {
        const int16_t *old=scene->previous_views[v].view.rotation+6;
        if ((int64_t)forward[0]*old[0]+(int64_t)forward[1]*old[1]+(int64_t)forward[2]*old[2]<=0)
            *blend=1;
    }
    const float *eye=scene_camera_sample(scene,v,*blend,scratch,view);
    if (eye && eye[6]*forward[0]+eye[7]*forward[1]+eye[8]*forward[2]<=0) {
        *blend=1;
        *view=now;
        return NULL;
    }
    return eye;
}

static inline void classic_world_camera(ShipRenderer *renderer, const DecodedScene *scene, unsigned v, double blend)
{
    SceneView scratch;
    const SceneView *view;
    blend=scene_camera_blend(scene,blend);
    const float *live = classic_sample_camera(scene,v,&blend,&scratch,&view);
    classic_set_camera(renderer,view,live);
}

#endif

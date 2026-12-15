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

/* Prove the native common-outcode reject before projecting any vertices.
 * Original preserves even the game's narrowing. Full rejects geometry
 * beyond that range instead of letting distant vertices wrap into view. */
static inline bool classic_outside(const ShipRenderer *r,const ClassicBounds *box,const int32_t offset[3],bool full)
{
    const Gte *g=r->gte;
    int32_t lo[3],hi[3];
    for (unsigned a=0;a<3;++a) {
        int64_t first=((int64_t)box->lo[a]+offset[a])>>1;
        int64_t last=((int64_t)box->hi[a]+offset[a])>>1;
        if (first<INT16_MIN || last>INT16_MAX) return full;
        lo[a]=first;
        hi[a]=last;
    }
    int32_t scale=0;
    for (int row=2;row>=0;--row) {
        int64_t low=(int64_t)g->tr[row]*4096,high=low;
        for (unsigned a=0;a<3;++a) {
            const int k=g->rt[row][a];
            low+=k*(k<0 ? hi[a] : lo[a]);
            high+=k*(k<0 ? lo[a] : hi[a]);
        }
        low>>=12; high>>=12;
        if (row==2) {
            /* World-model depth is doubled into a uint16_t. */
            if (full && (high<=0 || low>INT16_MAX)) return true;
            if (low<r->near || low<=g->h || high>UINT16_MAX) return false;
            /* Undershoot the minimum projected scale to cover the GTE's
             * rounded reciprocal. Its last few fixed-point bits are inexact. */
            scale=((int64_t)g->h<<16)/high-8;
            if (scale<=0) return false;
        } else {
            const int32_t center=row ? g->ofy : g->ofx;
            const int limit=row ? r->height : r->width;
            if (high<0 && center+scale*(high<INT16_MIN ? INT16_MIN : high)<0) return true;
            if (low>0 && center+scale*(low>INT16_MAX ? INT16_MAX : low)>=(limit+1)*65536LL) return true;
        }
    }
    return false;
}

/* Effects use full-size signed coordinates, not the circuit's half units. */
static inline bool classic_effect_fits(const int32_t point[3],const int32_t eye[3],int radius)
{
    for (unsigned a=0;a<3;++a) {
        int64_t x=(int64_t)point[a]+eye[a];
        if (x<INT16_MIN+radius || x>INT16_MAX-radius) return false;
    }
    return true;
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

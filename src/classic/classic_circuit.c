#include "classic_circuit.h"
#include "classic_camera.h"
#include <stdlib.h>

extern const uint8_t triangle_subdivision_levels[32], triangle_subdivision_vertex_indices[36];
typedef struct { size_t face, point; unsigned count, selector; } Strip;
typedef struct { size_t strips, batches, moving; } Range;
typedef struct { ShipTrackPoint xyz[3]; ShipRenderTriangle triangle; uint8_t selector; } Batch;
typedef struct { size_t point; int32_t y,delta; } MovingPoint;
struct ClassicCircuit {
    Strip *strips; ShipTrackPoint *points; ShipTrackFace *faces; Batch *batches;
    size_t strips_cap, points_cap, faces_cap, batch_cap, work_cap;
    ShipTrackVertex *work;
    MovingPoint *moving;
    size_t moving_cap;
    Range range[SCENE_VIEWS_MAX+1];
    SceneTextureTile materials[SCENE_TRACK_BANKS][21];
    uint64_t banks, epoch;
    uint32_t serial;
};

static void *grow(void *p, size_t *capacity, size_t n, size_t stride)
{
    if (n <= *capacity) return p;
    size_t cap = *capacity ? *capacity * 2 : 32;
    if (cap < n) cap = n;
    void *next = realloc(p, cap * stride);
    if (next) *capacity = cap;
    return next;
}

ClassicCircuit *classic_circuit_create(void) { return calloc(1,sizeof(ClassicCircuit)); }
void classic_circuit_free(ClassicCircuit *c)
{
    if (!c) return;
    free(c->strips); free(c->points); free(c->faces); free(c->batches); free(c->work); free(c->moving); free(c);
}

bool classic_circuit_prepare(ClassicCircuit *c, const DecodedScene *scene)
{
    if (c->serial == scene->draw_version && c->epoch == scene->resource_epoch) return true;
    if (!scene->classic.track_coarse) return false;
    if (c->banks != scene->track_bank_version || c->epoch != scene->resource_epoch) {
        classic_track_materials(scene, c->materials);
        c->banks = scene->track_bank_version;
    }
    size_t ns=0, nf=0, np=0, nb=0, nm=0;
    for (unsigned v=0; v<scene->view_count; ++v) {
        const DecodedView *view=&scene->views[v];
        c->range[v]=(Range){ns,nb,nm};
        for (size_t i=view->first; i<view->sky_first;) {
            const SceneDraw *draw=&scene->draws[i];
            if (draw->mesh < SCENE_MESH_BATCH) {
                size_t n=classic_strip_count(draw,view->sky_first-i);
                /* The circuit asset's vertex indices are signed halfwords. */
                if (n > (INT16_MAX-1)/2) return false;
#define RESERVE(member, cap, want) do { void *p=grow(c->member,&c->cap,(want),sizeof *c->member); if (!p) return false; c->member=p; } while (0)
                RESERVE(strips,strips_cap,ns+1);
                RESERVE(faces,faces_cap,nf+n);
                RESERVE(points,points_cap,np+2+2*n);
                RESERVE(work,work_cap,13+2*n);
                c->strips[ns++]=(Strip){nf,np,(unsigned)n,draw->strip_selector};
                classic_strip_compile(scene,draw,(unsigned)n,c->faces+nf,c->points+np);
                /* Touch only displaced points between presentations. The
                 * circuit strip owns one shared pair, not two copies per seam. */
                for (size_t j=0;j<n;++j) {
                    const DecodedTrackMotion *m=&scene->track_motion[draw[j].mesh];
                    if (m->serial!=scene->held) continue;
                    for (unsigned k=j?2:0;k<4;++k) {
                        const unsigned corner=(const unsigned[]){0,2,1,3}[k];
                        if (!m->delta_y[corner]) continue;
                        size_t index=np+2*j+k;
                        RESERVE(moving,moving_cap,nm+1);
                        c->moving[nm++]=(MovingPoint){index,c->points[index].y,m->delta_y[corner]};
                    }
                }
                nf+=n; np+=2+2*n; i+=n;
            } else {
                RESERVE(batches,batch_cap,nb+1);
#undef RESERVE
                Batch *batch=&c->batches[nb++];
                memcpy(batch->xyz,scene->meshes[draw->mesh].xyz,sizeof batch->xyz);
                batch->triangle=(ShipRenderTriangle){.visible=true,.flags=draw->batch_flags,
                    .texture=draw->tpage | (uint32_t)draw->clut<<16};
                memcpy(batch->triangle.color,draw->color,sizeof batch->triangle.color);
                memcpy(batch->triangle.uv,draw->uv,sizeof batch->triangle.uv);
                batch->selector=draw->batch_selector;
                ++i;
            }
        }
    }
    c->range[scene->view_count]=(Range){ns,nb,nm};
    for (size_t i=0;i<nb;++i)
        for (unsigned k=0;k<3;++k) c->batches[i].triangle.point[k]=&c->batches[i].xyz[k];
    c->epoch=scene->resource_epoch; c->serial=scene->draw_version;
    return true;
}

static void camera(ShipRenderer *r, const DecodedScene *scene, unsigned v, double blend)
{
    const SceneClassicFrustum *f=&scene->views[v].classic.frustum;
    r->screen=f->screen; r->near=f->near; r->horizontal=f->horizontal; r->vertical=f->vertical;
    r->width=f->width; r->height=f->height;
    r->gte->zsf3=f->zsf3; r->gte->zsf4=f->zsf4;
    r->quad_order=(ShipClipOrder){{0,1,3,2}}; r->tri_order=(ShipClipOrder){{0,1,2,0}};
    classic_world_camera(r,scene,v,blend);
}

void classic_circuit_strips(ClassicCircuit *c,const DecodedScene *scene,unsigned v,double blend,ShipRenderer *r)
{
    camera(r,scene,v,blend);
    r->track_workspace=c->work;
    const double prior=scene->previous ? 1-scene_camera_blend(scene,blend) : 0;
    for (size_t i=c->range[v].moving;i<c->range[v+1].moving;++i) {
        const MovingPoint *m=c->moving+i;
        c->points[m->point].y=m->y+(int32_t)SDL_round(prior*m->delta);
    }
    for(size_t i=c->range[v].strips;i<c->range[v+1].strips;++i){
        const Strip *s=&c->strips[i];
        ship_renderer_track(r,c->points+s->point,c->faces+s->face,0,s->count,s->selector,(const uint8_t *)c->materials);
    }
}

void classic_circuit_batches(const ClassicCircuit *c,const DecodedScene *scene,unsigned v,double blend,ShipRenderer *r)
{
    camera(r,scene,v,blend);
    memcpy(r->triangle_workspace->subdivision,triangle_subdivision_levels,32);
    memcpy(r->triangle_workspace->indices,triangle_subdivision_vertex_indices,36);
    r->clip->mode=2; r->clip->depth_bias=20; r->clip->count=3;
    for(size_t i=c->range[v].batches;i<c->range[v+1].batches;++i){
        const Batch *b=&c->batches[i];
        ship_renderer_triangle(r,&b->triangle,b->selector);
    }
}

#include "classic_present.h"
#include "classic_view.h"
#include <stdlib.h>
#include <SDL3/SDL_stdinc.h>

struct ClassicPresent {
    ClassicCircuit *circuit;
    ClassicSky sky;
    ClassicGlow glow;
    ClassicDrawPackets draw;
    size_t retained_cap, step_cap;
    uint64_t packet_epoch;
    uint32_t packet_serial;
    uint16_t pixels[SCENE_VRAM_W * SCENE_VRAM_H];
    int16_t x, y;
    uint64_t texture_version, texture_epoch;
    uint32_t serial, shared[256];
    uint64_t epoch;
    size_t nq, nt, bytes;
    POLY_FT4 *quads;
    POLY_FT3 *split;
    uint8_t *packets;
    uint16_t *scaled;
    size_t scaled_pixels;
    /* A GTE OTZ is unsigned 16-bit; the triangle pass divides it by 32,
     * then adds 20. Entries beyond the original table are not displayed. */
    ShipOrderingTag ot[(UINT16_MAX>>5)+21];
    ShipTriangleWorkspace triangles;
};

static bool prepare(ClassicPresent *p,const DecodedScene *s)
{
    if (s->draw_version==p->serial && s->resource_epoch==p->epoch) return true;
    if (!classic_circuit_prepare(p->circuit,s)) return false;
    size_t quads=0,split=0,packets=0;
    for (unsigned v=0;v<s->view_count;++v) {
        const DecodedView *view=s->views+v;
        size_t q=0,t=0,faces=0;
        for (size_t i=view->first;i<view->sky_first;++i) {
            const SceneDraw *d=s->draws+i;
            if (d->mesh>=SCENE_MESH_BATCH) { faces+=4; continue; }
            const unsigned k=d->strip_selector;
            const unsigned tiles=k==3 ? 16 : k==2 || k==4 || k==5 ? 4 : 1;
            q+=tiles; faces+=tiles;
            if (k>=4) t+=k<=5 ? 6 : 3;
        }
        for (size_t at=view->classic.instances_first;at<view->classic.instances_end;) {
            const SceneClassicInstance *inst=(const void *)(s->classic.instances+at);
            /* A live ribbon can gain rings without a new PAL draw list. */
            faces += inst->pose.owner - SCENE_OWNER_TRAIL < SCENE_SHIP_COUNT ?
                SCENE_MODEL_VERTICES - 4 : inst->primitives;
            at+=inst->pose.head.bytes;
        }
        if (q>quads) quads=q;
        if (t>split) split=t;
        /* Five clipping planes add at most five vertices to a convex quad.
         * The Classic clipper emits up to four packets for those nine corners. */
        size_t worst=faces*4*sizeof(POLY_GT4);
        /* Star, three screen fans and two nozzle discs per live glow. */
        worst+=(4+3*8+2*12)*sizeof(POLY_G3)*__builtin_popcount(view->view.classic_flares);
        worst+=view->classic.grid_count*(16*sizeof(POLY_FT4)+4*sizeof(DR_MODE));
        if (view->view.classic_full) worst+=(view->effects_end-view->effects_first)*sizeof(POLY_FT4);
        if (view->view.classic_live || view->view.classic_full) {
            const size_t sprite=SDL_max(sizeof(POLY_FT4),sizeof(POLY_F4)+2*sizeof(DR_MODE));
            const size_t pool=(SCENE_PARTICLE_COUNT+SCENE_EVENT_CAPACITY)*sprite
                +SCENE_EVENT_CAPACITY*sizeof(LINE_F2)
                +SCENE_DEBRIS_COUNT*sizeof(LINE_G2)+SCENE_DEBRIS_TRAILS*sizeof(LINE_G4);
            worst+=view->view.classic_full ? 2*pool : pool;
        }
        if (view->view.classic_live) {
            worst+=48*sizeof(POLY_FT4)+4*SCENE_RACE_WEAPONS*sizeof(POLY_G3);
            worst+=SCENE_SHIP_COUNT*(4*sizeof(POLY_G3)+SCENE_ROAD_GLINTS*sizeof(POLY_FT4)
                                     +2*6*4*sizeof(POLY_G4));
        }
        if (worst>packets) packets=worst;
    }
    if (quads>p->nq) {
        size_t n=SDL_max(quads,p->nq*2);
        POLY_FT4 *q=realloc(p->quads,n*sizeof *q); if (!q) return false;
        p->quads=q;
        for(size_t i=p->nq;i<n;++i) {setPolyFT4(q+i);}
        p->nq=n;
    }
    if (split>p->nt) {
        size_t n=SDL_max(split,p->nt*2);
        POLY_FT3 *t=realloc(p->split,n*sizeof *t); if (!t) return false;
        p->split=t;
        for(size_t i=p->nt;i<n;++i) {setPolyFT3(t+i);}
        p->nt=n;
    }
    if (packets>p->bytes) {
        size_t n=SDL_max(packets,p->bytes*2);
        uint8_t *buf=realloc(p->packets,n); if (!buf) return false;
        p->packets=buf; p->bytes=n;
    }
    p->serial=s->draw_version; p->epoch=s->resource_epoch;
    return true;
}

/* Draw only into Classic's pages. Texture deltas can share a scanline
 * with the previous picture; copying whole rows would erase feedback. */
static void update_pages(ClassicPresent *p, const DecodedScene *s)
{
    if (!p->texture_version || p->texture_epoch != s->resource_epoch ||
        s->texture_version - p->texture_version > R_VRAM_LOG) {
        memcpy(p->pixels, s->vram, sizeof p->pixels);
    } else {
        for (uint64_t version=p->texture_version+1; version<=s->texture_version; ++version) {
            const RVramWrite *write=&s->vram_log[version % R_VRAM_LOG];
            for (unsigned row=write->first; row<write->end; ++row) {
                const unsigned at=row*SCENE_VRAM_W+write->x;
                memcpy(p->pixels+at, s->vram+at, write->width*sizeof *p->pixels);
            }
        }
    }
    p->texture_epoch=s->resource_epoch;
    p->texture_version=s->texture_version;
}

bool classic_present_picture(ClassicPresent **state,const DecodedScene *s,double blend, bool pal,
                             ColourMode mode,uint8_t *rgb,int width,int height,unsigned scale)
{
    if (!*state) {
        ClassicPresent *p=calloc(1,sizeof *p);
        if (!p) return false;
        if (!(p->circuit=classic_circuit_create())) {free(p);return false;}
        *state=p;
    }
    ClassicPresent *p=*state;
    if (!(s->field.head.flags & SCENE_FIELD_UI) && !prepare(p,s)) return false;
    if (!p->draw.retained || p->packet_epoch!=s->resource_epoch || p->packet_serial!=s->draw_version) {
        if (!classic_bind_packets(&p->draw.retained,&p->retained_cap,&s->classic.retained)) return false;
        p->packet_epoch=s->resource_epoch;
        p->packet_serial=s->draw_version;
    }
    const int16_t *rect=s->field.display;
    const size_t pixels=(size_t)width*height*scale*scale;
    if (scale>1 && pixels>p->scaled_pixels) {
        uint16_t *buf=realloc(p->scaled,pixels*sizeof *buf);
        if (!buf) return false;
        p->scaled=buf;
        p->scaled_pixels=pixels;
    }
    update_pages(p,s);
    p->x=rect[0];
    p->y=rect[1];
    classic_glow_sample(&p->glow,s,p->pixels,blend,pal);
    classic_raster_begin(p->pixels,mode);
    if (scale>1)
        classic_raster_scale(p->scaled,rgb,rect[0],rect[1],width,height,scale);
    for (unsigned v=0;v<s->view_count;++v) {
        Gte g={0}; ShipClipInput clip={0};
        ShipRenderer r={.gte=&g,.ot=p->ot,.shared=p->shared,.clip=&clip,.packets=p->packets,
            .quads=p->quads,.split=p->split,.triangle_workspace=&p->triangles,
            .depth_hook=classic_raster_depth};
        if (s->step_phase && s->step_phase==s->motion.phase &&
            !classic_bind_packets(&p->draw.step,&p->step_cap,&s->classic.step[v])) return false;
        classic_view_submit(p->circuit,&p->sky,s,v,blend,p->draw,&p->glow.view[v],&r);
        classic_submit_ot(p->ot+SCENE_CLASSIC_BUCKETS-1);
    }
    classic_raster_rgb(rgb,width*3,rect[0],rect[1],width,height);
    return true;
}

void classic_present_native(ClassicPresent *p,ColourMode mode,uint8_t *rgb,int width,int height)
{
    classic_raster_begin(p->pixels,mode);
    classic_raster_rgb(rgb,width*3,p->x,p->y,width,height);
}

void classic_present_free(ClassicPresent *p)
{
    if (!p) return;
    classic_circuit_free(p->circuit);
    free(p->scaled);
    free(p->draw.retained); free(p->draw.step);
    free(p->packets); free(p->quads); free(p->split); free(p);
}

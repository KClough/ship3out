#include "classic_sky.h"
#include "classic_camera.h"

void classic_sky_submit(ClassicSky *out, const DecodedScene *scene, unsigned v, double blend, ShipOrderingTag *bucket)
{
    const DecodedView *rv=scene->views+v;
    if (!rv->has_sky) return;
    const SceneSky *sky=&rv->sky;
    const SceneClassicSkyBank *bank=scene->classic.sky_bank;
    if (out->generation!=scene->generation || out->epoch!=scene->resource_epoch || out->cell!=sky->cell) {
        for (unsigned row=0; row<SCENE_SKY_ROWS; ++row) {
            const unsigned a=(sky->cell+row)&63, b=(a+1)&63;
            for (unsigned col=0; col<7; ++col) {
                POLY_G4 *g=&out->grid[row][col];
                setPolyG4(g);
                memcpy(&g->r0,bank->colors[a]+col,4); memcpy(&g->r1,bank->colors[a]+col+1,4);
                memcpy(&g->r2,bank->colors[b]+col,4); memcpy(&g->r3,bank->colors[b]+col+1,4);
                void *next=col<6 ? (void *)(g+1) : row+1<SCENE_SKY_ROWS ? (void *)out->grid[row+1] : (void *)out->rim;
                setaddr(g,next);
            }
            POLY_FT4 *p=out->rim+row;
            const SceneTextureTile *t=&bank->rim[a].tile;
            setPolyFT4(p); memcpy(&p->r0,&bank->rim[a].shade,4);
            p->tpage=t->tpage; p->clut=t->clut;
            memcpy(&p->u0,t->uv,2); memcpy(&p->u1,t->uv+1,2);
            memcpy(&p->u2,t->uv+2,2); memcpy(&p->u3,t->uv+3,2);
            if (row+1<SCENE_SKY_ROWS) setaddr(p,p+1);
        }
        out->cell=sky->cell; out->generation=scene->generation; out->epoch=scene->resource_epoch;
    }
    const SceneView *camera;
    SceneView scratch;
    double t=scene_camera_blend(scene,blend);
    const float *live=classic_sample_camera(scene,v,&t,&scratch,&camera);
    const SceneSky *old=!live && scene->previous && t<1 && scene->previous_views[v].has_sky ? &scene->previous_views[v].sky : NULL;
    float matrix[2][3][4];
    if (live) sky_live_camera(matrix[0],sky,camera,live);
    else sky_transform(matrix,sky,old,(float)t);
    const bool edge=old && old->cell!=sky->cell;
    uint32_t xy[SCENE_SKY_ROWS+1][10];
    for (unsigned e=0; e<=edge; ++e) {
        Gte g={0};
        for (unsigned a=0;a<3;++a) {
            for (unsigned j=0;j<3;++j) g.rt[a][j]=(int16_t)SDL_roundf(matrix[e][a][j]*4096);
            g.tr[a]=(int32_t)SDL_roundf(matrix[e][a][3]);
        }
        g.h=live ? camera->screen : sky->screen;
        g.ofx=(uint32_t)sky->geometry[0]<<16; g.ofy=(uint32_t)sky->geometry[1]<<16;
        for (unsigned row=0;row<=SCENE_SKY_ROWS;++row) {
            for (unsigned i=(!e && edge);i<(e ? 1u : 10u);++i) {
                if (i==8) { xy[row][8]=xy[row][7]; continue; }
                const int16_t *p=bank->vertices[row][i];
                gte_write_data(&g,0,(uint16_t)p[0]|(uint32_t)(uint16_t)p[1]<<16);
                gte_write_data(&g,1,(uint16_t)p[2]);
                gte_execute(&g,0x4a180001u);
                xy[row][i]=gte_read_data(&g,14);
            }
        }
    }
    for (unsigned row=0;row<SCENE_SKY_ROWS;++row) {
        const uint32_t *a=xy[row], *b=xy[row+1];
        for (unsigned col=0;col<7;++col) {
            POLY_G4 *g=&out->grid[row][col];
            memcpy(&g->x0,a+col,4); memcpy(&g->x1,a+col+1,4);
            memcpy(&g->x2,b+col,4); memcpy(&g->x3,b+col+1,4);
        }
        POLY_FT4 *p=out->rim+row;
        memcpy(&p->x0,a+8,4); memcpy(&p->x1,a+9,4);
        memcpy(&p->x2,b+8,4); memcpy(&p->x3,b+9,4);
    }
    out->rim[SCENE_SKY_ROWS-1].tag=bucket->tag;
    setaddr(bucket,out->grid[0]);
}

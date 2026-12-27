/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "circuit_resources.h"
#include "asset.h"
#include "scene_record.h"
#include "ship_abort.h"
#include <string.h>

#ifdef SHIP_DS_PACKED
#include "circuit_packed.h"

void ship_circuit_fix_triangles(ShipCircuitResources *resources, const ShipSceneModels *scene, s16 texture_base)
{
    ship_circuit_fix_packed(resources, scene, texture_base);
}

/* Keep the section in the archive allocation. Only the current face needs
 * native pointers; resolve these against the live (wave-deformed) points. */
static const ShipCircuitTriangle *unpack_triangle(const ShipCircuitBatch *batch, const u16 *p,
                                                  ShipCircuitTriangle *out)
{
    const Triangle *wire = (const Triangle *)(const void *)p;
    const unsigned kind = wire->flags >> 6;
    const u16 owner = wire->owner[0];
    const ShipCircuitResources *r = batch->resources;
    out->owner_index = owner;
    out->owner_frame = owner == UINT16_MAX ? NULL : (const u32 *)r->objects[owner];
    ShipRenderTriangle *t = &out->triangle;
    t->flags = wire->flags;
    t->visible = true;
    const u16 *material = p + stride[kind] - 5;
    t->texture = kind & 1 ? material[0] | ((u32)material[1] << 16) : UINT32_MAX;
    for (unsigned k = 0; k < 3; ++k) {
        t->point[k] = &r->circuit.points[wire->point[k]];
        const u8 *rgb = wire->rgb[kind & 2 ? k : 0];
        t->color[k] = (CVECTOR){rgb[0], rgb[1], rgb[2], 0};
        t->uv[k] = kind & 1 ? material[2+k] : 0;
    }
    return out;
}

const ShipCircuitTriangle *ship_circuit_triangle(const ShipCircuitBatch *batch, unsigned index,
                                                ShipCircuitTriangle *scratch)
{
    const u16 *p = batch->triangles;
    while (index--) p += stride[((const Triangle *)(const void *)p)->flags >> 6];
    return unpack_triangle(batch, p, scratch);
}
#else
void ship_circuit_fix_triangles(ShipCircuitResources *resources,const ShipSceneModels *scene,s16 texture_base)
{
 static const u8 strides[4]={14,24,20,30};Circuit *c=&resources->circuit;
 if(!resources->triangle_source)return;
 if((size_t)c->section_count>UINT32_MAX/sizeof(*resources->batches))abort();
 resources->batches=ship_heap_alloc_rear(ship_active_heap,c->section_count*sizeof(*resources->batches));if(!resources->batches)abort();
 u32 offset=0;
 for(s32 i=0;i<c->section_count;++i){
 if(offset>resources->triangle_bytes||resources->triangle_bytes-offset<2)abort();
 const u8 *group=resources->triangle_source+offset;u32 span=group[0],count=group[1];
 if(span<2||span>resources->triangle_bytes-offset||count>UINT32_MAX/sizeof(ShipCircuitTriangle))abort();
 ShipCircuitBatch *batch=&resources->batches[i];batch->count=count;
 batch->triangles=ship_heap_alloc_rear(ship_active_heap,count*sizeof(*batch->triangles));if(!batch->triangles)abort();
 u32 at=2;
 for(u32 j=0;j<count;++j){if(at>span||span-at<14)abort();const u8 *wire=group+at;u8 flags=wire[10];unsigned kind=flags>>6;
 if(strides[kind]>span-at)abort();
 ShipCircuitTriangle *out=&batch->triangles[j];memset(out,0,sizeof *out);
 out->owner_offset=ship_asset_u32(wire+6);
 if(out->owner_offset!=UINT32_MAX){for(size_t k=0;k<scene->owner_count;++k)if(scene->owners[k].wire_offset==out->owner_offset){out->owner_frame=(const u32 *)scene->owners[k].object;break;}if(!out->owner_frame)abort();}
 ShipRenderTriangle *t=&out->triangle;t->flags=flags;t->visible=true;t->texture=UINT32_MAX;
 for(unsigned k=0;k<3;++k){u16 index=ship_asset_u16(wire+k*2);if(index>=c->point_count)abort();t->point[k]=(const ShipTrackPoint *)&c->points[index];t->color[k]=(CVECTOR){wire[11],wire[12],wire[13],0};}
 if(kind&2)for(unsigned k=1;k<3;++k)t->color[k]=(CVECTOR){wire[11+k*3],wire[12+k*3],wire[13+k*3],0};
 if(kind&1){unsigned field=kind==1?14:20;s16 index=(s16)(ship_asset_u16(wire+field)+texture_base);
 const ShipTextureStore *textures=scene->textures;if(index<0||index>=textures->count||!textures->textures[index])abort();const QuadTextureResource *tex=textures->textures[index];
 u16 page=(flags&4)?GetTPage(tex->header.component_0_or_depth,1,tex->pixel_x,tex->pixel_y):tex->header.component_1_or_tpage;
 t->texture=((u32)tex->header.component_2_or_clut<<16)|page;s16 du=(s16)ship_asset_u16(tex->u_top_left),dv=(s16)ship_asset_u16(tex->v_top_left);
 for(unsigned k=0;k<3;++k)t->uv[k]=(u8)(wire[field+4+k*2]+du)|((u16)(u8)(wire[field+5+k*2]+dv)<<8);}
 if(scene->textures->mirror){const ShipTrackPoint *point=t->point[0];t->point[0]=t->point[1];t->point[1]=point;
 if(kind&2){CVECTOR rgb=t->color[0];t->color[0]=t->color[1];t->color[1]=rgb;}
 if(kind&1){u16 uv=t->uv[0];t->uv[0]=t->uv[1];t->uv[1]=uv;}}
 at+=strides[kind];}
 offset+=span;}
}
#endif

static bool owner_visible(const ShipCircuitTriangle *entry, u32 frame, const u32 *seen)
{
    if (!entry->owner_frame) return true;
    return seen ? ship_circuit_object_seen(seen, entry->owner_index) : *entry->owner_frame == frame;
}

#ifdef SHIP_DS3D
/* Nintendo DS: a section's triangles go to the geometry engine as one job,
 * kept as a display list until the geometry changes, relative to a point of the
 * section so they do not move with the camera. The hardware clips, so the
 * GTE path's subdivision is not needed. Triangles that belong to an object
 * show only on frames that object is drawn, and are sent one by one. */
#include "../ds3d.h"
#include "hw_cull.h"

#ifdef SHIP_DS
/* Depth is needed for ordering even after we know the box is visible.
 * Compute it first, rounding each corner exactly as the GTE does. The
 * translation is common, so only its contribution needs a 64-bit sum. */
__attribute__((section(".itcm.text.cull"), noinline))
bool hw_cull_small(const Gte *g, const int32_t t[3], const int32_t lo[3], const int32_t hi[3],
                   int32_t near, int32_t width, int32_t height, HwCullDepth *depth)
{
    const int32_t d0 = hi[0] - lo[0], d1 = hi[1] - lo[1], d2 = hi[2] - lo[2];
    const int32_t z0 = g->rt[2][0] * lo[0] + g->rt[2][1] * lo[1] + g->rt[2][2] * lo[2];
    const int32_t dz0 = g->rt[2][0] * d0, dz1 = g->rt[2][1] * d1, dz2 = g->rt[2][2] * d2;
    const int32_t z1 = z0 + dz0, z2 = z0 + dz1, z3 = z1 + dz1;
    const int32_t sum = (z0 >> 12) + (z1 >> 12) + (z2 >> 12) + (z3 >> 12) +
                        ((z0 + dz2) >> 12) + ((z1 + dz2) >> 12) + ((z2 + dz2) >> 12) + ((z3 + dz2) >> 12);
    const int32_t far_z = z0 + (dz0 > 0 ? dz0 : 0) + (dz1 > 0 ? dz1 : 0) + (dz2 > 0 ? dz2 : 0);
    const int32_t near_z = z0 + (z3 + dz2) - far_z;
    depth->zsum = (int64_t)t[2] * 8 + sum;
    depth->zmax = t[2] + (far_z >> 12);
    if (depth->zmax < near) return true;
    if (t[2] + (near_z >> 12) < near) return false;

    const int32_t x0 = g->rt[0][0] * lo[0] + g->rt[0][1] * lo[1] + g->rt[0][2] * lo[2];
    const int32_t y0 = g->rt[1][0] * lo[0] + g->rt[1][1] * lo[1] + g->rt[1][2] * lo[2];
    const int32_t dx0 = g->rt[0][0] * d0, dx1 = g->rt[0][1] * d1, dx2 = g->rt[0][2] * d2;
    const int32_t dy0 = g->rt[1][0] * d0, dy1 = g->rt[1][1] * d1, dy2 = g->rt[1][2] * d2;
    const int32_t t0 = t[0], t1 = t[1], t2 = t[2];
    const int32_t ox = g->ofx >> 16, oy = g->ofy >> 16, h = g->h;
    const int32_t right = width - ox + 1, left = -ox - 1, bottom = height - oy + 1, top = -oy - 1;
    unsigned common = 15;
    for (unsigned i = 0; i < 8; ++i) {
        const int32_t mx = x0 + (i & 1 ? dx0 : 0) + (i & 2 ? dx1 : 0) + (i & 4 ? dx2 : 0);
        const int32_t my = y0 + (i & 1 ? dy0 : 0) + (i & 2 ? dy1 : 0) + (i & 4 ? dy2 : 0);
        const int32_t mz = z0 + (i & 1 ? dz0 : 0) + (i & 2 ? dz1 : 0) + (i & 4 ? dz2 : 0);
        const int32_t z = t2 + (mz >> 12);
        const int64_t x = (int64_t)(t0 + (mx >> 12)) * h, y = (int64_t)(t1 + (my >> 12)) * h;
        common &= (unsigned)(x > (int64_t)right * z) | (unsigned)(x < (int64_t)left * z) << 1 |
                  (unsigned)(y > (int64_t)bottom * z) << 2 | (unsigned)(y < (int64_t)top * z) << 3;
        if (!common) return false;
    }
    return true;
}
#endif

typedef struct {
    Ds3dJob job;
    const ShipCircuitBatch *batch;
    u32 frame;
    const u32 *seen;
    int32_t org[3];
    const TrackView *view;
} BatchJob;
typedef struct { OT_TYPE head; uint32_t words[2]; BatchJob job; } BatchPacket;
typedef struct {
    const ShipCircuitBatch *batch;
    const void *triangles;
    int32_t lo[3], hi[3], org[3];
    uint32_t count, revision;
    bool fits;
} BatchBox;

SHIP_HOT static void hw_triangle(const ShipRenderTriangle *t, const int32_t org[3])
{
    const unsigned material = t->flags >> 6;
    Ds3dHwVertex v[3];
    for (unsigned i = 0; i < 3; ++i) {
        const ShipTrackPoint *p = t->point[i];
        v[i].x = (int16_t)((p->x - org[0]) >> 1);
        v[i].y = (int16_t)((p->y - org[1]) >> 1);
        v[i].z = (int16_t)((p->z - org[2]) >> 1);
        const CVECTOR *c = &t->color[material >= 2 ? i : 0];
        v[i].r = c->r; v[i].g = c->g; v[i].b = c->b;
        v[i].u = (uint8_t)t->uv[i]; v[i].v = (uint8_t)(t->uv[i] >> 8);
    }
    ds3d_hw_face(v, 3, ((material & 1) ? DS3D_TEXTURED : 0) | (material >= 2 ? DS3D_GOURAUD : 0) |
                 ((t->flags & 4) ? DS3D_SEMI : 0) | ((t->flags & 1) ? DS3D_CULL : 0),
                 (material & 1) ? (uint16_t)t->texture : 0, (material & 1) ? (uint16_t)(t->texture >> 16) : 0);
}

SHIP_HOT static void hw_batch_draw(const Ds3dJob *base)
{
    const BatchJob *job = (const BatchJob *)base;
    const ShipCircuitBatch *batch = job->batch;
    ds3d_world_begin(job->view, job->org);
    const uint32_t variant = 0xB0000000u | batch->count;
    const uint32_t revision = ship_scene_geometry_revision();
    if (!ds3d_list_call(batch->triangles, batch, 0, revision, variant)) {
        ds3d_list_record();
#ifdef SHIP_DS_PACKED
        const u16 *p = batch->triangles;
        for (unsigned i = 0; i < batch->count; ++i) {
            const Triangle *wire = (const Triangle *)(const void *)p;
            ShipCircuitTriangle scratch;
            if (wire->owner[0] == UINT16_MAX)
                hw_triangle(&unpack_triangle(batch, p, &scratch)->triangle, job->org);
            p += stride[wire->flags >> 6];
        }
#else
        for (unsigned i = 0; i < batch->count; ++i) {
            const ShipCircuitTriangle *e = &batch->triangles[i];
            if (!e->owner_frame && e->triangle.visible) hw_triangle(&e->triangle, job->org);
        }
#endif
        ds3d_list_finish(batch->triangles, batch->triangles, batch, 0, revision, variant);
    }
#ifdef SHIP_DS_PACKED
    if (!batch->has_owners) return;
    const u16 *p = batch->triangles;
    for (unsigned i = 0; i < batch->count; ++i) {
        const Triangle *wire = (const Triangle *)(const void *)p;
        const unsigned owner = wire->owner[0];
        if (owner != UINT16_MAX && (job->seen ? ship_circuit_object_seen(job->seen, owner)
                : ship_track_object_stamp(batch->resources->objects[owner]) == job->frame)) {
            ShipCircuitTriangle scratch;
            hw_triangle(&unpack_triangle(batch, p, &scratch)->triangle, job->org);
        }
        p += stride[wire->flags >> 6];
    }
#else
    for (unsigned i = 0; i < batch->count; ++i) {
        const ShipCircuitTriangle *e = &batch->triangles[i];
        if (e->owner_frame && owner_visible(e, job->frame, job->seen) && e->triangle.visible) hw_triangle(&e->triangle, job->org);
    }
#endif
}

SHIP_HOT static __attribute__((noinline)) bool hw_batch(const ShipCircuitBatch *batch, ShipRenderer *ctx, u32 frame, const u32 *seen)
{
    if (!batch->count) return true;
    static BatchBox boxes[128];
    static HwBoundsIndex bounds_index;
    BatchBox *b = &boxes[hw_bounds_slot(&bounds_index, batch)];
    const uint32_t revision = ship_scene_geometry_revision();
    if (b->batch != batch || b->triangles != batch->triangles || b->count != batch->count || b->revision != revision) {
        for (unsigned a = 0; a < 3; ++a) { b->lo[a] = INT32_MAX; b->hi[a] = INT32_MIN; }
#ifdef SHIP_DS_PACKED
        const u16 *words = batch->triangles;
#endif
        for (unsigned i = 0; i < batch->count; ++i) {
#ifdef SHIP_DS_PACKED
            const Triangle *wire = (const Triangle *)(const void *)words;
            words += stride[wire->flags >> 6];
#endif
            for (unsigned k = 0; k < 3; ++k) {
#ifdef SHIP_DS_PACKED
                const ShipTrackPoint *p = &batch->resources->circuit.points[wire->point[k]];
#else
                const ShipTrackPoint *p = batch->triangles[i].triangle.point[k];
#endif
                const int32_t w[3] = {p->x, p->y, p->z};
                for (unsigned a = 0; a < 3; ++a) {
                    if (w[a] < b->lo[a]) b->lo[a] = w[a];
                    if (w[a] > b->hi[a]) b->hi[a] = w[a];
                }
            }
        }
        b->batch = batch; b->triangles = batch->triangles; b->count = batch->count; b->revision = revision;
        b->fits = true;
        for (unsigned a = 0; a < 3; ++a) {
            b->org[a] = ds3d_world_origin((int32_t)(((int64_t)b->lo[a] + b->hi[a]) >> 1));
            if ((((int64_t)b->hi[a] - b->org[a]) >> 1) > INT16_MAX || (((int64_t)b->lo[a] - b->org[a]) >> 1) < INT16_MIN)
                b->fits = false;
        }
    }
    if (!b->fits) return false;
    const int32_t *org = b->org;
    int32_t lo[3], hi[3];
    for (unsigned a = 0; a < 3; ++a) {
        const int64_t l = ((int64_t)b->lo[a] + ctx->translation[a]) >> 1, h = ((int64_t)b->hi[a] + ctx->translation[a]) >> 1;
        if (l < INT16_MIN || h > INT16_MAX) return false; /* the GTE path wraps here; keep it */
        lo[a] = (int32_t)l; hi[a] = (int32_t)h;
    }
    Gte *g = ctx->gte;
    const int64_t t[3] = {g->tr[0], g->tr[1], g->tr[2]};
    HwCullDepth d;
    if (hw_cull_box(g, t, lo, hi, 64, ctx->width, ctx->height, &d)) return true;
    BatchPacket *packet = (BatchPacket *)(void *)ctx->packets;
    ctx->packets += sizeof *packet;
    packet->head.len = 2;
    packet->words[0] = 0xEF000000u;
    packet->words[1] = (uint32_t)(uintptr_t)&packet->job;
    BatchJob *job = &packet->job;
    job->job.draw = hw_batch_draw;
    job->batch = batch;
    job->frame = frame;
    job->seen = seen;
    memcpy(job->org, org, sizeof job->org);
    job->view = ship_renderer_track_view(ctx);
    const int32_t zsum = (int32_t)d.zsum;
    int32_t index = 20 + (((zsum >> 3) > 0 ? (zsum >> 3) : 0) * 4 >> 7);
    if (index > 1073) index = 1073;
    ship_renderer_link(&ctx->ot[index], packet);
    return true;
}
#endif

void ship_circuit_draw_batch(const ShipCircuitBatch *batch, ShipRenderer *renderer, u32 frame,
                             unsigned selector, const u32 *seen)
{
#ifdef SHIP_DS3D
    if (!ship_scene_check_projection() && hw_batch(batch, renderer, frame, seen)) return;
#endif
    /* The last visible triangle replaces base SXY and midpoint XYZ.
     * Subdivision can also write the other three SXYs, colours and UVs;
     * keep its depth/culling decisions, including partial material writes. */
    unsigned last = 0;
    if (renderer->scratch_only) {
        for (unsigned i = batch->count; i; --i) {
            ShipCircuitTriangle scratch;
            const ShipCircuitTriangle *entry = ship_circuit_triangle(batch, i - 1, &scratch);
            if (entry->triangle.visible && owner_visible(entry, frame, seen)) {
                last = i - 1;
                break;
            }
        }
    }
    const bool check = ship_scene_on && ship_scene_check_projection();
    for (unsigned i = 0; i < batch->count; ++i) {
        ShipCircuitTriangle scratch;
        const ShipCircuitTriangle *entry = ship_circuit_triangle(batch, i, &scratch);
        if (!owner_visible(entry, frame, seen)) continue;
        const ShipRenderTriangle *t = &entry->triangle;
        if (i < last && !renderer->triangle_workspace->subdivision[(selector << 2) | ((t->flags >> 4) & 3)]) {
            ship_renderer_triangle_load(renderer, t);
            continue;
        }
        const uint8_t *packet = check ? renderer->packets : NULL;
        ship_renderer_triangle(renderer, t, selector);
        if (!check || !t->visible) continue;

        {
            int32_t xyz[3][3];
            for (unsigned k = 0; k < 3; k++) {
                xyz[k][0] = t->point[k]->x;
                xyz[k][1] = t->point[k]->y;
                xyz[k][2] = t->point[k]->z;
            }
            const ShipTriangleWorkspace *work = renderer->triangle_workspace;
            const unsigned kind = t->flags >> 6;
            const unsigned level = work->subdivision[(selector << 2) | ((t->flags >> 4) & 3)];
            if (packet != renderer->packets && (gte_read_data(renderer->gte, 7) >> 5) >= 26 && !level) {
                static const size_t xy[4][3] = {
                    { offsetof(POLY_F3, x0), offsetof(POLY_F3, x1), offsetof(POLY_F3, x2) },
                    { offsetof(POLY_FT3, x0), offsetof(POLY_FT3, x1), offsetof(POLY_FT3, x2) },
                    { offsetof(POLY_G3, x0), offsetof(POLY_G3, x1), offsetof(POLY_G3, x2) },
                    { offsetof(POLY_GT3, x0), offsetof(POLY_GT3, x1), offsetof(POLY_GT3, x2) },
                };
                for (unsigned k = 0; k < 3; k++) {
                    uint32_t actual;
                    memcpy(&actual, packet + xy[kind][k], sizeof actual);
                    ship_scene_world_projection(xyz[work->indices[k]], actual, "circuit packet");
                }
            } else {
                for (unsigned k = 0; k < 3; k++)
                    ship_scene_world_projection(xyz[k], work->vertex[k].sxy, "circuit batch");
            }
        }
    }
}

SceneDraw ship_circuit_triangle_material(const ShipRenderTriangle *t)
{
    SceneDraw draw = { .corners = 3, .tpage = (uint16_t)t->texture, .clut = (uint16_t)(t->texture >> 16),
        .flags = (t->flags & 64 ? SCENE_DRAW_TEXTURED : 0) | (t->flags & 4 ? SCENE_DRAW_SEMI : 0)
               | (t->flags & 1 ? SCENE_DRAW_CULL : 0) };
    for (unsigned k = 0; k < 3; ++k) {
        draw.uv[k] = t->uv[k];
        memcpy(draw.color[k], &t->color[t->flags & 128 ? k : 0], 3);
    }
    return draw;
}

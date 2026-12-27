#include "include/scenery.h"
#include <libgpu.h>
#include "model_winding.h"
#include "ship_abort.h"
#include "track_object.h"

const PsxMaterial *psx_materials;
const u32 *psx_colors;

#ifdef SHIP_PSX
PsxSceneryView psx_scenery_view(const ShipRenderer *renderer, const MATRIX *rotation)
{
    /* The unscaled X and Z rows must each stretch a sphere by at most
     * 9/8. Interpolated cameras need not be orthonormal. */
    for (unsigned i = 0; i <= 2; i += 2) {
        const s16 *r = rotation->m[i];
        if ((u32)(r[0]*r[0]) + r[1]*r[1] + r[2]*r[2] > 4608u*4608)
            return (PsxSceneryView){0};
    }
    const int center = (s32)gte_read_ctrl(renderer->gte, 24) >> 16;
    const int right = renderer->width - center;
    const int screen = (u16)gte_read_ctrl(renderer->gte, 26);
    if (screen > 4096 || center < 0 || right < 0 || renderer->width > 1023)
        return (PsxSceneryView){0};
    return (PsxSceneryView){screen, (center > right ? center : right) + 4};
}

bool psx_scenery_outside(Gte *gte, const PsxSceneryView *view, ShipModelSettings *settings, unsigned units)
{
    const int32_t *offset = settings->translation;
    /* Half-scale and narrow exactly like the real vertex pipeline. If
     * any vertex could cross an input wrap, the sphere is not valid. */
    const int x = (s16)(offset[0] >> 1), y = (s16)(offset[1] >> 1), z = (s16)(offset[2] >> 1);
    const int extent = units * 64;
    if (!units || x < -32768 + extent || x > 32767 - extent ||
        y < -32768 + extent || y > 32767 - extent ||
        z < -32768 + extent || z > 32767 - extent) return false;
    ship_gte_vector(gte, 0, x, y, z);
    gte_execute(gte, SHIP_GTE_RTV0TR);
    /* Cover input halving and MAC rounding as well as the row norm. */
    const int radius = units * 72 + 3;
    const int cx = (s32)gte_read_data(gte, 25);
    const int far = (s32)gte_read_data(gte, 27) + radius;
    /* Stored scenery depths are doubled and truncated to a halfword.
     * A sphere crossing 32768 can be near again after that truncation. */
    settings->above_near = far - 2 * radius >= 850 && far < 32768;
    int side = (cx < 0 ? -cx : cx) - radius;
    if (side > 32767) side = 32767;
    /* Saturated SZ uses 0..65535. The reciprocal can undershoot by
     * < 2 pixels at full IR range; allow for pixel/offset rounding too. */
    const int depth = far < 0 ? 0 : far > 65535 ? 65535 : far;
    return side > view->limit && side * view->screen > depth * view->limit;
}
#endif

ObjectHeader *psx_load_scenery(ShipSceneModels *scene)
{
    _Static_assert(sizeof(TrackObject) == 52 && sizeof(PsxMaterial) == 12, "PSX scenery layout");
    ShipTextureStore *textures = scene->textures;
    u32 *bank = ship_archive_entry(1);
    u8 *end = (u8 *)bank + ship_archive_entry_size();
    scene->owner_count = bank[0];
    PsxMaterial *materials = (PsxMaterial *)(bank + 3);
    psx_materials = materials;
    psx_colors = (const u32 *)(materials + bank[1]);
    u8 *p = (u8 *)(psx_colors + bank[2]);
    for (u32 i = 0; i < bank[1]; ++i) {
        PsxMaterial *m = &materials[i];
        int index = (s16)(scene->texture_base + (s16)m->clut);
        if (index < 0 || index >= textures->count || !textures->textures[index]) abort();
        const QuadTextureResource *tex = textures->textures[index];
        unsigned corners = m->page >> 8;
        m->clut = tex->header.component_2_or_clut;
        m->page = (m->page & 4) ? GetTPage(tex->header.component_0_or_depth, 1, tex->pixel_x, tex->pixel_y)
                                : tex->header.component_1_or_tpage;
        for (unsigned j = 0; j < corners; ++j) {
            u16 uv = m->uv[j];
            m->uv[j] = (u8)(uv + tex->u_top_left[0]) | ((u16)(u8)((uv >> 8) + tex->v_top_left[0]) << 8);
        }
        if (textures->mirror) {
            if (corners == 3) {
                u16 tmp = m->uv[0]; m->uv[0] = m->uv[2]; m->uv[2] = tmp;
            } else {
                for (unsigned j = 0; j < 4; j += 2) {
                    u16 tmp = m->uv[j]; m->uv[j] = m->uv[j+1]; m->uv[j+1] = tmp;
                }
            }
        }
#ifdef SHIP_PSX
        const u32 first = m->uv[0] | ((u32)m->clut << 16);
        const u32 second = m->uv[1] | ((u32)m->page << 16);
        m->packet[0] = first;
        m->packet[1] = second;
#endif
    }
    ObjectHeader *head = (ObjectHeader *)p;
    for (unsigned i = 0; i < scene->owner_count; ++i) {
        TrackObject *obj = (TrackObject *)p;
        ObjectHeader *node = (ObjectHeader *)p;
        unsigned vertices = (obj->list.vertex_count + 2) & ~1;
        unsigned color_bytes = p[offsetof(VariableRecordList, table)] ? vertices * 2 : 0;
        p += sizeof *obj;
        obj->list.table = (VariableRecordTableEntry *)p;
        p += vertices * 6 + color_bytes;
        obj->list.records = (VariableRecord *)p;
        if (textures->mirror) {
            obj->x = (s32)(0u - (u32)obj->x);
            ship_model_reverse_vertices(node);
        }
        for (int j = 0; j < obj->list.count; ++j) {
            unsigned kind = p[0];
            if (textures->mirror) {
                if ((kind - 1) & 2) ship_winding_swap4(p + 4);
                else ship_winding_swap3(p + 4);
                /* Shared colours follow the swapped indices automatically. */
                if (!(p[1] & PSX_VERTEX_COLORS)) {
                    u16 *c = (u16 *)(p + 8);
                    if (kind == 6) {
                        u16 tmp = c[0]; c[0] = c[2]; c[2] = tmp;
                    } else if (kind == 8) {
                        for (unsigned k = 0; k < 4; k += 2) {
                            u16 tmp = c[k]; c[k] = c[k+1]; c[k+1] = tmp;
                        }
                    }
                }
            }
            p += psx_face_bytes(kind, p[1]);
        }
        node->next = i + 1 < scene->owner_count ? (ObjectHeader *)p : NULL;
    }
    if (p != end) abort();
    ship_archive_next();
    return head;
}

/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "model_loader.h"
#include "file_io.h"
#include "asset.h"
#include <libgpu.h>
#include "track_object.h"
#include <stddef.h>
#include "ship_abort.h"
#include <string.h>

_Static_assert(offsetof(TrackObject, list) == offsetof(ObjectHeader, list), "native bare object records");
_Static_assert(offsetof(TrackObject, view) == offsetof(ObjectHeader, transform), "native bare object transform");
_Static_assert(offsetof(TrackObject, next) == offsetof(ObjectHeader, next), "native bare object link");
_Static_assert(offsetof(TrackObject, x) == sizeof(ObjectHeader), "native bare object translation");

static _Noreturn void model_error(const char *reason, const char *name)
{
    fprintf(stderr, "model: %s%s%s\n", reason, name ? ": " : "", name ? name : "");
    abort();
}
typedef struct { const u8 *cursor, *end; } ModelInput;
static const u8 *model_take(ModelInput *input, size_t bytes)
{
    if (bytes > (size_t)(input->end - input->cursor)) model_error("truncated object stream", NULL);
    const u8 *result = input->cursor;
    input->cursor += bytes;
    return result;
}
static void model_transform(TransformObject *node, const u8 *wire, const ShipEventModelFormat *event)
{
    MATRIX *local = (MATRIX *)node;
    MATRIX *cached = (MATRIX *)node->cached_transform;
    for (unsigned row = 0; row < 3; ++row) {
        for (unsigned col = 0; col < 3; ++col) {
            unsigned offset = (row * 3 + col) * 2;
            local->m[row][col] = (s16)ship_asset_be16(wire + offset);
            /* The ordinary model dialect leaves cached rotation unswapped. */
            cached->m[row][col] = (s16)(event ? ship_asset_be16(wire + 32 + offset) : ship_asset_u16(wire + 32 + offset));
        }
        local->t[row] = (s32)ship_asset_be32(wire + 20 + row * 4);
        cached->t[row] = (s32)ship_asset_be32(wire + 52 + row * 4);
    }
    memmove(node->local_basis_pad, wire + 18, 2);
    memmove(node->cached_transform + 18, wire + 50, 2);
    node->transform_dirty = (s16)ship_asset_be16(wire + 64);
    memmove(node->dirty_pad, wire + 66, 2);
    if (!event && ship_asset_u32(wire + 68)) model_error("unrelocated transform parent", NULL);
    node->parent = event ? event->parent : NULL;
    node->unknown_48 = (s32)ship_asset_u32(wire + 72);
    node->unknown_4c = (s32)ship_asset_u32(wire + 76);
}
static void model_primitive(const ShipModelLoader *loader, u8 *out, const u8 *wire,
                            unsigned kind, s16 texture_base, const ShipEventModelFormat *event)
{
    if (kind == 10 || kind == 11) {
        for (unsigned offset = 2; offset < 8; offset += 2)
            ship_asset_put16(out + offset, ship_asset_be16(wire + offset));
        ship_asset_put16(out + 8, (u16)(ship_asset_be16(wire + 8) + texture_base));
        return;
    }
    if (kind & 1) return;
    unsigned texture_offset = kind == 6 ? 10 : 2;
    s16 index = (s16)(ship_asset_be16(wire + texture_offset) + texture_base);
    if (index < 0 || (size_t)index >= loader->texture_count || !loader->textures[index])
        model_error("texture index outside the live descriptor table", NULL);
    const QuadTextureResource *texture = loader->textures[index];
    unsigned uv_offset = kind == 6 ? 4 : 8;
    unsigned uv_bytes = kind == 2 || kind == 6 ? 6 : 8;
    s16 du = (s16)ship_asset_u16(texture->u_top_left);
    s16 dv = (s16)ship_asset_u16(texture->v_top_left);
    u16 page = texture->header.component_1_or_tpage;
    if (!event && (wire[1] & 0x1c)) {
        out[1] = (wire[1] & 3) | 4;
        page = GetTPage(texture->header.component_0_or_depth, 1, texture->pixel_x, texture->pixel_y);
    }
    if (event && kind == 6) {
        if (index == event->current_a) out[15] = 0x43;
        else if (index == event->current_b) out[15] = 0x84;
    }
    if (kind != 6) ship_asset_put16(out + 2, (u16)index);
    ship_asset_put16(out + (kind == 6 ? 10 : 4), texture->header.component_2_or_clut);
    ship_asset_put16(out + (kind == 6 ? 2 : 6), page);
    for (unsigned i = 0; i < uv_bytes; ++i)
        out[uv_offset + i] = (u8)(wire[uv_offset + i] + ((i & 1) ? dv : du));
}
static void model_reserve(size_t *used, size_t bytes)
{
    if (bytes > UINT32_MAX - *used) model_error("native object arena exceeds allocator width", NULL);
    *used += bytes;
}
/* One structural walk serves sizing and population. Wire strides are never
 * sizeof(native object); only destination offsets use native alignment/layout. */
static bool model_decode(const ShipModelLoader *loader, const u8 *source, u32 length,
                         s16 texture_base, u8 *destination, size_t *allocation,
                         const ShipEventModelFormat *event, u32 *consumed)
{
    static const u8 strides[12] = {0,12,24,12,24,20,28,24,36,0,14,14};
    ModelInput input = {source, source + length};
    size_t used = 0;
    ObjectHeader *previous = NULL;
    while (input.cursor < input.end) {
        const u8 *header = model_take(&input, 40);
        s16 count = (s16)ship_asset_be16(header + 18);
        unsigned vertices = (header[16] + 2) & ~1u;
        bool bare_relocated = ship_asset_u32(header + 32) != 0;
        model_reserve(&used, (0u - used) & (_Alignof(ObjectHeader) - 1));
        ObjectHeader *object = destination ? (ObjectHeader *)(destination + used) : NULL;
        model_reserve(&used, sizeof(ObjectHeader));
        if (object) {
            memmove(object->list.name, header, 16);
            object->list.vertex_count = header[16]; object->list.unknown_11 = header[17];
            object->list.count = count; object->list.xz_radius = (s32)ship_asset_be32(header + 20);
            object->transform = NULL; object->next = NULL;
            if (previous) previous->next = object;
            previous = object;
        }
        if (loader->embedded_transform) {
            const u8 *wire = model_take(&input, 80);
            if (object) {
                object->transform = (TransformObject *)(destination + used);
                model_transform(object->transform, wire, event);
            }
            model_reserve(&used, sizeof(TransformObject));
        } else {
            const u8 *wire = model_take(&input, 12);
            if (object) {
                if (bare_relocated) model_error("unrelocated bare transform", NULL);
                s32 *translation = (s32 *)(object + 1);
                for (unsigned i = 0; i < 3; ++i) {
                    u32 value = ship_asset_be32(wire + i * 4);
                    if (!i && loader->mirror_x) value = 0u - value;
                    translation[i] = (s32)value;
                }
            }
            model_reserve(&used, sizeof(TrackObject) - sizeof(ObjectHeader));
        }
        const u8 *table = model_take(&input, vertices * 6);
        if (object) {
            object->list.table = (VariableRecordTableEntry *)(destination + used);
            for (unsigned i = 0; i < vertices; ++i) {
                VariableRecordTableEntry *entry = &object->list.table[i];
                entry->component_0_or_depth = (s16)ship_asset_be16(table + i * 6);
                entry->component_1_or_tpage = (s16)ship_asset_be16(table + i * 6 + 2);
                entry->component_2_or_clut = (s16)ship_asset_be16(table + i * 6 + 4);
            }
        }
        model_reserve(&used, vertices * 6);
        if (object) object->list.records = (VariableRecord *)(destination + used);
        for (s32 i = 0; i < count; ++i) {
            const u8 *wire = model_take(&input, 1);
            unsigned kind = wire[0];
            if (kind >= sizeof strides || !strides[kind]) return false;
            model_take(&input, strides[kind] - 1);
            if (object) {
                memmove(destination + used, wire, strides[kind]);
                model_primitive(loader, destination + used, wire, kind, texture_base, event);
            }
            model_reserve(&used, strides[kind]);
        }
        if (consumed) break;
    }
    if (consumed) *consumed = (u32)(input.cursor - source);
    *allocation = used;
    return true;
}
bool ship_model_decode_object(const ShipModelLoader *loader, const u8 *source,
                              u32 length, s16 texture_base, const ShipEventModelFormat *event,
                              void *destination, size_t *allocation, u32 *consumed)
{
    return model_decode(loader, source, length, texture_base, destination, allocation, event, consumed);
}
ObjectHeader *ship_model_load(const ShipModelLoader *loader, const u8 *buffer,
                             u32 buffer_size, s32 wad_style, const char *name,
                             s16 texture_base, s32 *length)
{
    for (;;) {
        const u8 *source = NULL;
        heap_blk *raw_heap = NULL;
        heap_blk *result_heap = ship_active_heap;
        if (name) {
            *length = (s32)ship_file_size(loader->files, name);
            if (*length <= 0) model_error("file not found", name);
            raw_heap = ship_active_heap;
            source = ship_heap_alloc_rear(raw_heap, (u32)*length);
            if (!source) model_error("no memory for file", name);
            if (ship_read_file(loader->files, name, (void *)source) != (u32)*length)
                model_error("file read failed", name);
        }
        if (wad_style) model_error("unsupported WAD style", name);
        if (buffer) {
            if (raw_heap) ship_heap_free(raw_heap, (uintptr_t)source);
            raw_heap = NULL; source = buffer; *length = (s32)buffer_size;
        } else if (!source) {
            source = ship_archive_entry(1); raw_heap = result_heap = ship_temp_heap;
            *length = (s32)ship_archive_entry_size(); ship_archive_next();
        }
        size_t bytes;
        if (!model_decode(loader, source, (u32)*length, texture_base, NULL, &bytes, NULL, NULL)) {
            if (raw_heap) ship_heap_free(raw_heap, (uintptr_t)source);
            continue; /* Retail check_prim frees/restarts, including archive advance. */
        }
        if (bytes > UINT32_MAX) model_error("native allocation exceeds game heap counts", name);
        /* No native record is smaller than its wire record, so equal sizes mean
         * every offset matches; decode the owned buffer in place as retail does. */
        u8 *output = raw_heap && bytes == (u32)*length ? (u8 *)source : ship_heap_alloc_rear(result_heap, (u32)bytes);
        if (!output) model_error("no memory for native objects", name);
        if (!model_decode(loader, source, (u32)*length, texture_base, output, &bytes, NULL, NULL)) abort();
        if (raw_heap && output != source) ship_heap_free(raw_heap, (uintptr_t)source);
        return (ObjectHeader *)output;
    }
}

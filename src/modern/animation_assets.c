/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "animation_assets.h"
#include "bios_libc.h"
#include "asset.h"
#include "model_winding.h"
#include "transform_ops.h"
#include "event_data.h"
#include "ship_abort.h"
#include <string.h>


static void animation_mirror(ObjectHeader *object, const ShipTextureStore *textures, u8 track)
{
    static const u8 strides[12] = {0,12,24,12,24,20,28,24,36,0,14,14};
    u8 *mirrored[36]; unsigned count = 0;
    if (textures->mirror) {
        TransformObject *node = object->transform;
        node->local_tx = (s32)(0u - (u32)node->local_tx);
        MATRIX *cached = (MATRIX *)node->cached_transform;
        cached->t[0] = (s32)(0u - (u32)cached->t[0]);
        ship_model_reverse_vertices(object);
    }
    u8 *record = (u8 *)object->list.records;
    for (s32 i = 0; i < object->list.count; ++i) {
        unsigned kind = record[0];
        if (textures->mirror) {
            ship_model_reverse_primitive(record, true);
            if (kind == 8 && (ship_asset_u16(record + 6) == 0x120 || ship_asset_u16(record + 6) == 0x124)) {
                if (count >= 36) abort();
                mirrored[count++] = record;
            }
        }
        if (kind == 2 && !textures->mirror) ship_winding_swap_uv3(record); /* Intrinsic event FT3 UV order. */
        record += strides[kind];
    }
    s32 balance = 0;
    for (unsigned i = 0; i < count; ++i) {
        s16 index = (s16)ship_asset_u16(mirrored[i] + 2);
        if (index == textures->current_a) --balance;
        if (index == textures->current_b) ++balance;
    }
    if (track == 6) balance = 0;
    for (unsigned i = 0; i < count; ++i) {
        u8 *record = mirrored[i];
        if (!balance) {
            for (unsigned j = 0; j < 4; ++j) record[8 + j * 2] = 255 - record[8 + j * 2];
            s16 index = (s16)ship_asset_u16(record + 2);
            ship_asset_put16(record + 2, index == textures->current_a ? textures->current_b : textures->current_a);
        } else {
            u8 a = record[8], b = record[10]; record[8] = record[12]; record[10] = record[14];
            record[12] = a; record[14] = b;
        }
    }
}
static u32 animation_tag(const u8 *data, u32 length, u32 offset)
{
    if (offset > length || length - offset < 4) abort();
    return ship_asset_be32(data + offset);
}
static u32 animation_length(const u8 *data, u32 length, u32 offset)
{
    s16 bytes = (s16)animation_tag(data, length, offset);
    if (bytes < 0 || (u32)bytes > length - offset - 4) abort();
    return (u32)bytes;
}
void ship_animations_load(ShipAnimationAssets *assets, const ShipTextureStore *textures,
                          heap_blk *heap, const u8 *data, u8 *home, u32 length,
                          TransformObject *parent, s16 texture_base, bool keep_copy)
{
    ShipModelLoader loader = {.textures = (const QuadTextureResource *const *)textures->textures,
        .texture_count = (u16)textures->count, .embedded_transform = 1};
    ShipEventModelFormat format = {parent, textures->current_a, textures->current_b};
    size_t total = 0, objects = 0, scripts = 0;
    u32 first_object = length, first_anim = length;
    bool measuring_child = false, in_place = !home;
    if (home && (uintptr_t)home < (uintptr_t)data + length && (uintptr_t)data < (uintptr_t)home + length)
        abort();
    for (u32 offset = 0; offset < length;) {
        u32 tag = animation_tag(data, length, offset); offset += 4;
        if (tag == 0x4f424a43 && first_object == length) first_object = offset;
        if (tag == 0x414e494d && first_anim == length) first_anim = offset - 4;
        if (tag == 0x4f424a43) {
            size_t bytes; u32 consumed;
            if (!ship_model_decode_object(&loader, data + offset, length - offset, texture_base,
                                           &format, NULL, &bytes, &consumed)) abort();
            if (total > UINT32_MAX - (_Alignof(ObjectHeader) - 1)) abort();
            total = (total + _Alignof(ObjectHeader) - 1) & ~(_Alignof(ObjectHeader) - 1);
            if (bytes > UINT32_MAX - total) abort();
            if (bytes != consumed || (uintptr_t)(data + offset) % _Alignof(ObjectHeader)) in_place = false;
            total += bytes; offset += consumed;
            ++objects;
            if (!measuring_child) ++scripts;
        } else if (tag == 0x414e494d) offset += 4 + animation_length(data, length, offset);
        else if (tag == 0x43484c44) measuring_child = true;
    }
    if (assets->prepare) assets->prepare(assets, objects, scripts, keep_copy);
    if (scripts > assets->capacity || (keep_copy && objects > assets->copy_capacity)) abort();
    /* Retail decodes in place. Without home, objects whose native layout equals
     * the wire decode in place in data; otherwise they reuse the home copy's
     * object bytes when they fit before its first stream (the droid's 32-bit
     * layout does). */
    assets->objects = NULL;
    if (in_place && objects) assets->objects = (u8 *)data + first_object;
    if (home && first_object < first_anim) {
        uintptr_t at = ((uintptr_t)home + first_object + _Alignof(ObjectHeader) - 1) &
                       ~(uintptr_t)(_Alignof(ObjectHeader) - 1);
        if (at - (uintptr_t)home <= first_anim && total <= first_anim - (at - (uintptr_t)home))
            assets->objects = (void *)at;
    }
    if (!in_place) {
        if (!assets->objects) assets->objects = ship_heap_alloc_rear(heap, total);
        if (!assets->objects) abort();
    }
    const u8 *streams = home ? home : data;
    assets->object_bytes = total; assets->source = streams; assets->source_bytes = length;
    assets->count = 0; assets->texture_base = texture_base;
    /* 800e5ca0 clears the updating flag: restore skips a scene not yet dispatched. */
    event_updates_active = 0;
    assets->timer = 0; assets->pending = 0; assets->copy_count = 0;
    EventScript *script = NULL;
    unsigned child = 0, bad_chunks = 0, channel = 0, curly = 0;
    size_t used = 0;
    for (u32 offset = 0; offset < length;) {
        u32 tag = animation_tag(data, length, offset); offset += 4;
        if (tag == 0x4f424a43) {
            used = (used + _Alignof(ObjectHeader) - 1) & ~(_Alignof(ObjectHeader) - 1);
            ObjectHeader *object = in_place ? (ObjectHeader *)((u8 *)data + offset) :
                                              (ObjectHeader *)((u8 *)assets->objects + used);
            size_t bytes; u32 consumed;
            if (!ship_model_decode_object(&loader, data + offset, length - offset, texture_base,
                                           &format, object, &bytes, &consumed)) abort();
            offset += consumed; used += bytes;
            curly = ship_bios_strncmp(object->list.name, "CURLYSTART", 10) == 0;
            animation_mirror(object, textures, assets->track_index);
            if (!child) {
                if (assets->count < 0 || (size_t)assets->count >= assets->capacity) abort();
                script = &assets->scripts[assets->count++];
                script->obj = object; script->unknown_70 = 0; script->flags = curly ? 1 : 0;
                if (curly) ship_object_recolour(&object->list, assets->recolour);
                ship_matrix_copy((MATRIX *)object->transform, &script->base);
            }
            if (!script) abort();
            for (unsigned i = 0; i < 6; ++i) script->active[i] = 0;
            channel = 0;
            if (keep_copy) {
                if (assets->copy_count >= assets->copy_capacity) abort();
                ShipAnimationCopy *copy = &assets->copies[assets->copy_count++];
                copy->native_bytes = bytes; copy->wire_bytes = consumed; copy->state->last[0] = consumed;
                copy->state->obj = ship_heap_alloc_rear(ship_temp_heap, bytes);
                if (!copy->state->obj) abort();
                memcpy(copy->state->obj, script->obj, bytes); /* Retail's deliberately shallow interior pointers. */
                ship_matrix_copy(&script->matrix[0], &copy->state->matrix[0]);
                ship_matrix_copy(&script->matrix[1], &copy->state->matrix[1]);
                ship_matrix_copy(&script->base, &copy->state->base);
            }
        } else if (tag == 0x43484c44) child = 1;
        else if (tag == 0x414e494d) {
            if (!script) abort();
            u32 bytes = animation_length(data, length, offset); offset += 4;
            script->active[channel] = bytes; script->stream[channel] = streams + offset; offset += bytes;
            script->pos[channel] = 0; script->last[channel] = curly ? 0xcf8 : 0; script->counter[channel] = 0;
            channel = (channel + 1) % 6;
        } else if (++bad_chunks >= 6) abort(); /* Includes the retail SIBL tag path. */
    }
}

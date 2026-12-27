/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "scene_models.h"
#include "model_winding.h"
#include "ship_abort.h"
#ifdef SHIP_DS3D
#include "../ds3d.h"
#endif
#if defined(SHIP_PSX) || defined(SHIP_DS_PACKED)
#include "../psx/include/scenery.h"
#endif

ObjectHeader *ship_scene_load_models(ShipSceneModels *scene, ObjectHeader **objects,
                                     size_t capacity, s16 *count, TransformObject *parent)
{
    if (*count < 0 || (size_t)*count >= capacity || *count == INT16_MAX) abort();
    s16 first = *count;
    ShipTextureStore *textures = scene->textures;
    textures->current_a = textures->current_b = -1;
    scene->texture_base = textures->count;
    ship_texture_unpack(scene->batch, ship_archive_entry(0));
#ifdef SHIP_DS3D
    for (s32 i = 0; i < scene->batch->count; ++i)
        ship_texture_ds_cutout(scene->batch->images[i], true);
#endif
    ship_texture_publish(textures, scene->batch); ship_archive_next();
    scene->embedded_transform = 0;
#if defined(SHIP_PSX) || defined(SHIP_DS_PACKED)
    objects[(*count)++] = psx_load_scenery(scene);
#ifdef SHIP_DS3D
    ++ds3d_scenery_revision;
#endif
#else
    ShipModelLoader loader = {.textures = (const QuadTextureResource *const *)textures->textures,
        .texture_count = (u16)textures->count, .mirror_x = textures->mirror};
    s32 length;
    objects[(*count)++] = ship_model_load(&loader, NULL, 0, 0, NULL, scene->texture_base, &length);
#endif
    scene->embedded_transform = 1;
    for (s32 i = 0; i < *count; ++i)
        for (ObjectHeader *object = objects[i]; object; object = object->next) {
            object->transform = &scene->root; scene->root.parent = parent;
        }
    scene->root.local_m00 = 0x4000;
    scene->root.local_m01 = scene->root.local_m02 = scene->root.local_m10 = 0;
    scene->root.local_m12 = scene->root.local_m20 = scene->root.local_m21 = 0;
    const u8 *data = ship_archive_entry(1); u32 size = ship_archive_entry_size();
    ship_animations_load(scene->animations, textures, ship_temp_heap, data, NULL, size, parent, scene->texture_base, true);
    ship_archive_next();
#if !defined(SHIP_PSX) && !defined(SHIP_DS_PACKED)
    static const u8 strides[12] = {0,12,24,12,24,20,28,24,36,0,14,14};
    if (textures->mirror)
        for (s32 i = 0; i < *count; ++i)
            for (ObjectHeader *object = objects[i]; object; object = object->next) {
                ship_model_reverse_vertices(object);
                u8 *record = (u8 *)object->list.records;
                for (s32 j = 0; j < object->list.count; ++j) {
                    ship_model_reverse_primitive(record, false); record += strides[record[0]];
                }
            }
    scene->owner_count = 0;
    if (!scene->owners) {
        size_t total = 0;
        for (ObjectHeader *object = objects[first]; object; object = object->next) ++total;
        if (total > UINT32_MAX / sizeof *scene->owners) abort();
        scene->owners = ship_heap_alloc_rear(ship_temp_heap, total * sizeof *scene->owners);
        if (!scene->owners) abort();
        scene->owner_capacity = total;
    }
    u32 offset = 0;
    for (ObjectHeader *object = objects[first]; object; object = object->next) {
        if (scene->owner_count >= scene->owner_capacity) abort();
        scene->owners[scene->owner_count++] = (ShipModelWireOwner){offset, object};
        u32 span = 40 + 12 + (((u32)object->list.vertex_count + 2) & ~1u) * 6;
        const u8 *record = (const u8 *)object->list.records;
        for (s32 i = 0; i < object->list.count; ++i) { span += strides[record[0]]; record += strides[record[0]]; }
        if (span > UINT32_MAX - offset) abort();
        offset += span;
    }
    if (offset != (u32)length) abort();
#endif
    return objects[first];
}

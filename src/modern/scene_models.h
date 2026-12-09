#ifndef SHIP_MODERN_SCENE_MODELS_H
#define SHIP_MODERN_SCENE_MODELS_H
#include "animation_assets.h"

typedef struct {
    u32 wire_offset;
    ObjectHeader *object;
} ShipModelWireOwner;

typedef struct {
    ShipTextureStore *textures;
    ShipTextureBatch *batch;
    ShipAnimationAssets *animations;
    TransformObject root;
    s16 texture_base;
    u8 embedded_transform;
    ShipModelWireOwner *owners;
    size_t owner_capacity, owner_count;
} ShipSceneModels;

/* Consumes texture bank, bare model list, and animation stream in reverse TOC
 * order, as 801109bc. The root lives in context, not a temporary stack frame.
 * Native owner entries associate fixed packed offsets with real object heads;
 * circuit visibility never stores a host pointer in a serialized halfword pair.
 * Added model heads and animation source/arena/copies belong to the temp heap.
 * A NULL owners pointer allocates exactly the loaded chain's owner count in
 * that heap; a supplied array must fit it. Previous heads are retained,
 * rebound and mirrored just as in retail. */
ObjectHeader *ship_scene_load_models(ShipSceneModels *scene, ObjectHeader **objects,
                                     size_t capacity, s16 *count, TransformObject *parent);
#endif

#ifndef SHIP_MODERN_ANIMATION_ASSETS_H
#define SHIP_MODERN_ANIMATION_ASSETS_H
#include "model_loader.h"
#include "texture_store.h"
#include "event_script.h"
#include "variable_records.h"
#include "heap_blk.h"

typedef struct {
    EventScript *state;
    size_t native_bytes;
    u32 wire_bytes;
} ShipAnimationCopy;

typedef struct ShipAnimationAssets ShipAnimationAssets;
struct ShipAnimationAssets {
    EventScript *scripts;
    size_t capacity;
    ShipAnimationCopy *copies;
    size_t copy_capacity, copy_count;
    void *objects;
    size_t object_bytes;
    const u8 *source;
    u32 source_bytes;
    s16 count, texture_base;
    s32 timer;
    u8 pending, track_index, recolour[3];
    /* Split platform owners can bind overlapping script/copy state storage
     * after the sizing pass supplies exact counts, before any state writes. */
    void (*prepare)(ShipAnimationAssets *, size_t objects, size_t scripts, bool keep_copy);
};

/* 801570c4: selector is (clock >> 3) & 7 folded to 0..3, or with a nonzero
 * (s16)raw_value v, ((120 - v) * 11) / 120 + 5 capped at 16. Every kind-2/4
 * record gets halfword 2 = texture (s16)(base + selector), byte 1 = 4,
 * halfwords 4/6 from the texture header and tpage, and its shimmer colour
 * from the clock and record bytes 16..18; returns 1. Retail clock is
 * DAT_80173ae8, base DAT_801e9e40, textures DAT_801a4b90. A texture outside
 * the table or naming an empty slot (retail reads past or through it)
 * aborts once a kind-2/4 record is reached; retail timers stay within
 * 0..120, keeping shipped bases inside. */
int32_t ship_material_animate(VariableRecordList *node,int32_t raw_value,
                              int32_t clock,uint16_t texture_base,
                              const QuadTextureResource *const *textures,size_t texture_count);
/* The frame selector ship_material_animate adds to the base. */
int16_t ship_material_selector(int32_t raw_value, int32_t clock);
/* Native counterpart of 800e5ca0. scripts/copies/state/parent outlive the scene.
 * Every copy points to its actual mutable saved EventScript owner, which may
 * overlap scripts (retail script24 is saved state0), never a deferred snapshot.
 * Script streams borrow `home`, a persistent copy of `data` that must not
 * overlap it, or `data` itself (then outliving the scene) when home is NULL.
 * Without home, objects whose native layout equals the wire decode in place,
 * writing `data`. Otherwise objects reuse home's object bytes before its first
 * stream when they fit, else come from `heap`; each copy.state->obj belongs to the temp heap. Cached
 * native_bytes/wire_bytes describe the decoded object's layout; restoration
 * reads the current state's obj and last[0] serialized prefix, widening only
 * fields covered by that live prefix, rather than restoring a stale byte count. */
void ship_animations_load(ShipAnimationAssets *assets, const ShipTextureStore *textures,
                          heap_blk *heap, const u8 *data, u8 *home, u32 length,
                          TransformObject *parent, s16 texture_base, bool keep_copy);
#endif

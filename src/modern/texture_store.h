#ifndef SHIP_MODERN_TEXTURE_STORE_H
#define SHIP_MODERN_TEXTURE_STORE_H
#include "resources.h"

/* One native texture table/placement owner shared by scene, HUD and models.
 * Wire TIMs and compressed bank headers are decoded, never pointer overlays. */
typedef struct {
    QuadTextureResource **textures;
    size_t capacity;
    s16 count;
    s32 current_a, current_b;
    u8 mirror, palette_bank;
    s16 palette_rects[8][2], palette_bounds[8];
    TexturePositionPair *alternate_palettes;
    size_t alternate_capacity;
    s32 alternate_count;
} ShipTextureStore;

typedef struct {
    u8 *storage;
    u8 **images;
    size_t capacity;
    s16 count;
} ShipTextureBatch;

QuadTextureResource *ship_texture_load(ShipTextureStore *store, void *data, s16 blend, s16 alternate);
QuadTextureResource *ship_texture_opaque(void *data, s16 blend);
/* A bank: u16 count, u16 pad, u32 image lengths, then the images as one LZSS
 * stream. Expands into host-owned batch storage that the publish calls free. */
void ship_texture_unpack(ShipTextureBatch *batch, const void *data);
void ship_texture_publish(ShipTextureStore *store, ShipTextureBatch *batch);
void ship_texture_publish_opaque(ShipTextureStore *store, ShipTextureBatch *batch);
/* 80111f64: publish with blend 1 and alternate CLUT upload enabled; skipped
 * image kinds do not consume texture slots. Frees the batch storage. */
void ship_texture_publish_alternate(ShipTextureStore *store, ShipTextureBatch *batch);

typedef struct {
    QuadTextureResource *frames[16], *fades[8], *sparks[5], *event;
} ShipEffectTextures;

/* 8011c910: banks 800390e4, 8003a510, 8003b308, 8003bd38, in that order. */
void ship_effect_textures_load(ShipTextureStore *store, ShipTextureBatch *batch,
                               const void *const banks[4], ShipEffectTextures *textures);
#endif

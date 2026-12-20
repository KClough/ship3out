/* Native runtime state for retail billboard callers 801415f4/80141288. */
#ifndef SHIP_GAME_BILLBOARDS_H
#define SHIP_GAME_BILLBOARDS_H
#include <libgte.h>
#include "renderer.h"
#include "quad_record.h"
#include "quad_texture.h"
#include "view.h"
#include "transform_object.h"
#include "circuit_resources.h"
#include "game_visibility.h"
#include "wipe/scene.h"

/* The first 24 record bytes remain scalar projection input. Only the owner
 * pointer at +24 widens; projection advances by sizeof(QuadRecord), not 28. */
typedef struct {
    QuadRecord *records;
    const QuadTextureResource *const *textures;
    s16 loaded, count;
    size_t capacity;
    s16 inserted_texture_base, loaded_texture_base;
    s32 stamp;
    const ShipWatchVisibility *watch;
#ifndef SHIP_NO_DISPLAY
    u16 owner_indices[511];
#endif
    bool block_insertion;
    s32 aspect, screen, distance;
#ifndef SHIP_NO_DISPLAY
    MATRIX matrix;
    ShipBillboardProjection projected[49];
    uint32_t transient_keys[64];
#endif
    /* Two lights per checkpoint, outside the native transient pool. */
    QuadRecord extra_lights[6];
    uint32_t light_keys[6];
    unsigned light_count;
    /* The 64 transient slots can fill before a charging burst inserts its core. */
    int32_t burst_origin[SCENE_RACE_WEAPONS][3];
} ShipBillboards;

/* Load preserves the 511 static/64 transient limits and scalar wire bytes;
 * bind actual model owners only after circuit object lists have been built. */
void ship_billboards_load(ShipBillboards *scene, const ShipTextureStore *textures);
void ship_billboards_bind(ShipBillboards *scene, ShipCircuitResources *circuit, Gte *gte);
void ship_billboards_prepare(ShipBillboards *scene);
void ship_billboards_insert(ShipBillboards *scene, const s32 position[3], u16 width,
    u16 height, u16 flags, s16 angle, u8 texture, const u8 rgb[3], uint32_t motion_key);
/* Resolve visibility once. The published camera is not a registration key. */
void ship_billboards_sample(ShipBillboards *scene, unsigned slot);
void ship_billboards_submit(ShipRenderer *renderer, ShipBillboards *scene,
                           const ViewCamera *camera);
void ship_billboards_advance(Gte *gte, ShipBillboards *scene);
#endif

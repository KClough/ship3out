/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_STARTUP_ASSETS_H
#define SHIP_GAME_STARTUP_ASSETS_H
#include "startup_loading.h"
#include "model_loader.h"
#include "model_instances.h"
#include "rescue_droid.h"
#include "types/section_marker.h"
#include "rand_record.h"
#include "roster_entry.h"
#include "bios_libc.h"
#include "code_state.h"
#include "controller.h"
#include "callback.h"
#include "text_resources.h"
#include "hud_resources.h"
#include "resource_runtime.h"

typedef struct ShipStartupFonts ShipStartupFonts;
struct ShipStartupFonts {
    ShipFontResources *fonts;
    ShipTextureStore *textures;
    ShipTextureBatch *batch;
    const void *bank, *hud_banks[14];
    POLY_FT4 *packets; /* SHIP_TEXT_PACKETS entries. */
    ShipOrderingTag *head;
    ShipResourceRuntime *runtime;
    ShipDisplay *display;
    void (*loading_callback)(void);
    ShipHudResources *hud;
    void (*publish)(const ShipStartupFonts *);
};
/* 80104ac4: fonts, loading transition and HUD resources. */
void ship_startup_fonts_load(ShipStartupFonts *state);

typedef struct {
    const u8 *data;
    u32 size;
} ShipStartupModel;

typedef struct ShipStartupModels ShipStartupModels;
struct ShipStartupModels {
    ShipTextureStore *textures;
    ShipTextureBatch *batch;
    ShipModelLoader loader;
    SceneNodeEntry *entries; /* 92 entries; construction writes 0..44. */
    TransformObject *parent;
    const void *banks[6], *images[2];
    ShipStartupModel models[5];
    u16 texture_base, pickup_base, random_base;
    s16 pulse_base, position_base;
    QuadTextureResource *first, *second;
    RandomEntry *random; /* 32 entries. */
    u32 *rng;
    void (*publish)(const ShipStartupModels *);
};
/* 801577b0 / 8015b7e4. Banks/models follow retail load order. */
void ship_startup_models_load(ShipStartupModels *state);
void ship_startup_weapons_load(ShipStartupModels *state);

typedef struct ShipStartupAssets ShipStartupAssets;
struct ShipStartupAssets {
    ShipFrame *frame;
    ShipStartupModels *models;
    TransformObject *root;
    Ship *ships;
    SectionMarker *markers; /* 128 entries. */
    SceneNodeEntry *entries; /* 92 entries. */
    CallbackRecord *weapons; /* 30 entries. */
    const void *route_image, *effect_banks[4], *droid_bank, *shadow_pixels;
    const u8 *droid_model;
    ShipEffectTextures effects;
    ShipAnimationAssets *animations;
    EventScript *droid;
    u16 route_base, droid_base;
    QuadTextureResource *route, *shadow;
    void (*publish)(const ShipStartupAssets *);
};
/* Resident objects and texture descriptors, before the shadow palettes. */
void ship_startup_assets_decode(ShipStartupAssets *state);
/* 8012482c: persistent startup allocations and resource construction. */
void ship_startup_assets_load(ShipStartupAssets *state);
/* 80117790: selective roster defaults, calibration, names and one BIOS draw. */
void ship_roster_defaults(RosterEntry *entry, CodeState *codes,
                          ShipControllerPoll *poll, ShipBiosRandom *random,
                          const char *first_name, const char *second_name);
/* 8011767c: frontend return-state predicate over the two live menu fields. */
s32 ship_frontend_return(s32 kind, s32 state, s16 selection, s16 mode);
#endif

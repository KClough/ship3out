/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_RACE_ASSETS_H
#define SHIP_MODERN_RACE_ASSETS_H
#include "race_models.h"

typedef struct {
    ShipRaceModels *models;
    SceneNodeEntry *entries;          /* complete 92-entry scene table */
    ShipTextureBatch *batch;
    const char (*prefixes)[9];        /* eight NUL-terminated class prefixes */
    int32_t viewed[2];                /* primary/secondary backed ship indices */
    int16_t texture_bases[4], palette_bases[4];
    int16_t model_texture_base, alternate_texture_base, pulse_texture_base;
} ShipRaceAssets;

/* 8013199c: consume the 38 race-asset entries at the current archive cursor.
 * Uses models' actual classes/ships/split/preview owners and shared textures;
 * installs class sources into entries 45/68+class, class chains/pulses, marker,
 * preview chains and single-view cockpit source. Duplicate class slots retain
 * repeated texture/preview allocations; geometry uses the last slot's bases.
 * Clears only cockpit_source and class_chains on entry; other untouched owners
 * and scene fields survive. Archive-loaded model chains/previews belong to
 * the temp heap; textures, cloned headers/transforms and cloned records use
 * the active heap. No arena is reset. Requires the complete embedded-model
 * resource sequence and initialized texture placement/palette backing. Reached
 * invalid owners/missing class prefixes/allocation failures abort. Production
 * frame scheduling and ship construction remain separate callers. */
void ship_race_assets_load(ShipRaceAssets *, TransformObject *parent);
#endif

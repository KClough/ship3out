/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_RACE_MODELS_H
#define SHIP_MODERN_RACE_MODELS_H
#include <libgte.h>
#include "model_instances.h"
#include "texture_store.h"

/* Native owners of 80132250's resident model state, not a packed overlay.
 * The original 42-entry model table and 42 0xCC-byte slots end at the next
 * resident objects; only rows 0..13 have backed three-model chains. */
typedef struct {
    Ship *ships;                         /* 15 backed ship rows */
    const uint8_t *ship_by_slot;         /* up to 16 entrant bytes */
    uint8_t count, classes[4];
    ObjectHeader *class_chains[4];       /* three linked models each */
    ObjectHeader *class_pulses[8];       /* 801e11d4 */
    ObjectHeader *marker_source, *cockpit_source, *cockpit;
    ObjectHeader *models[42];           /* 801e1204 */
    ObjectHeader *markers[15];          /* 8017bee0 */
    ObjectHeader *pulses[15];           /* 801d75e0, distant ships */
    ShipRaceSlot slots[42];
    int16_t phases[16];                  /* only 0..14 are reset */
    int32_t preview[2], split;
    SVECTOR preview_nozzle;
    uint16_t saved_texture_count;
    ShipTextureStore *textures;
    Gte *gte;
} ShipRaceModels;

/* 80134aa4: split mode returns NULL without touching source or parent.
 * Otherwise source is an actual ObjectHeader; its full transform gets the
 * parent link, and source becomes the selected cockpit owner. */
ObjectHeader *ship_race_cockpit_attach(ObjectHeader *source, TransformObject *parent,
                                      int32_t split);
/* 80132250: computes all four class geometries, clones/attaches matching
 * entrant chains, attaches caller-installed preview chains, creates marker
 * and class-pulse instances, then selects the cockpit. Duplicate classes and
 * entrant indices retain their repeated allocation/store order. Padding and
 * unrelated fields survive. All clones belong to the active game arena.
 * Inputs must supply four valid three-model chains and backed reached owners;
 * reached grid/chain/class indices outside the resident backing abort. Asset
 * loading (8013199c) and production installation are separate callers. */
void ship_race_models_build(ShipRaceModels *state, TransformObject *parent);
#endif

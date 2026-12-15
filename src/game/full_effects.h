/* Presentation-only births omitted by the retail visibility tests. */
#ifndef SHIP_GAME_FULL_EFFECTS_H
#define SHIP_GAME_FULL_EFFECTS_H
#include "effect_simulation.h"

typedef struct ShipFullEffects {
    struct {
        ShipEffectBirths births;
        ShipMotionStep step;
    } update;
    ShipDebrisEffects debris;
    ShipParticleStorage particles;
    ShipEventStorage events;
    ParticlePoolRecord puffs[31];
    DebrisRecord sparks[SCENE_DEBRIS_COUNT], trails[2 * SCENE_DEBRIS_TRAILS];
    uint32_t random;
    uint16_t seen_emitters;
} ShipFullEffects;

void ship_full_effects_init(ShipFullEffects *, const ShipDebrisEffects *, uint32_t seed);
void ship_full_effects_update(ShipFullEffects *, ShipMotionStep);
#endif

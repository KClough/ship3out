/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "backdrop_simulation.h"
#include "effects.h"
void ship_backdrop_sprite_respawn(BackdropState *state, uint32_t *random_state,
                                  unsigned group, unsigned index)
{
    int32_t variant = (ship_effect_random(random_state) & 3) - 1;
    const uint32_t clamped = variant < 0;
    if (clamped) variant = 0;
    uint32_t scale = ship_effect_random(random_state) & 255;
    if (group & 1) ++variant;
    const VECTOR *position = &state->groups[group].position[variant];
    const VECTOR *spread = &state->groups[group].delta[variant];
    BackdropSprite *sprite = &state->sprites[group][index];
    int32_t dx = (int32_t)((uint32_t)spread->vx * scale) >> 8;
    int32_t dy = (int32_t)((uint32_t)spread->vy * scale) >> 8;
    int32_t dz = (int32_t)((uint32_t)spread->vz * scale) >> 8;
    sprite->x = (int32_t)((uint32_t)position->vx + (uint32_t)dx);
    sprite->y = (int32_t)((uint32_t)position->vy + (uint32_t)dy);
    sprite->z = (int32_t)((uint32_t)position->vz + (uint32_t)dz);
    sprite->vx = (ship_effect_random(random_state) & 15) - 7;
    sprite->vy = -((ship_effect_random(random_state) & 15) + 48);
    sprite->vz = (ship_effect_random(random_state) & 15) - 7;
    sprite->life = (ship_effect_random(random_state) & 7) + 32;
}

/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "rescue_droid.h"
#include "racer_effects.h"
#include "model_instances.h"

void ship_droid_reset(Racer racers[15], EventScript *script, int32_t phase, int32_t selected,
                      void (*handler)())
{
    for (int32_t i = 0; i < 15; ++i) {
        Racer *racer = &racers[i];
        ShipDroid *droid = &racer->droid;
        droid->handler = NULL;
        droid->state = 0;
        if (!ship_racer_type_zero(racers, i) && !(phase == 1 && i == selected)) continue;
        droid->section = NULL;
        droid->pos.vx = droid->pos.vy = droid->pos.vz = 0;
        for (unsigned k = 0; k < 3; ++k) droid->vel[k] = droid->push[k] = 0;
        droid->yaw = droid->pitch = droid->roll = droid->turn = 0;
        droid->unknown_40 = droid->unknown_42 = 0;
        droid->height = 0;
        droid->timer = 0;
        droid->unknown_04 = 0;
        droid->handler = handler;
        racer->droid_model = ship_model_instance_clone(script->obj);
    }
    ship_droid_animation_reset(script);
}

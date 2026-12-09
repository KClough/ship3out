/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "camera_simulation.h"
void ship_camera_replay_select(const ShipReplaySelection *context, Racer *racer)
{
    Ship *ship = &context->ships[racer->ship_index];
    racer->replay_camera_timer = 0;
    unsigned selected;
    if (ship->flags_ec & 0x8000) {
        selected = 2;
        ship->flags &= ~0x10004u;
    } else {
        selected = ship_random_peek(context->random_a, context->random_b) % 2 ? 3 : 0;
        ship->flags &= ~4u;
    }
    racer->f39c = context->handlers[selected];
    if (*context->override != 0) {
        racer->f39c = context->handlers[1];
        ship->flags &= ~4u;
        *context->override = 0;
    }
    racer->f39c(racer->camera, racer);
}

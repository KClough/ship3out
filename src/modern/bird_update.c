/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
#include "racer_effects.h"
#include "racer_state.h"
#include "ship_abort.h"
/* Velocity gains the push, then keeps seven eighths (wrapping). */
static int32_t bird_damp(int32_t velocity, int32_t push)
{
    velocity = (int32_t)((uint32_t)velocity + (uint32_t)push);
    return (int32_t)((uint32_t)velocity - (uint32_t)(velocity >> 3));
}
/* 8013491c, else 80134a44 with the viewed racer's (unsigned) index: retail
 * never passes -1 here, and reads past the racers from 15 on. */
static bool bird_ship_wakes(const Racer *racers, int32_t index, uint8_t buttons, uint8_t viewed_racer)
{
    if (ship_racer_type_zero(racers, index))
        return true;
    if (viewed_racer >= 15)
        abort();
    return ship_racer_button_held(buttons, &racers[viewed_racer]);
}
void ship_bird_update(ShipBirds *birds, int32_t link_mode, const Ship ships[15], const Racer *racers,
                       uint8_t viewed_racer, const ViewObject *view, Section *viewed)
{
    if (link_mode != 0 || birds->count <= 0)
        return;
    for (int32_t i = 0; i < 15; ++i)
        if (bird_ship_wakes(racers, i, ships[i].view_mask, viewed_racer))
            ship_bird_wake(birds, ships[i].section);
    ship_bird_proximity(birds, view);
    for (int32_t j = 0; j < birds->count; ++j) {
        const BirdEntry *bird = &birds->entries[j];
        if (bird->active == 0 && bird->group_id == -1) {
            if (!bird->wing_frames)
                abort();
            ship_bird_regroup(birds, bird, viewed);
        }
    }
    for (int32_t i = 0; i < birds->count; ++i) {
        BirdEntry *bird = &birds->entries[i];
        if (bird->update_offscreen == 0 && bird->shown == 0)
            continue;
        if (!bird->wing_frames)
            abort();
        ship_bird_frame(birds, bird);
        ship_bird_drift(birds, bird);
        bird->velocity_x = bird_damp(bird->velocity_x, bird->steering_x);
        bird->velocity_y = bird_damp(bird->velocity_y, bird->steering_y);
        bird->velocity_z = bird_damp(bird->velocity_z, bird->steering_z);
        bird->x = (int32_t)((uint32_t)bird->x + (uint32_t)(bird->velocity_x >> 6));
        bird->y = (int32_t)((uint32_t)bird->y + (uint32_t)(bird->velocity_y >> 6));
        bird->z = (int32_t)((uint32_t)bird->z + (uint32_t)(bird->velocity_z >> 6));
    }
}

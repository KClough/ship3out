/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_control.h"
#include "ship_abort.h"
static uint8_t pickup_of(int32_t kind, int32_t slot, uint8_t four_first)
{
    static const uint8_t weapons[8] = {1, 2, 3, 4, 5, 11, 12, 0};
    static const uint8_t specials[8] = {6, 7, 8, 9, 10, 13, 3, 4};
    if (kind == 0)
        return specials[slot];
    return slot == 0 && four_first ? 4 : weapons[slot];
}
void ship_pickup_roll(Ship *ships, int32_t index, int32_t kind, const ShipPickupRoll *roll)
{
    Ship *ship = &ships[index];
    if (ship->pickup)
        return;
    if (kind != 0 && kind != 1)
        abort(); /* past the two threshold rows */
    if (roll->control < 0 || roll->control > 3)
        abort(); /* outside the four speed-class rows */
    const int16_t *thresholds = roll->thresholds[kind];
    if (!thresholds[7])
        abort(); /* retail's divide trap */
    uint8_t pickup;
    do {
        pickup = 0;
        const int16_t value = (int16_t)(ship_random_next(roll->random) % thresholds[7]);
        for (int32_t slot = 0; slot < 8 && !pickup; ++slot) {
            if (roll->enabled[kind][roll->control][slot] && value < thresholds[slot]) {
                pickup = pickup_of(kind, slot, roll->four_first);
                if (pickup == 8 && roll->type8_taken)
                    pickup = 13;
            }
        }
        if (pickup == 4 && *roll->four_reserved)
            pickup = 0;
    } while (!pickup || ship->last_rolled_pickup == pickup);
    if (pickup == 4)
        *roll->four_reserved = 1;
    ship->last_rolled_pickup = pickup;
    ship->pickup = pickup;
}

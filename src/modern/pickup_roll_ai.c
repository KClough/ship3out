/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_control.h"
#include <stdbool.h>
#include "ship_abort.h"
void ship_pickup_roll_ai(Ship *ships, int32_t index, int32_t *random, uint16_t speed_class)
{
    static const uint8_t pickups[7] = {13, 6, 7, 11, 5, 13, 7};
    Ship *ship = &ships[index];
    const int16_t range = (int16_t)(uint16_t)(10u - speed_class);
    if (!range)
        abort(); /* retail's divide trap */
    uint8_t pickup;
    do {
        const int16_t draw = (int16_t)(ship_random_next(random) % range);
        if (draw < 0 || draw >= 7) {
            /* Retail's 13 store only ends the loop; the final store replaces it. */
            pickup = 0;
            break;
        }
        pickup = pickups[draw];
    } while (ship->last_rolled_pickup == pickup);
    ship->pickup = pickup;
    ship->last_rolled_pickup = pickup;
}

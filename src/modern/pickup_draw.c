/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_control.h"

void ship_pickup_draw(Ship *ships, int32_t index, const ShipPickupDraw *draw)
{
    Ship *ship = &ships[index];
    uint8_t pickup;
    do {
        switch ((int16_t)(ship_random_next(draw->random) % 11)) {
        case 0:
            pickup = 5;
            if (*draw->four_reserved == 0 && draw->four_blocked == 0) {
                pickup = 4;
                ++*draw->four_reserved;
            }
            break;
        case 1: pickup = 1; break;
        case 3: pickup = 3; break;
        case 4: pickup = 4; break;
        case 5: pickup = 5; break;
        case 6: pickup = 6; break;
        case 7: pickup = 7; break;
        case 8: pickup = draw->type8_taken == 0 ? 8 : 7; break;
        case 9: pickup = 13; break;
        case 10: pickup = 11; break;
        default: pickup = 2; break;
        }
    } while (ship->last_rolled_pickup == pickup);
    ship->pickup = pickup;
    ship->last_rolled_pickup = pickup;
}

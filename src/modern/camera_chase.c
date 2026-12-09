/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "camera_simulation.h"
#include "camera_chase_internal.h"
void ship_camera_chase(ViewCamera *camera, Racer *racer, const Ship *ships,
                        int32_t section_mode, Gte *gte)
{
    ship_camera_chase_step(camera, racer, ships, section_mode, 200, gte, (ShipMotionStep){0});
}

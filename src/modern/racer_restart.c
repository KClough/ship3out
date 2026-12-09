/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_runtime.h"
#include "racer_effects.h"
#include "ship_abort.h"

void ship_racer_restart(ShipRacerRuntime *runtime, int32_t index,
                        const ShipRacerCallbacks *callbacks)
{
    if (index < 0 || (size_t)index >= runtime->capacity) abort();
    Racer *racer = &runtime->racers[index];
    Ship *ship = &runtime->ships[index];
    racer->f39c = callbacks->camera;
    racer->unknown_f4 = 256;
    ship->handler = ship_racer_type_zero(runtime->racers, index) ?
        (void (*)())callbacks->player : (void (*)())callbacks->ai;
    racer->camera_right = 160;
    racer->unknown_378 = 512;
    racer->camera_left = 0;
    racer->unknown_374 = 320;
    racer->unknown_376 = 256;
    racer->unknown_37a = 256;
    racer->unknown_e0 = 0;
    racer->destroyed = 0;
    racer->place = 0;
    racer->camera = ship_camera_start(racer->camera, ship->section);
    racer->camera->rot[0] = ship->angle[0];
    for (unsigned i = 0; i < 5; ++i) racer->lap_best_marks[i] = 0;
}

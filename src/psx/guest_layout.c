#include "game_main.h"
#include "wipe/psx_layout.h"
#include <stddef.h>

/* The desktop bridge reads words and writes two 40-byte pad records. */
_Static_assert(sizeof(((ShipGameHost *)0)->controller.ports) == 2 * 40, "PSX controller layout");
static const PsxLayout layout __attribute__((used, section(PSX_LAYOUT_SECTION))) = {
    .game_size = sizeof(ShipGame),
    .host_size = sizeof(ShipGameHost),
    .quit = offsetof(ShipGame, session.quit),
    .random = offsetof(ShipGame, random_pickup),
    .playback = offsetof(ShipGame, race.playback_mode),
    .clock = offsetof(ShipGame, race.timing.ticks),
    .ports = offsetof(ShipGameHost, controller.ports),
    .screen = offsetof(ShipGameHost, frontend.screen),
};

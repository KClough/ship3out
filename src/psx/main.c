#include "psx.h"
#include "game_state.h"
#include "circuit_ops.h"
#include "ship_abort.h"
#include <libcd.h>
#include <libetc.h>

ShipGame game;
static ShipGameHost game_host;

/* One simulation step per Legacy frame. There is no host presentation
 * clock: the existing queue retires through DrawSync and VBlank callbacks. */
static void race(void)
{
    ship_game_race_resources(&game);
    ship_game_race_build(&game);
    ship_game_race_trails(&game);
    ship_circuit_fix_visibility(&game.race.circuit);
    ship_circuit_clear_marks(&game.race.circuit.circuit);
    ship_game_race_begin(&game);
    ship_game_race_scene(&game);
    ship_game_race_setup(&game);
    ship_game_race_restart(&game, game.frontend_result, ship_game_race_clock(&game));
    ShipRaceTick tick;
    while (ship_game_race_frame(&game, &tick)) {
        if (ship_game_race_complete(&game, false, NULL, 0))
            ship_game_race_restart(&game, game.race.playback_mode == 2 ? 2 : 0, ship_game_race_clock(&game));
    }
    ship_game_race_unload(&game);
}

int main(void)
{
    ResetCallback();
    SetVideoMode(1);
    if (!CdInit() || !ship_game_open(&game, &game_host, NULL)) abort();
    ship_game_boot(&game, 0);
    ship_game_startup(&game);
    for (;;) {
        ship_game_frontend_open(&game);
        ship_game_frontend_begin(&game);
        ship_game_frontend_assets(&game);
        ship_game_frontend_finish(&game);
        while (!game.session.quit) {
            ship_game_frontend_poll(&game);
            ship_game_frontend_draw(&game);
            ship_game_frontend_input(&game);
            ship_game_frontend_present(&game);
        }
        ship_game_frontend_end(&game);
        ship_game_race_session(&game);
        do race(); while (ship_game_race_next(&game));
        race_link_mode = 2;
        race_phase = 99;
    }
}

extern void ship_game_boot(); extern void ship_game_startup(); extern void ship_game_frontend_open(); extern void ship_game_race_session();
extern void ship_game_frontend_draw(); extern void ship_game_race_frame_input(); extern void ship_game_render_world(); extern void ship_game_open_source();
void *refs[] = {ship_game_boot, ship_game_startup, ship_game_frontend_open, ship_game_race_session, ship_game_frontend_draw, ship_game_race_frame_input, ship_game_render_world, ship_game_open_source};

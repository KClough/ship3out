/* Seeded PAL collision coverage, independent of the full game capture. */
#include "psyz_game_fixture.inc"
#include "psyz_ship_collisions.inc"

static void collision_cases(void)
{
    assert((game = calloc(1, sizeof *game)));
    pair_collision_cases();
    frame_cases();
    wall_response_cases();
    wall_contact_cases();
    wall_collision_cases();
    report_wall_collisions();
    free(game);
}

int main(int argc, char **argv)
{
    assert(argc == 1 || argc == 2);
    return run_capture(argv[1], collision_cases);
}

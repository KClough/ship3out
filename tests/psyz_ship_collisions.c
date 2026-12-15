/* Seeded PAL collision coverage, independent of the full game capture. */
#include "psyz_game_fixture.inc"
#include "psyz_ship_collisions.inc"
#include "full_effects.h"

static void full_contact_cases(void)
{
    static ShipFullEffects full;
    full.debris.debris = (DebrisRing){.mask = 127, .records = full.sparks};
    full.random = 123;
    Ship ships[2] = {{.mass = 10, .pos.vx = 70000, .view_mask = 2},
                     {.mass = 10, .pos.vx = 70000, .view_mask = 0x22}};
    Racer racers[2] = {{.control_type = 1, .local_view_slot = 1},
                       {.control_type = 1, .local_view_slot = 2}};
    ShipDamage damage = {.ships = ships, .racers = racers};
    DebrisRecord records[128] = {0};
    DebrisRing ring = {.mask = 127, .records = records};
    uint32_t rng = 991;
    ViewCamera camera = {0};
    ShipWallResponse response = {.damage = &damage, .second = &camera, .debris = &ring, .random = &rng};
    Gte gte;
    gte_reset(&gte);
    ShipContactTimes contacts = {0};
    ShipCollision collision = {.response = &response, .gte = &gte, .other_viewed = 1, .full = &full,
                               .contacts = &contacts, .step = {8, 5}};
    /* The first ship needs both close bits, not just one or its rival's. */
    ship_pair_collision(ships, 0, 1, &collision);
    assert(!ring.index && rng == 991 && full.debris.debris.index == 8);
    assert(full.sparks[1].position[0] == 70000 && full.sparks[1].lifecycle[1] == 8);
    const uint32_t private_rng = full.random;
    collision.step.phase = 6;
    ship_pair_collision(ships, 1, 0, &collision);
    ++collision.frame;
    ship_pair_collision(ships, 0, 1, &collision);
    assert(!ring.index && full.random == private_rng);
    ++collision.frame;
    ships[0].flags = ships[1].flags = 0;
    ships[0].view_mask = 0x22;
    ship_pair_collision(ships, 0, 1, &collision);
    assert(ring.index == 8 && full.random == private_rng);
}

static void collision_cases(void)
{
    assert((game = calloc(1, sizeof *game)));
    pair_collision_cases();
    frame_cases();
    wall_response_cases();
    wall_contact_cases();
    wall_collision_cases();
    report_wall_collisions();
    full_contact_cases();
    free(game);
}

int main(int argc, char **argv)
{
    assert(argc == 1 || argc == 2);
    return run_capture(argv[1], collision_cases);
}

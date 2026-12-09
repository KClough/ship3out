/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "birds.h"
#include "effects.h"
#include "ship_abort.h"
/* The section's first face with flag bit 0. */
static TrackFace *bird_place_face(const Circuit *circuit, const Section *section)
{
    for (int32_t face = section->face;; ++face) {
        if (face < 0 || face >= circuit->face_count)
            abort();
        if (circuit->faces[face].flags & 1)
            return &circuit->faces[face];
    }
}
/* Above the section: x/z within -0x400..0x3ff, y 0x400 (0x800 high) plus up
 * to 0x1ff higher, then speed 0x100 + 0..0xff (0x400 + 0..0x1ff high). */
static void bird_place_scatter(BirdEntry *bird, const Section *section, uint32_t *random, bool high)
{
    bird->x = (int32_t)((uint32_t)section->pos[0] + (uint32_t)((ship_effect_random(random) & 0x7ff) - 0x400));
    bird->y = (int32_t)((uint32_t)section->pos[1] -
                         (uint32_t)((ship_effect_random(random) & 0x1ff) + (high ? 0x800 : 0x400)));
    bird->z = (int32_t)((uint32_t)section->pos[2] + (uint32_t)((ship_effect_random(random) & 0x7ff) - 0x400));
    bird->flight_speed_scale = (int16_t)((ship_effect_random(random) & (high ? 0x1ff : 0xff)) + (high ? 0x400 : 0x100));
    bird->update_offscreen = high;
    bird->deactivate_out_of_range = high;
}
void ship_bird_place(ShipBirds *birds, int32_t index, int32_t leader, int32_t mode, int32_t kind,
                      Section *section, ShipBirdFrames *frames)
{
    BirdEntry *bird = &birds->entries[index];
    const Circuit *circuit = birds->circuit;
    uint32_t *random = birds->random;
    switch (bird->placement_mode) {
    case 0:
        bird->section = section;
        bird->face = bird_place_face(circuit, section);
        bird->movement_kind = (uint8_t)kind;
        bird->active = 1;
        switch (mode) {
        case 1:
        case 2:
        case 3:
            bird_place_scatter(bird, section, random, mode == 3);
            bird->near_depth = 0x3000;
            bird->far_depth = 0x6000;
            break;
        case 4: {
            VECTOR heading, across;
            heading.vx = (int32_t)((uint32_t)section->next->pos[0] - (uint32_t)section->pos[0]);
            heading.vy = (int32_t)((uint32_t)section->next->pos[1] - (uint32_t)section->pos[1]);
            heading.vz = (int32_t)((uint32_t)section->next->pos[2] - (uint32_t)section->pos[2]);
            heading.pad = 0; /* never read: 800f8e2c takes only the axes */
            ship_effect_normalize(birds->gte, &heading);
            const TrackPoint *from = &circuit->points[bird->face->point[0]];
            const TrackPoint *to = &circuit->points[bird->face->point[3]];
            across.vx = (int32_t)((uint32_t)to->vx - (uint32_t)from->vx);
            across.vy = (int32_t)((uint32_t)to->vy - (uint32_t)from->vy);
            across.vz = (int32_t)((uint32_t)to->vz - (uint32_t)from->vz);
            across.pad = 0;
            ship_effect_normalize(birds->gte, &across);
            ship_bird_grid_place(birds, index, heading, across);
            bird->flight_speed_scale = 0x1000;
            bird->update_offscreen = 1;
            bird->deactivate_out_of_range = 0;
            bird->near_depth = 0xc000;
            bird->far_depth = 0xffff;
            break;
        }
        }
        if (index == leader) {
            bird->group_id = -1;
            bird->home_x = section->pos[0];
            bird->home_y = (int32_t)((uint32_t)section->pos[1] - 0x400);
            bird->home_z = section->pos[2];
        } else {
            if (leader < 0 || leader >= birds->count)
                abort();
            const BirdEntry *head = &birds->entries[leader];
            bird->group_id = (int16_t)leader;
            bird->home_x = (int32_t)((uint32_t)head->home_x + (uint32_t)((ship_effect_random(random) & 0xff) - 0x7f));
            bird->home_y = (int32_t)((uint32_t)head->home_y + (uint32_t)((ship_effect_random(random) & 0xff) - 0x7f));
            bird->home_z = (int32_t)((uint32_t)head->home_z + (uint32_t)((ship_effect_random(random) & 0xff) - 0x7f));
        }
        bird->orbit_phase_or_timer = 0;
        bird->wander_phase = (int16_t)(ship_effect_random(random) & 0xff);
        bird->placement_mode = (uint8_t)mode;
        ship_bird_choose_target(birds, index);
        bird->wing_frames = frames;
        break;
    case 3:
        bird->section = section;
        bird->face = bird_place_face(circuit, section);
        bird->active = 1;
        bird_place_scatter(bird, section, random, true);
        bird->wander_phase = (int16_t)(ship_effect_random(random) & 0xff);
        break;
    }
}

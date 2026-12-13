/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "gate_hazard.h"
#include "weapon_dispatch.h"
#include "camera_simulation.h"
#include "effects.h"
#include "model_instances.h"
#include "racer_feedback.h"
#include "ship_geometry.h"
#include "sound_geometry.h"
#include "ship_abort.h"

static int32_t half_difference(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b) >> 1;
}

static int32_t wrapped_dot(const int32_t v[3], const int32_t a[3])
{
    return (int32_t)((uint32_t)v[0] * (uint32_t)a[0] + (uint32_t)v[1] * (uint32_t)a[1] +
                     (uint32_t)v[2] * (uint32_t)a[2]);
}

void ship_gate_hazard_update(CallbackRecord *record, const ShipWeapons *weapons)
{
    const ShipGateHazard *in = weapons->gate_hazard;
    Ship *ships = weapons->ships;
    SceneNodeEntry *slot = &weapons->entries[0];
    Position *gate = in->gate;
    const Circuit *circuit = in->circuit;
    const TrackFace *face = &circuit->faces[record->section->face];
    while (!(face->flags & 1))
        ++face;
    if (record->kind_data[0] & 2)
        ++face;
    /* Retail's offset query (0..0x7fff) modulo scale only feeds a point that
     * is overwritten before use; its zero divisor trap remains. */
    if (!gate->scale)
        abort();
    const int32_t life_limit = (int32_t)((uint32_t)weapons->durations[4] * 5u - 10u);
    if (life_limit < record->active)
        gate->scale = (int32_t)(((uint32_t)weapons->durations[3] * 5u - (uint32_t)(int32_t)record->active + 1u) *
                                (uint32_t)gate->full_scale) / 10;
    else
        gate->scale = gate->full_scale;
    ship_gate_grid(gate, circuit, face);
    gate->flags = 0;
    if (gate->activity_counter > 0)
        --gate->activity_counter;
    const TrackPoint *p1 = &circuit->points[face->point[1]];
    const TrackPoint *p2 = &circuit->points[face->point[2]];
    VECTOR v = {p2->vx, p2->vy, p2->vz, 0};

    for (unsigned i = 0; i < 30; ++i) {
        CallbackRecord *weapon = &weapons->records[i];
        if (weapon->kind != 8 || weapon->active <= 0 || record->section != weapon->section)
            continue;
        *in->type8_taken = 0;
        weapon->active = -1;
        ship_sound_position_play(weapons->sound, weapons->spatial, 1, 0, (VECTOR){weapon->x, weapon->y, weapon->z, weapon->pos_pad}, in->first, 6400);
        if (in->second)
            ship_sound_position_play(weapons->sound, weapons->spatial, 1, 0, (VECTOR){weapon->x, weapon->y, weapon->z, weapon->pos_pad}, in->second, 6400);
        record->active = -1;
        slot->reserved = 0;
        *in->four_reserved = 0;
    }

    const Normal normal = {gate->normal.vx, gate->normal.vy, gate->normal.vz};
    const unsigned shift = (unsigned)in->physics_shift & 31;
    const int32_t scale = weapons->speed_scale;
    const int32_t step_shift = (int32_t)((uint32_t)in->physics_shift + 6u);
    for (int32_t i = 0; i < 15; ++i) {
        Ship *ship = &ships[i];
        if (ship->flags_ec & 0x8000)
            continue;
        const uint32_t distance =
            (uint32_t)ship_effect_plane_distance(in->gte, v, ship->pos, normal) + 1200u;
        if (distance >= 1801)
            continue;
        const int32_t side = distance < 1051 ? -1 : 2;
        const int32_t forward[3] = {half_difference(p1->vx, p2->vx), half_difference(p1->vy, p2->vy),
                                    half_difference(p1->vz, p2->vz)};
        v = (VECTOR){forward[0], forward[1], forward[2], v.pad};
        const int32_t from_start[3] = {half_difference(ship->pos.vx, p2->vx),
                                       half_difference(ship->pos.vy, p2->vy),
                                       half_difference(ship->pos.vz, p2->vz)};
        if (wrapped_dot(forward, from_start) < 0)
            continue;
        const int32_t back[3] = {half_difference(p2->vx, p1->vx), half_difference(p2->vy, p1->vy),
                                 half_difference(p2->vz, p1->vz)};
        v = (VECTOR){back[0], back[1], back[2], v.pad};
        const int32_t from_end[3] = {half_difference(ship->pos.vx, p1->vx),
                                     half_difference(ship->pos.vy, p1->vy),
                                     half_difference(ship->pos.vz, p1->vz)};
        if (wrapped_dot(back, from_end) < 0)
            continue;
        if (i == record->ship_index) {
            gate->flags |= 3; /* retail's following side bit is already included */
            continue;
        }
        ship_racer_feedback_effect(&in->racers[i].feedback, 0x8000, 1, 0xcc);
        int32_t *const pos[3] = {&ship->pos.vx, &ship->pos.vy, &ship->pos.vz};
        int32_t *const vel[3] = {&ship->vel.vx, &ship->vel.vy, &ship->vel.vz};
        if (side == -1) {
            gate->flags |= 2;
            ship->angle[1] = (int16_t)((uint32_t)ship->angle[1] -
                                       (uint32_t)((int32_t)((uint32_t)(ship->rate[1] >> 4) * (uint32_t)scale) >> shift));
            /* Replace only the drift already integrated. The remaining
             * phases will move this ship with its new velocity. */
            const ShipMotionStep step = in->moving & (1u << i) ? in->step : (ShipMotionStep){0};
            for (unsigned a = 0; a < 3; ++a)
                *pos[a] = (int32_t)((uint32_t)*pos[a] -
                    (uint32_t)ship_motion_delta(step, ship_signed_shift((int32_t)((uint32_t)*vel[a] * (uint32_t)scale), step_shift)));
            const Section *section = ship->section;
            for (unsigned a = 0; a < 3; ++a) {
                const uint32_t delta = (uint32_t)section->next->pos[a] - (uint32_t)section->pos[a];
                *vel[a] = (int32_t)((delta * (uint32_t)scale) << (((unsigned)in->physics_shift + 2) & 31));
            }
            for (unsigned a = 0; a < 3; ++a)
                *pos[a] = (int32_t)((uint32_t)*pos[a] +
                    (uint32_t)ship_motion_delta(step, ship_signed_shift((int32_t)((uint32_t)*vel[a] * (uint32_t)scale), step_shift)));
        } else {
            gate->flags |= 1;
            ship->angle[1] = (int16_t)((uint32_t)ship->angle[1] -
                                       (uint32_t)((int32_t)((uint32_t)(ship->rate[1] >> 3) * (uint32_t)scale) >> shift));
            ship->rate[2] = (int16_t)(ship->rate[2] + ship_random_peek(in->random_a, in->random_b) % 2048);
            const int16_t components[3] = {gate->normal.vx, gate->normal.vy, gate->normal.vz};
            for (unsigned a = 0; a < 3; ++a) {
                *vel[a] = (int32_t)((uint32_t)components[a] << 5);
                ship->acc[a] = components[a] * 8;
            }
        }
    }
    if ((gate->flags & 3) && (gate->scale >> 2) < gate->activity_counter)
        gate->activity_counter = (int32_t)((uint32_t)gate->activity_counter + 64u);
    ship_model_light_pulse(in->pulse, record->active);
    record->active = (int16_t)((uint32_t)(int32_t)record->active - (uint32_t)weapons->speed_scale);
    if (record->active <= 0) {
        slot->reserved = 0;
        *in->four_reserved = 0;
    }
}

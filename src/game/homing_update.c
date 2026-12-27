/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "ship_geometry.h"
#include "model_instances.h"
#include "weapon_dispatch.h"

static int32_t add(int32_t a, int32_t b) { return (int32_t)((uint32_t)a + (uint32_t)b); }

/* The section's first face with flag bit 0, one further with body flag 2. */
static const TrackFace *lead_face(const Circuit *circuit, const Section *section, uint8_t flags)
{
    const TrackFace *face = &circuit->faces[section->face];
    while (!(face->flags & 1))
        ++face;
    if (flags & 2)
        ++face;
    return face;
}

/* Wrapping sum of the face's four points. */
static TrackVector face_sum(const Circuit *circuit, const TrackFace *face)
{
    TrackVector sum = {0, 0, 0};
    for (unsigned i = 0; i < 4; ++i) {
        const TrackPoint *point = &circuit->points[face->point[i]];
        sum.vx = add(sum.vx, point->vx);
        sum.vy = add(sum.vy, point->vy);
        sum.vz = add(sum.vz, point->vz);
    }
    return sum;
}

void ship_homing_update(CallbackRecord *record, const ShipWeapons *weapons)
{
    static const VECTOR zero = {0, 0, 0, 0};
    const ShipHomingUpdate *in = weapons->homing;
    const Circuit *circuit = in->circuit;
    const VECTOR position = {record->x, record->y, record->z, record->pos_pad};
    record->section = ship_effect_walk_section(record->section, position, in->walk_mode);
    const uint8_t flags = record->kind_data[0];
    const TrackFace *face = lead_face(circuit, record->section, flags);
    const TrackFace *next = lead_face(circuit, record->section->next, flags);
    /* Phased, the pulse and the smoke stay at phase 0, and life drains, and
     * may run out, at the last phase. */
    const ShipMotionStep step = weapons->step;
    const bool counts = step.count <= 1 || step.phase + 1 == step.count;
    if (!step.phase) {
        ship_model_shade_pulse(in->pulse, record->active, 0);
        if (step.count > 1)
            ship_model_shade_pulse_note(in->pulse,
                (int16_t)((uint32_t)record->active - (uint16_t)in->steer.speed_scale));
    }
    const TrackVector ahead = face_sum(circuit, next);
    const VECTOR target = {ahead.vx >> 2, add(ahead.vy >> 2, -300), ahead.vz >> 2, 0};
    ship_homing_steer(record, &target, 1, &in->steer, in->gte, step);
    if (counts)
        record->active = (int16_t)((uint32_t)(uint16_t)record->active - (uint32_t)(uint16_t)in->steer.speed_scale);
    if (!step.phase && record->kind_data[0] & 4) {
        const int32_t size = ship_effect_random(in->random_state) % 16 + 48;
        ship_effect_spawn(in->spawn, in->random_state, record->x, add(record->y, 300), record->z, -1,
                          &zero, &zero, 1, size, 1);
        record->kind_data[0] &= (uint8_t)~4u;
    } else if (!step.phase) {
        const int32_t kind = ship_effect_random(in->random_state) % 3 + 3;
        const int32_t size = ship_effect_random(in->random_state) % 16 + 24;
        ship_effect_spawn(in->spawn, in->random_state, record->x, add(record->y, 150), record->z, -1,
                          &zero, &zero, kind, size, 1);
        record->kind_data[0] |= 4;
    }
    if (record->active > 0 || !counts)
        return;
    record->callback = in->settle;
    record->notify = NULL;
    record->active = (int16_t)(uint16_t)((uint32_t)in->settle_life * 5u);
    const TrackVector settle = face_sum(circuit, face);
    in->settle_target->vx = settle.vx >> 2;
    in->settle_target->vy = settle.vy >> 2;
    in->settle_target->vz = settle.vz >> 2;
}

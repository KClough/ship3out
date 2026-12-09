/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_abort.h"
#include "racer_feedback.h"
#include "sound_geometry.h"
#include "wall_response.h"

void ship_wall_hit(Ship *ship, const TrackFace *face, int32_t spin, int32_t distance, VECTOR position,
                   const ShipWallResponse *in)
{
    if (ship->ship_index > 14)
        abort();
    if (in->mode == 2) {
        int32_t force = (int32_t)(0u - (uint32_t)distance);
        if (force < 50)
            force = 50;
        if (force > 150)
            force = 150;
        VECTOR *vel = &ship->vel;
        vel->vx = (int32_t)((uint32_t)vel->vx + (uint32_t)(face->normal.vx * 2 * force / 80));
        vel->vy = (int32_t)((uint32_t)vel->vy + (uint32_t)((face->normal.vy >> 1) * force / 80));
        const int32_t dz = face->normal.vz * 2 * force / 80;
        if (!in->substepped) {
            ship->pos.vx = (int32_t)((uint32_t)ship->pos.vx + (uint32_t)(vel->vx >> 6));
            ship->pos.vy = (int32_t)((uint32_t)ship->pos.vy + (uint32_t)(vel->vy >> 6));
        }
        vel->vx = (int32_t)((uint32_t)vel->vx - (uint32_t)((int32_t)((uint32_t)vel->vx * 5u) >> 4));
        vel->vy = (int32_t)((uint32_t)vel->vy - (uint32_t)((int32_t)((uint32_t)vel->vy * 5u) >> 4));
        vel->vz = (int32_t)((uint32_t)vel->vz + (uint32_t)dz);
        if (!in->substepped) ship->pos.vz = (int32_t)((uint32_t)ship->pos.vz + (uint32_t)(vel->vz >> 6));
        vel->vz = (int32_t)((uint32_t)vel->vz - (uint32_t)((int32_t)((uint32_t)vel->vz * 5u) >> 4));
        const int32_t turn = (ship->speed >> 6) + 100;
        ship->rate[0] = (int16_t)(uint16_t)((uint32_t)(uint16_t)ship->rate[0] + (uint32_t)(spin > 0 ? turn : -turn));
    }
    const ShipDamage *damage = in->damage;
    ship_sound_position_play(damage->sound, damage->spatial, 5, 1, position, in->first, 0x1180);
    if (in->second)
        ship_sound_position_play(damage->sound, damage->spatial, 5, 1, position, in->second, 0x1180);
    if (!(ship->flags_ec & 1))
        ship_racer_feedback_effect(&damage->racers[ship->ship_index].feedback, 0x6400, 1, 0xe6);
    ship_damage(damage, 0x81, ship->ship_index, 0);
}

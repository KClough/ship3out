/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "sound_game.h"
#include "scene_record.h"
#include "racer_effects.h"
#include "ship_geometry.h"
#include <libgte.h>
#include <stdbool.h>

static void collect(const ShipPickupPads *pads, Ship *ships, SectionMarker *pad, int32_t index,
                    int32_t kind)
{
    const int32_t delay = (int32_t)(0u - (uint32_t)pads->speed_scale * 12u);
    if (!ship_racer_type_zero(pads->racers, index)) {
        ship_pickup_roll_ai(ships, index, pads->roll->random, pads->speed_class);
        pad->respawn_timer = delay;
        pad->ship_exclusion_mask = (int32_t)((uint32_t)pad->ship_exclusion_mask | 1u << index);
        return;
    }
    if (ships[index].pickup)
        return;
    pad->respawn_timer = delay;
    pad->ship_exclusion_mask = (int32_t)((uint32_t)pad->ship_exclusion_mask | 1u << index);
    ship_pickup_roll(ships, index, kind, pads->roll);
    if (!ship_racer_type_zero_mode_one(pads->racers, index))
        return;
    pads->racers[index].pickup_blink_timer = 31;
    ship_pickup_sound(pads->sound, pads->spatial, ships[index].pickup);
}

void ship_pickup_pads(const ShipPickupPads *pads, Ship ships[12], SectionMarker *records,
                      int32_t count)
{
    if (pads->phase == 8 && pads->challenge_kind == 2) {
        return;
    }
    const bool later = pads->step.count > 1 && pads->step.phase != 0;
    Gte *gte = pads->gte;
    if (!later) {
        gte_write_ctrl(gte, 21, 229 << 4);
        gte_write_ctrl(gte, 22, 200 << 4);
        gte_write_ctrl(gte, 23, 0);
    }
    for (int32_t i = 0; i < count; ++i) {
        SectionMarker *pad = &records[i];
        TrackFace *face = &pads->faces[pad->section->face];
        while (!(face->flags & 1))
            ++face;
        const bool boost = pad->flags & 2;
        if (!boost)
            ++face;
        const int32_t kind = pad->flags & 4 ? 0 : 1;
        static const uint8_t colours[2][3] = {{251, 5, 163}, {0, 163, 129}};
        if (!later)
            for (unsigned c = 0; c < 3; ++c)
                face->tint_bytes[c] = colours[kind][c];
        /* Substeps count a block once per update, in its collection's phase,
         * as PAL does in its collection update. PAL's next test comes an
         * update after the count reaches 0, so the pad stays dark (HELD)
         * until that phase comes round: twelve updates to the step. */
        uint8_t *mark = pads->step.count > 1 ? &pads->collected[i] : NULL;
        if (mark && (*mark & SHIP_PICKUP_PAD_HELD) && pad->respawn_timer >= 0 &&
            pads->step.phase == (unsigned)(*mark & ~SHIP_PICKUP_PAD_HELD))
            *mark &= (uint8_t)~SHIP_PICKUP_PAD_HELD;
        const bool held = mark && (*mark & SHIP_PICKUP_PAD_HELD);
        for (int32_t j = 0; j < 12 && !held; ++j) {
            const Ship *ship = &ships[j];
            if (!(ship->flags_ec & 0x8000) && pad->section == ship->section && !(ship->flags & 0x20) == !boost &&
                pad->respawn_timer >= 0 && !(pad->ship_exclusion_mask >> j & 1))
                collect(pads, ships, pad, j, kind);
        }
        const bool lit = pad->respawn_timer >= 0 && !held;
        if (mark && !held && !lit)
            *mark = (uint8_t)(pads->step.phase | SHIP_PICKUP_PAD_HELD);
        if (pad->respawn_timer < 0 && (!mark || pads->step.phase == (unsigned)(*mark & ~SHIP_PICKUP_PAD_HELD)))
            pad->respawn_timer = (int32_t)((uint32_t)pad->respawn_timer + (uint32_t)pads->speed_scale);
        if (later) {
            /* The pulse keeps phase 0's angle; R advances it through the update. */
            if (ship_scene_on)
                ship_scene_track_pulse((unsigned)(face - pads->faces),
                    lit ? 0x8000 | (kind << 12) | ((pad->angle - 0x80) & 4095) : 0);
            continue;
        }
        if (lit) {
            const int16_t depth = (int16_t)ship_abs(rsin(pad->angle));
            gte_write_data(gte, 6, (uint32_t)face->tint_bytes[0] | (uint32_t)face->tint_bytes[1] << 8 |
                                   (uint32_t)face->tint_bytes[2] << 16 | (uint32_t)face->tint_bytes[3] << 24);
            gte_write_data(gte, 8, (uint32_t)(int32_t)depth);
            gte_execute(gte, 0x4a780010);
            const uint32_t rgb = gte_read_data(gte, 22);
            for (unsigned c = 0; c < 3; ++c)
                face->tint_bytes[c] = (uint8_t)(rgb >> c * 8);
        } else {
            face->tint_bytes[0] = face->tint_bytes[1] = face->tint_bytes[2] = 63;
        }
        for (unsigned c = 0; c < 3; ++c)
            face->tint_bytes[4 + c] = face->tint_bytes[c];
        if (ship_scene_on)
            ship_scene_track_pulse((unsigned)(face - pads->faces),
                lit ? 0x8000 | (kind << 12) | (pad->angle & 4095) : 0);
        pad->angle = (int16_t)(uint16_t)((uint16_t)pad->angle + 0x80u);
    }
}

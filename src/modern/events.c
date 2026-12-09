/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "events.h"
#include "asset.h"
#include "event_core.h"
#include "variable_record_ops.h"
#include "event_data.h"
#include "event_orient.h"
#include "event_translate.h"
#include "event_retarget.h"
#include "event_reroute.h"
#include "object_header.h"

/* Unchanged byte-record recolouring, already owned by resources.a. */

ShipEventResult ship_event_dispatch(const ShipEventContext *context, EventScript *scr)
{
    uint32_t rec[4];
    /* Per slot, retail 800e7428's path: bits 0-3 kind (0 inactive, 1 not
     * due, 2 op out of range, 3 + op); higher bits as set per op below. */
    uint16_t path[6] = {0};
    event_updates_active = 1;
    for (unsigned i = 0; i < 6; ++i) {
        if (scr->active[i] == 0)
            continue;
        const uint32_t elapsed_bits = (uint32_t)event_script_timer - (uint32_t)scr->last[i];
        const int32_t elapsed = elapsed_bits <= INT32_MAX ? (int32_t)elapsed_bits
                             : -1 - (int32_t)(UINT32_MAX - elapsed_bits);
        path[i] = 1;
        if (elapsed < 0)
            continue;
        const uint32_t op = ship_event_operation(scr->stream[i], scr->pos[i], rec) - 1;
        path[i] = 2;
        if (op >= 13)
            continue;
        path[i] = (uint16_t)(3 + op);
        ObjectHeader *object;
        switch (op) {
        case 0: case 1:
            /* Bits 4-5: rec[0] 0, 1, >= 2 or negative; 6: 500; 7: flags 1; 8: fires. */
            path[i] |= (rec[0] == 0 ? 0 : rec[0] == 1 ? 1 : (int32_t)rec[0] >= 2 ? 2 : 3) << 4;
            if (rec[0] == 0) {
                if (rec[1] == 500) path[i] |= 1 << 6 | (scr->flags == 1) << 7;
                if (rec[1] == 500 && scr->flags == 1)
                    rec[1] = 200;
                if ((int32_t)rec[1] >= elapsed)
                    continue;
                path[i] |= 1 << 8;
                scr->last[i] = event_script_timer;
                scr->pending[i] = 0;
            } else if (rec[0] == 1) {
                if (context->phase_id != (int32_t)rec[1])
                    continue;
                path[i] |= 1 << 8;
                scr->last[i] = event_script_timer;
                scr->pending[i] = 0;
            }
            scr->pos[i] = (int16_t)(scr->pos[i] + event_opcode_strides[1]);
            continue;
        case 2: case 3: case 12:
            continue;
        case 4: case 5:
            goto rewind;
        case 6:
            if (ship_event_orient(context->gte, scr, rec, elapsed, context->mirrored)
                    != SHIP_EVENT_ORIENT_OK)
                return SHIP_EVENT_DIVISOR_ZERO;
            if (elapsed < (int32_t)rec[0])
                continue;
            path[i] |= 1 << 4;
            object = scr->obj;
            ship_matrix_copy_part((const MATRIX *)object->transform, &scr->base, 1);
            scr->pos[i] = (int16_t)(scr->pos[i] + event_opcode_strides[7]);
            scr->last[i] = event_script_timer;
            continue;
        case 7:
            if (ship_event_translate(scr, rec, elapsed, context->mirrored)
                    != SHIP_EVENT_TRANSLATE_OK)
                return SHIP_EVENT_DIVISOR_ZERO;
            if (elapsed < (int32_t)rec[0])
                continue;
            path[i] |= 1 << 4;
            object = scr->obj;
            ship_matrix_copy_part((const MATRIX *)object->transform, &scr->base, 0);
            scr->pos[i] = (int16_t)(scr->pos[i] + event_opcode_strides[7]);
            scr->last[i] = event_script_timer;
            continue;
        case 8: case 9:
            /* Bits 4-5: pending 0, 1 or other; 6: flags bit 0; 7: recoloured;
             * 8: advanced; 9: rewound (op 9); 10: rewind found op 1. */
            path[i] |= (scr->pending[i] == 0 ? 0 : scr->pending[i] == 1 ? 1 : 2) << 4 |
                       ((scr->flags & 1) != 0) << 6;
            if (scr->pending[i] == 0) {
                object = scr->obj;
                ship_event_retarget(&object->list, context->textures, context->texture_base,
                                    (int16_t)rec[0], (int16_t)rec[1]);
                scr->pending[i] = 1;
                if (op == 9 && (scr->flags & 1) != 0) {
                    ++scr->counter[i];
                    if (i == 1 && scr->counter[1] < 8) {
                        path[i] |= 1 << 7;
                        ship_object_recolour(&object->list, animation_recolour_palette_one + scr->counter[1] * 4);
                    } else if (i == 2 && scr->counter[2] < 9) {
                        path[i] |= 1 << 7;
                        ship_object_recolour(&object->list, animation_recolour_palette_two + scr->counter[2] * 4);
                    }
                }
            }
            if (scr->pending[i] != 1)
                continue;
            if (elapsed < (int32_t)(rec[2] - (op == 9 ? 40u : 0u)))
                continue;
            path[i] |= 1 << 8;
            scr->pos[i] = (int16_t)(scr->pos[i] + event_opcode_strides[op + 1]);
            scr->last[i] = event_script_timer;
            scr->pending[i] = 0;
            if (op == 8 || ship_event_operation(scr->stream[i], scr->pos[i], rec) != 6)
                continue;
rewind:
            /* Ops 4-5: bit 4 flags bit 0, bit 5 found op 1. */
            if (op == 9) path[i] |= 1 << 9;
            else path[i] |= ((scr->flags & 1) != 0) << 4;
            scr->pos[i] = 0;
            if ((scr->flags & 1) != 0)
                scr->counter[i] = 0;
            if (ship_event_operation(scr->stream[i], scr->pos[i], rec) == 1) {
                path[i] |= op == 9 ? 1 << 10 : 1 << 5;
                scr->pos[i] = (int16_t)(scr->pos[i] + event_opcode_strides[1]);
                scr->pending[i] = 0;
            }
            continue;
        case 10:
            object = scr->obj;
            ship_event_reroute(&object->list, context->textures, context->texture_base,
                               (int16_t)rec[0], (int16_t)rec[1], context->display_page,
                               context->track_kind);
            continue;
        case 11: {
            uint8_t kind[4];
            ship_asset_put32(kind, rec[0]);
            ship_sound_event_play(context->sound, context->spatial, kind, context->sound_phase);
            scr->pos[i] = (int16_t)(scr->pos[i] + event_opcode_strides[12]);
            scr->last[i] = event_script_timer;
            continue;
        }
        }
    }
    return SHIP_EVENT_OK;
}

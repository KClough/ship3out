/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "control_frame.h"
#include "racer_effects.h"
#include "racer_state.h"
#include <stdbool.h>
#include <stdio.h>
#include "ship_abort.h"
/* Running test: 0 first byte clear, 1 second byte set, 2 stopped. */
static uint32_t run_class(const CountdownState *countdown)
{
    return countdown->halt == 0 ? 0 : countdown->run_on != 0 ? 1 : 2;
}
void ship_control_frame(const ShipControlFrame *frame, int32_t force_input)
{
    Racer *racers = frame->racers;
    const ShipRecordingPlayback *playback = frame->playback;
    CountdownState *countdown = frame->countdown;
    ship_control_latch(racers, frame->count);
    for (int32_t i = 0; i < frame->count; ++i) {
        if (!ship_racer_type_zero_mode_one(racers, i)) {
            continue;
        }
        Racer *racer = &racers[i];
        ship_control_hold(racer, countdown);
        if (force_input == 1 && racer->held_pad_kind == 0) racer->held_pad_kind = 1;
        if (frame->mode == 2) {
            if (run_class(countdown) != 2) {
                ship_recording_play(playback, racers, frame->ships, i);
                if (frame->native_sticks && racer->recording.mode == 3)
                    racer->flags_0c = ship_control_sticks(racer->flags_0c, racer->target_1a, racer->pitch_axis);
            }
        } else {
            ship_control_decode(frame->map, i != frame->viewed, racer);
            if (frame->retail_trial && i == frame->viewed) {
                if ((frame->trial_brakes & 0xff) >= 125) racer->flags_0c |= 0x800;
                if ((frame->trial_brakes >> 8) >= 125) racer->flags_0c |= 0x400;
                /* Retail mode 3 implicitly enables both axes, even on neutral frames.
                 * Resolve D-pad overrides onto those axes before physics and capture. */
                if (racer->control_kind == 3) {
                    if (racer->flags_0c & 0xa0) racer->target_1a = racer->flags_0c & 0x80 ? 0 : 255;
                    if (racer->flags_0c & 0x50) racer->pitch_axis = racer->flags_0c & 0x40 ? 255 : 0;
                }
            } else if (frame->native_sticks && racer->control_kind == 3) {
                racer->flags_0c = ship_control_sticks(racer->flags_0c, racer->target_1a, racer->pitch_axis);
            }
            if (frame->phase == 1 && run_class(countdown) != 2)
                ship_recording_play_remote(playback, racers, frame->ships, i, frame->remote_target);
            if (frame->mode == 1 && run_class(countdown) != 2)
                ship_recording_write(racer, &frame->ships[i], frame->gate_limit, (uint16_t)*playback->speed_scale, frame->clock);
        }
        if (run_class(countdown) != 2 && !(racer->flags_0c & 0x10000) && racer->f39c == frame->reverse)
            racer->f39c = racer->saved_f39c;
    }
    if (frame->link_status != 2) {
        fprintf(stderr, "ship_control_frame: link-cable exchange 80115848 needs serial I/O, which PSY-Z does not implement\n");
        abort();
    }
    *frame->link_timeout = 0;
    ship_racer_input_edges(racers, frame->count, frame->edge_pending, frame->edge_latched);
    for (int32_t i = 0; i < frame->count; ++i) {
        Racer *racer = &racers[i];
        if (!(racer->flags_0c & 0x10000) || frame->mode == 2 || run_class(countdown) == 2) continue;
        void (*current)(ViewCamera *, Racer *) = racer->f39c;
        if (ship_racer_type_zero_mode_one(racers, i) && current != frame->excluded && frame->wrecks[i] == -1
            && (current == frame->chase || current == frame->alternate || current == frame->attached)) {
            racer->saved_f39c = current;
            racer->f39c = frame->reverse;
        }
    }
}

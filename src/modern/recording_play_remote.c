/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_recording.h"
#include "control_map.h"
#include "ship_geometry.h"
#include "ship_abort.h"
void ship_recording_play_remote(const ShipRecordingPlayback *playback, Racer *racers, Ship *ships, int32_t index,
                                int32_t target)
{
    const CountdownState *countdown = playback->countdown;
    if (countdown->halt != 0 && countdown->run_on == 0) return;
    Racer *source = &racers[index], *dest = &racers[target];
    Recording *remote = &source->remote;
    int32_t position = remote->cursor;
    if (position < remote->last_cursor) {
        if (position != 0) {
            uint8_t slot = remote->mode_slot;
            /* Past the offset table retail compares unrelated bytes; see the header. */
            if (slot >= sizeof remote->offsets / sizeof remote->offsets[0]) abort();
            if (remote->offsets[slot] == position) {
                remote->mode = remote->modes[slot];
                remote->mode_slot = (uint8_t)(slot + 1);
            }
        }
        const uint16_t mode = remote->mode;
        const uint16_t *bits = remote->bits;
        position = ship_recording_read_remote_buttons(source, dest, position, bits, playback->speed_scale);
        if (mode == 2 || mode == 3) {
            position = ship_recording_read_remote_1a(source, dest, position, bits);
            if (mode == 3) {
                position = ship_recording_read_remote_1b(source, dest, position, bits);
                if (!playback->retail_remote)
                    dest->flags_0c = ship_control_sticks(dest->flags_0c, dest->target_1a, dest->pitch_axis);
            }
            else if (remote->extra == 1) position = ship_recording_read_remote_19(source, dest, position, bits);
        }
        remote->cursor = position;
        return;
    }
    Ship *ship = &ships[target];
    if (ship->handler == playback->player_handler) {
        ship->boost = 0;
        ship->handler = playback->ai_handler;
        if (position > 0) ship_boost_speed(ships, target);
    }
}

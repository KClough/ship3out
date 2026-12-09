/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_recording.h"
#include "ship_abort.h"

/* 8010427c: the second stream belongs to source while decoded controls
 * belong to target. The end-of-stream handler belongs to the selected ship,
 * not the stream's source racer. */
void ship_recording_playback_remote(Racer *source, Racer *target, Ship *ships,
                                    int32_t selected, const ShipRecordingPreviewPlayback *in)
{
    if ((in->phase1 != 0 && in->phase4 == 0) || in->disabled != 0)
        return;

    Recording *remote = &source->remote;
    int32_t position = remote->cursor;
    if (position < remote->last_cursor) {
        if (position != 0) {
            uint8_t slot = remote->mode_slot;
            if (slot >= 32)
                abort();
            if (remote->offsets[slot] == position) {
                remote->mode = remote->modes[slot];
                remote->mode_slot = (uint8_t)(slot + 1u);
            }
        }
        position = ship_recording_read_remote_buttons(source, target, position, remote->bits, in->speed_scale);
        if ((uint32_t)remote->mode - 2u < 2u) {
            position = ship_recording_read_remote_1a(source, target, position, remote->bits);
            if (remote->mode == 2) {
                if (remote->extra == 1)
                    position = ship_recording_read_remote_19(source, target, position, remote->bits);
            } else {
                position = ship_recording_read_remote_1b(source, target, position, remote->bits);
            }
        }
        remote->cursor = position;
        return;
    }

    if ((uint32_t)selected >= 15)
        abort();
    Ship *ship = &ships[selected];
    if (ship->handler == in->player) {
        ship->boost = 0;
        ship->handler = in->ai;
        if (position > 0) {
            if (!in->on_end)
                abort();
            in->on_end(ships, selected);
        }
    }
}

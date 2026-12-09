/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_recording.h"
#include "ship_abort.h"

/* 801044cc: local playback. Keep the retail distinction between stopping
 * without consuming a frame and reaching the end of the recorded cursor.
 * The calling scene owns all policy, callback identities and bitstream RAM. */
void ship_recording_playback(Racer *racer, Ship *ships, int32_t index,
                             const ShipRecordingPreviewPlayback *in)
{
    if ((in->phase1 != 0 && in->phase4 == 0) || in->disabled != 0)
        return;

    Recording *recording = &racer->recording;
    int32_t position = recording->cursor;
    if (position < recording->last_cursor && recording->stopped == 0) {
        if (position != 0) {
            uint8_t slot = recording->mode_slot;
            /* Retail spills past the 32-entry offset table; never use host
             * padding or a neighbouring native pointer as recorded data. */
            if (slot >= 32)
                abort();
            if (recording->offsets[slot] == position) {
                recording->mode = recording->modes[slot];
                recording->mode_slot = (uint8_t)(slot + 1u);
            }
        }
        position = ship_recording_read_buttons(racer, position, recording->bits, in->speed_scale);
        if ((uint32_t)recording->mode - 2u < 2u) {
            position = ship_recording_read_1a(racer, position, recording->bits);
            if (recording->mode == 2) {
                if (recording->extra == 1)
                    position = ship_recording_read_19(racer, position, recording->bits);
            } else {
                position = ship_recording_read_1b(racer, position, recording->bits);
            }
        }
        recording->cursor = position;
        return;
    }

    recording->stopped = 1;
    if ((uint32_t)index >= 15)
        abort();
    Ship *ship = &ships[index];
    if (ship->handler == in->player) {
        ship->handler = in->ai;
        if (!in->on_end)
            abort();
        in->on_end(ships, index);
        ship->boost = 0;
    }
}

/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_recording.h"
#include "ship_geometry.h"
#include "ship_abort.h"
void ship_recording_play(const ShipRecordingPlayback *playback, Racer *racers, Ship *ships, int32_t index)
{
    const CountdownState *countdown = playback->countdown;
    if (countdown->halt != 0 && countdown->run_on == 0) return;
    Racer *racer = &racers[index];
    Recording *recording = &racer->recording;
    int32_t cursor = recording->cursor;
    if (cursor < recording->last_cursor && recording->stopped == 0) {
        if (cursor != 0) {
            uint8_t slot = recording->mode_slot;
            /* Past the offset table retail compares unrelated bytes; see the header. */
            if (slot >= sizeof recording->offsets / sizeof recording->offsets[0]) abort();
            if (recording->offsets[slot] == cursor) {
                recording->mode = recording->modes[slot];
                recording->mode_slot = (uint8_t)(slot + 1);
            }
        }
        const uint16_t mode = recording->mode;
        const uint16_t *bits = recording->bits;
        cursor = ship_recording_read_buttons(racer, cursor, bits, playback->speed_scale);
        if (mode == 2 || mode == 3) {
            cursor = ship_recording_read_1a(racer, cursor, bits);
            if (mode == 3) cursor = ship_recording_read_1b(racer, cursor, bits);
            else if (recording->extra == 1) cursor = ship_recording_read_19(racer, cursor, bits);
        }
        recording->cursor = cursor;
        return;
    }
    recording->stopped = 1;
    Ship *ship = &ships[index];
    if (ship->handler == playback->player_handler) {
        ship->handler = playback->ai_handler;
        ship_boost_speed(ships, index);
        ship->boost = 0;
    }
}

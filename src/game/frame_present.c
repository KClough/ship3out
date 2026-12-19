/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "frame_present.h"
#include "pal.h"
#include "ship_abort.h"

void ship_frame_audio(ShipSoundState *sound, const CountdownState *countdown)
{
    /* Own the caller's work at its real boundaries, including the return
     * after a field wait. */
    ship_psyz_advance_by(2);
    ship_psyz_advance_atomic(2);
    ship_sound_update(sound, ship_countdown(countdown->halt, countdown->countdown_phase));
}

void ship_frame_flip(ShipFramePresentation *presentation, const int32_t *loading)
{
    ship_psyz_advance_by(1);
    uint16_t page = (uint16_t)((presentation->page + 1) & 1);
    ship_psyz_advance_by(4);
    presentation->page = page;
    ship_psyz_advance_atomic(2);
    ship_psyz_advance_by(1);
    ship_psyz_advance_atomic(2);
    ship_frame_barrier(presentation->frame, &presentation->display->display[page]);
#ifdef SHIP_PSX
    int32_t wait = *loading == 0;
#else
    if (presentation->frame->fast_menu) Psyz_GpuField();
    if (page == 0) ship_psyz_advance_atomic(2);
    else ship_psyz_advance_by(1);
    const bool deferred = presentation->frame->fixed_race && presentation->frame->defer_race_flip;
    if (presentation->frame->fixed_race && !deferred) ship_frame_flush_race(presentation->frame);
    int32_t wait = *loading == 0 && !deferred;
#endif
    ship_psyz_advance_by(2);
    ship_psyz_advance_atomic(2);
    if (wait) {
        ship_psyz_advance_atomic(2);
        ship_frame_wait(presentation->frame);
    }
    ship_psyz_advance_by(2);
    ship_psyz_advance_atomic(2);
}

void ship_frame_present(ShipFramePresentation *presentation, const int32_t *loading)
{
    if (!presentation || !presentation->frame || !presentation->display ||
        !presentation->sound || !presentation->countdown || !loading) abort();
    ship_frame_audio(presentation->sound, presentation->countdown);
    ship_frame_flip(presentation, loading);
}

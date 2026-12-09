/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_RECORDING_RESTART_H
#define SHIP_MODERN_RECORDING_RESTART_H
#include "ship_construction.h"
#include "recording.h"

typedef struct {
    ShipRaceConstruction *grid;
    Racer *racers;                    /* same fifteen owners as grid->racers */
    uint8_t *classes, *entrants;       /* copy fifteen bytes; entrants also backs grid->count */
                                     /* grid->entrants aliases entrants; byte 15 survives */
    uint32_t seed, random, query_seed; /* 80173a90, 80173a98, 80173a8c */
    int32_t selected, reset;          /* 80194b28, 8018ae84 */
    uint16_t racer_count;             /* 80198628, at most fifteen backed rows */
    void (*start_handler)();          /* actual native identity of 801196cc */
    void (*camera_handler)();         /* actual native identity of 800f2ff4 */
} ShipRecordingRestart;

/* 801049ac: restore both fifteen-byte slot tables, run the complete native
 * grid constructor, then clear only recording history +0x14..+0x18. Sources
 * are the typed local/remote Recording owners, never native Racer byte offsets.
 * Ship classes themselves are retained, as in retail. */
void ship_recording_grid_restore(ShipRecordingRestart *, Recording *);
/* 801029ec: every type-zero/mode-one racer restores its local recording,
 * except race_mode == 1, which restores its remote recording onto selected.
 * Repeated eligible sources rebuild the grid in order; last source seeds and
 * slot tables win. Remote owner and selected control/handler owner may differ.
 * Retains all unmentioned fields/streams and always clears reset, even empty.
 * Reached selected indices must be 0..14; handlers are caller-bound identities. */
void ship_recording_restart(ShipRecordingRestart *);
#endif

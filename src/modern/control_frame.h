/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_CONTROL_FRAME_H
#define SHIP_MODERN_CONTROL_FRAME_H
#include "racer_recording.h"
#include <stdint.h>

/* Inputs of the per-frame control driver 801344f8. playback carries the
 * speed_scale word (80173af8) and the ship handler identities and names the
 * same countdown; the camera handlers are compared and installed, never called. */
typedef struct {
    Racer *racers;                                /* 801910e0 */
    Ship *ships;                                  /* 801d7038 */
    uint16_t count;                               /* 80198628 */
    const ShipControlMap *map;
    CountdownState *countdown;                    /* 801d1b3c, also playback->countdown */
    const ShipRecordingPlayback *playback;
    int32_t mode;                                 /* 801973cc: 1 records, 2 replays */
    int32_t phase;                                /* 80194b90 */
    int32_t viewed;                               /* 8019be44 */
    int32_t remote_target;                        /* 80194b28 */
    uint8_t gate_limit;                           /* 801ce98c[801910cc] */
    int32_t clock;                                /* 80173aec */
    uint8_t link_status;                          /* 8018f08c */
    int32_t *link_timeout;                        /* 80174918 */
    uint8_t *edge_pending;                        /* 80175ce4 */
    int8_t *edge_latched;                         /* 80175ce5 */
    const int32_t *wrecks;                        /* 801e9da4 */
    void (*reverse)(ViewCamera *, Racer *);       /* 800e9510 */
    void (*chase)(ViewCamera *, Racer *);         /* 800e8e14 */
    void (*alternate)(ViewCamera *, Racer *);     /* 800e913c */
    void (*attached)(ViewCamera *, Racer *);      /* 800ea760 */
    void (*excluded)(ViewCamera *, Racer *);      /* 800e98cc */
    bool retail_trial;
    uint16_t trial_brakes;
    bool native_sticks;                          /* native D-pad overrides and neutral-stick filtering */
} ShipControlFrame;

/* 801344f8. Latches every racer's controls (8011aba8). Each type-zero
 * mode-one racer (80134964) then:
 * - takes held buttons (8011b884);
 * - with force_input 1 and kind unknown_30 zero, gets kind 1;
 * - in mode 2, replays its recording (801044cc) while the countdown runs;
 * - otherwise decodes its pad as player 0 when it is viewed, else player 1
 *   (8011ac04). In phase 1 it plays the remote recording onto remote_target
 *   (8010427c), and in mode 1 it records (80103dcc), each while the
 *   countdown runs;
 * - while the countdown runs without flag 0x10000, a reverse camera returns
 *   to saved_f39c.
 * The countdown runs while halt is zero or run_on nonzero,
 * re-read at every test. Then link_timeout is cleared and input edges are
 * taken (8011bd4c). Finally, outside mode 2 with the countdown running,
 * each such racer with flag 0x10000, a wreck counter of -1 and a chase,
 * alternate or attached camera saves that handler and installs reverse;
 * excluded is never replaced.
 * link_status other than 2 selects the two-console link exchange 80115848,
 * which needs serial I/O that PSY-Z does not implement: that aborts. */
void ship_control_frame(const ShipControlFrame *, int32_t force_input);

#endif

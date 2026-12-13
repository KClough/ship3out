#ifndef COUNTDOWN_STATE_H
#define COUNTDOWN_STATE_H

#include <psyz/types.h>

typedef struct {
    u8 countdown_phase; /* 99%: Phase 3 shows countdown text; a nonzero phase can gate updates. */
    u8 started;      /* 801d1b3d: 0 before launch, 1 racing, 2 finished */
    u8 halt;         /* 801d1b3e: 0 racing, 1 pause menu, 2 quit, 3 restart,
                      * 5 replay, 8 next race, 9 league over (link) */
    u8 no_pad;       /* 801d1b3f: the controlled racer has no pad */
    u8 pause_owner;  /* 801d1b40: index of the player who paused */
    u8 run_on;       /* 801d1b41: race frames still run after a halt; the
                      * 8012268c exit loop decrements it */
    u8 halt_changed; /* 801d1b42: set with each halt; 80115848 sends it to
                      * the link peer (8017492d) */
    u8 unknown_07;
    s16 countdown;
    u8 exit_timer; /* 99%: Controls immediate or delayed race exit. */
    u8 unknown_0b;
    u8 link_setup_state; /* Retail 801d1b48: front-end state sent in link setup packet byte 7. */
} CountdownState;

extern CountdownState race_countdown_state;

#endif

/* M, the native machine: the window's child process, or a thread of the
 * window's process (always, in the browser). */
#ifndef WIPE_MACHINE_M_H
#define WIPE_MACHINE_M_H

#include <stdbool.h>
#include <stddef.h>

/* An in-memory link to the window. */
typedef struct {
    void *context;
    /* Moves all `bytes`, blocking; false once the window is gone. */
    bool (*transfer)(void *context, void *data, size_t bytes, bool writing);
} MachineLink;

/* argv as the window starts it: PROGRAM ASSETS DITHER m none|semantic MUSIC.
 * A program passes no link and talks on LINK_FD; a thread passes its link
 * and has no fork snapshots. M's state is
 * process-wide: one M per process, started once. */
int machine_m_main(int argc, char **argv, const MachineLink *link);

#endif

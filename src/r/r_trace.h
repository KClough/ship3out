/* dev: SHIP3OUT_R_TRACE=FILE, the presentation values R derives from each
 * scene it reads, for offline analysis; goes with the harness. */
#ifndef WIPE_R_TRACE_H
#define WIPE_R_TRACE_H

#include "../scene/scene.h"

#include <stdbool.h>
#include <stdint.h>

/* Opens FILE from SHIP3OUT_R_TRACE; false when unset. Exits on failure. */
bool r_trace_open(void);
/* One CSV row per breathing value in a race scene just read. */
void r_trace_scene(const DecodedScene *scene, uint32_t race_clock);
void r_trace_close(void);

#endif

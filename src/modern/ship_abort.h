/* M's <stdlib.h>: include this instead, so each bare abort() names its site
 * on stderr, then raises SIGABRT as before. Not force-included: that would
 * pull system headers in ahead of per-file feature-test macros. */
#ifndef SHIP_MODERN_SHIP_ABORT_H
#define SHIP_MODERN_SHIP_ABORT_H

#include <stdio.h>
#include <stdlib.h>

static inline _Noreturn void ship_abort_at(const char *file, int line, const char *function)
{
    fprintf(stderr, "M aborted at %s:%d in %s\n", file, line, function);
    fflush(stderr);
    (abort)();
}

#define abort() ship_abort_at(__FILE__, __LINE__, __func__)

#endif

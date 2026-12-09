/* The link between the window and a machine thread in its process: two byte
 * streams with a socket's blocking semantics, so the wire format stays the
 * one a machine process speaks. */
#ifndef WIPE_LINK_PIPE_H
#define WIPE_LINK_PIPE_H

#include <stdbool.h>
#include <stddef.h>

typedef struct LinkPipe LinkPipe;

LinkPipe *link_pipe_create(void);

/* Moves all `bytes`, blocking; `machine` names the calling side. A read
 * drains what was written before a close; otherwise false once closed. */
bool link_pipe_transfer(LinkPipe *pipe, bool machine, void *data, size_t bytes, bool writing);

/* Ends both streams and wakes the other side. */
void link_pipe_close(LinkPipe *pipe);

/* After both sides are done with it. */
void link_pipe_destroy(LinkPipe *pipe);

#endif

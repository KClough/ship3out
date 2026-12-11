#ifndef SHIP_MR_OT_H
#define SHIP_MR_OT_H

#include "renderer.h"
#include "../mr_raster.h"
#include "../r/r_scene.h"

_Static_assert(sizeof(RNativeTag)==sizeof(ShipOrderingTag) &&
    offsetof(RNativeTag,next)==offsetof(ShipOrderingTag,tag) &&
    offsetof(RNativeTag,words)==offsetof(ShipOrderingTag,len), "decoded packet tag ABI");

static inline void mr_link_run(const RScene *scene,const RNativeRun *run,ShipOrderingTag *ot)
{
    RNativeTag *tail=(void *)(scene->native_packets+run->last);
    tail->next=getaddr(ot+run->bucket);
    setaddr(ot+run->bucket,scene->native_packets+run->first);
}

/* The native OT links stable packet addresses. Walk it in display order
 * directly into GP0; don't flatten the table or copy a command buffer. */
static inline void mr_submit_ot(const ShipOrderingTag *head)
{
    for (;;) {
        unsigned count = getlen(head);
        if (count) mr_raster_words((const uint32_t *)(head + 1), count);
        if (isendprim(head)) break;
        head = nextPrim(head);
    }
}

#endif

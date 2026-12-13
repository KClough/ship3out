#ifndef SHIP_CLASSIC_OT_H
#define SHIP_CLASSIC_OT_H

#include "renderer.h"
#include "../classic_raster.h"
#include "../r/r_scene.h"

_Static_assert(sizeof(RClassicTag)==sizeof(ShipOrderingTag) &&
    offsetof(RClassicTag,next)==offsetof(ShipOrderingTag,tag) &&
    offsetof(RClassicTag,words)==offsetof(ShipOrderingTag,len), "decoded packet tag ABI");

static inline void classic_link_run(const RScene *scene,const RClassicRun *run,ShipOrderingTag *ot)
{
    RClassicTag *tail=(void *)(scene->classic_packets+run->last);
    tail->next=getaddr(ot+run->bucket);
    setaddr(ot+run->bucket,scene->classic_packets+run->first);
}

/* The native OT links stable packet addresses. Walk it in display order
 * directly into GP0; don't flatten the table or copy a command buffer. */
static inline void classic_submit_ot(const ShipOrderingTag *head)
{
    for (;;) {
        unsigned count = getlen(head);
        if (count) classic_raster_words((const uint32_t *)(head + 1), count);
        if (isendprim(head)) break;
        head = nextPrim(head);
    }
}

#endif

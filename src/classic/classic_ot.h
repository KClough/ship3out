#ifndef SHIP_CLASSIC_OT_H
#define SHIP_CLASSIC_OT_H

#include "renderer.h"
#include "classic_raster.h"
#include "../scene/scene.h"

_Static_assert(sizeof(ClassicTag)==sizeof(ShipOrderingTag) &&
    offsetof(ClassicTag,next)==offsetof(ShipOrderingTag,tag) &&
    offsetof(ClassicTag,words)==offsetof(ShipOrderingTag,len), "decoded packet tag ABI");

static inline void classic_link_run(const DecodedScene *scene,const ClassicRun *run,ShipOrderingTag *ot)
{
    ClassicTag *tail=(void *)(scene->classic.packets+run->last);
    tail->next=getaddr(ot+run->bucket);
    setaddr(ot+run->bucket,scene->classic.packets+run->first);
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

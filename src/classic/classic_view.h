#ifndef SHIP_CLASSIC_VIEW_H
#define SHIP_CLASSIC_VIEW_H
#include "classic_circuit.h"
#include "classic_models.h"
#include "classic_ot.h"
#include "classic_sky.h"

/* All insertions use Classic's LIFO order, including mid-frame model flushes.
 * No command sorting, projected-vertex matching or intermediate colour target. */
static inline void classic_view_submit(ClassicCircuit *c,ClassicSky *sky,const DecodedScene *s,unsigned v,
                                       double blend,ClassicDrawPackets packets,ClassicGlowView *glow,ShipRenderer *r)
{
    const DecodedView *view=s->views+v;
    for (unsigned i=1;i<SCENE_CLASSIC_BUCKETS;++i) {
        setaddr(r->ot+i,r->ot+i-1); setlen(r->ot+i,0);
    }
    setaddr(r->ot,0xffffff); setlen(r->ot,0);
    const ClassicPackets *list=&s->classic.retained;
    if (s->field.head.flags & SCENE_FIELD_UI) {
        for (size_t i=view->classic.runs_first;i<view->classic.runs_end;++i)
            classic_link_run(packets.retained,list->runs+i,r->ot);
        return;
    }
    for (size_t i=view->classic.runs_first;i<view->classic.runs_end && list->runs[i].stage==SCENE_CLASSIC_EARLY;++i)
        classic_link_run(packets.retained,list->runs+i,r->ot);
    classic_circuit_strips(c,s,v,blend,r);
    classic_models_submit(s,v,blend,true,packets,glow,r);
    classic_circuit_batches(c,s,v,blend,r);
    classic_models_submit(s,v,blend,false,packets,glow,r);
    classic_sky_submit(sky,s,v,blend,r->ot+SCENE_CLASSIC_BUCKETS-1);
    size_t final=view->classic.runs_end;
    while (final>view->classic.runs_first && list->runs[final-1].stage==SCENE_CLASSIC_FINAL) --final;
    for (;final<view->classic.runs_end;++final) classic_link_run(packets.retained,list->runs+final,r->ot);
}
#endif

#ifndef SHIP_MR_VIEW_H
#define SHIP_MR_VIEW_H
#include "mr_circuit.h"
#include "mr_models.h"
#include "mr_ot.h"
#include "mr_sky.h"

/* All insertions use Classic's LIFO order, including mid-frame model flushes.
 * No command sorting, projected-vertex matching or intermediate colour target. */
static inline void mr_view_submit(MrCircuit *c,MrSky *sky,const RScene *s,unsigned v,double blend,ShipRenderer *r)
{
    const RView *view=s->views+v;
    for (unsigned i=1;i<SCENE_NATIVE_BUCKETS;++i) {
        setaddr(r->ot+i,r->ot+i-1); setlen(r->ot+i,0);
    }
    setaddr(r->ot,0xffffff); setlen(r->ot,0);
    for (size_t i=view->runs_first;i<view->runs_end && s->native_runs[i].stage==SCENE_NATIVE_EARLY;++i)
        mr_link_run(s,s->native_runs+i,r->ot);
    mr_circuit_strips(c,s,v,blend,r);
    mr_models_submit(s,v,blend,true,r);
    mr_circuit_batches(c,s,v,blend,r);
    mr_models_submit(s,v,blend,false,r);
    mr_sky_submit(sky,s,v,blend,r->ot+SCENE_NATIVE_BUCKETS-1);
    size_t final=view->runs_end;
    while (final>view->runs_first && s->native_runs[final-1].stage==SCENE_NATIVE_FINAL) --final;
    for (;final<view->runs_end;++final) mr_link_run(s,s->native_runs+final,r->ot);
}
#endif

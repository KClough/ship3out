#ifndef SHIP_CLASSIC_VIEW_H
#define SHIP_CLASSIC_VIEW_H
#include "classic_circuit.h"
#include "classic_models.h"
#include "classic_ot.h"
#include "classic_sky.h"

/* All insertions use Classic's LIFO order, including mid-frame model flushes.
 * No command sorting, projected-vertex matching or intermediate colour target. */
static inline void classic_view_submit(ClassicCircuit *c,ClassicSky *sky,const RScene *s,unsigned v,double blend,ShipRenderer *r)
{
    const RView *view=s->views+v;
    for (unsigned i=1;i<SCENE_CLASSIC_BUCKETS;++i) {
        setaddr(r->ot+i,r->ot+i-1); setlen(r->ot+i,0);
    }
    setaddr(r->ot,0xffffff); setlen(r->ot,0);
    for (size_t i=view->runs_first;i<view->runs_end && s->classic_runs[i].stage==SCENE_CLASSIC_EARLY;++i)
        classic_link_run(s,s->classic_runs+i,r->ot);
    classic_circuit_strips(c,s,v,blend,r);
    classic_models_submit(s,v,blend,true,r);
    classic_circuit_batches(c,s,v,blend,r);
    classic_models_submit(s,v,blend,false,r);
    classic_sky_submit(sky,s,v,blend,r->ot+SCENE_CLASSIC_BUCKETS-1);
    size_t final=view->runs_end;
    while (final>view->runs_first && s->classic_runs[final-1].stage==SCENE_CLASSIC_FINAL) --final;
    for (;final<view->runs_end;++final) classic_link_run(s,s->classic_runs+final,r->ot);
}
#endif

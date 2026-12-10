/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "resident_game.h"
#include "ship_abort.h"
#include <string.h>

void ship_recording_initialize(const ShipRecordingInit *in, int32_t index, Recording *rec)
{
    if ((uint32_t)index>=15u || !rec || !rec->bits)
        abort();
    const Racer *r=&in->racers[index];
    rec->rng_seed=in->seed_a;
    rec->pickup_rng_state=in->seed_b;
    rec->extra=(uint8_t)(in->views[index!=in->viewed][1]>0x8fefu);
    rec->cursor=0;
    rec->last_cursor=0;
    rec->mode=r->control_kind;
    rec->stopped=0;
    rec->modes[0]=r->control_kind;
    rec->mode_slot=0;
    rec->previous_pitch_axis=0;
    rec->previous_steer_axis=0;
    rec->previous_action_5_axis=0;
    rec->offsets[0]=0;
    rec->previous_button_word=0;
    rec->track_id=in->setup->track_id;
    rec->speed_class=in->setup->speed_class;
    rec->clock=999999;
    rec->race_phase=(uint8_t)in->phase;
    rec->racer_count=in->setup->entrant_count;
    memcpy(rec->classes,in->classes,15);
    memcpy(rec->ships,in->ships,15);
    memset(rec->bits,0,0x3000u);
}
/* 80104858 begins the remote recordings (DAT_801912e4 = Racer+0x204). */
void ship_recording_begin_remote(const ShipRecordingInit *in)
{
    if (in->count>15 || !in->selected) abort();
    *in->selected=1;
    if (in->phase == 1 && !in->no_local_start)
        for (unsigned i=0;i<in->count;++i)
            if (in->racers[i].control_type==0 && in->racers[i].participant_enabled==1)
                ship_recording_initialize(in,(int32_t)i,in->remote[i]);
}
/* 801048f8 begins the racers' own recordings (DAT_801911f8 = Racer+0x118). */
void ship_recording_begin_local(const ShipRecordingInit *in, int32_t mode)
{
    if (in->count>15 || !in->remote_pending || !in->remote_mode) abort();
    for (unsigned i=0;i<in->count;++i)
        if (in->racers[i].control_type==0 && in->racers[i].participant_enabled==1)
            ship_recording_initialize(in,(int32_t)i,in->local[i]);
    *in->remote_pending=0;
    if (mode==1) *in->remote_mode=2;
}

void ship_resident_pool_register(ShipResidentPool pools[3], int32_t slot,
                                 uint8_t *base, int32_t bytes)
{
    if (slot<0 || slot>=3) abort();
    pools[slot].base=base;
    pools[slot].capacity=(uint32_t)bytes & ~3u;
    /* Retail does not initialize this arena's cursor here. */
}
int32_t ship_legacy_count_guard(VECTOR pos, int32_t count)
{
    (void)pos;
    if (!count) abort();
    return count;
}
static void swap_pair(uint8_t *p)
{
    uint8_t t=p[0];p[0]=p[1];p[1]=t;
}
int32_t ship_primitive_swap(uint8_t *p,
                            void (*bad_kind)(uint8_t,void *),void *context)
{
    switch(p[0]) {
    case 6: swap_pair(p+10); return 0;
    case 2: case 4: case 8: swap_pair(p+2); return 0;
    case 10: case 11:
        swap_pair(p+2); swap_pair(p+4); swap_pair(p+6); swap_pair(p+8);
        return 0;
    case 1: case 3: case 5: case 7: return 0;
    default:
        if (!bad_kind) abort();
        bad_kind(p[0],context);
        return 1;
    }
}
int32_t ship_racers_all_inactive(const Racer *racers,uint16_t count)
{
    for(unsigned i=0;i<count;++i)
        if(!racers[i].control_type && !racers[i].destroyed)
            return 0;
    return 1;
}
void ship_scene_select(ShipSceneSelection *record,ShipSceneSelection **selected,
                       int32_t blocked,uint32_t value)
{
    if(!blocked) {
        record->sub->value=value;
        *selected=record;
    } else *selected=NULL;
}
void ship_controller_masks_initialize(const ShipControllerMasks *in)
{
    static const uint16_t masks[8][3]={
        {0x1000,0,0x1000},
        {0x2000,0x8ff0,0x2000},
        {0x8000,0x1000,0x8000},
        {0x0200,0x0800,0x0200},
        {0x0100,0x8ff2,0x0100},
        {0x4000,0x8ff1,0x4000},
        {0x0800,0x2000,0x0800},
        {0x0400,0,0x0400}
    };
    /* Exact retail write ordering: all first columns, then second and
     * third, repeated for the two pad profiles. */
    for(unsigned row=0;row<2;++row)
        for(unsigned col=0;col<3;++col)
            for(unsigned kind=0;kind<8;++kind)
                in->table[kind][row*3+col]=masks[kind][col];
}

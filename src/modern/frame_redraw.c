/* Native, no retail counterpart: Classic's picture for a switch away from R. */
#include "frame.h"
#include "scene_record.h"
#include "wipe/gpu.h"

static bool live(const ShipFrame *frame,int32_t index)
{
    for(int32_t i=(frame->tail+1)&7;i!=frame->head;i=(i+1)&7)
        if(i==index)return true;
    return false;
}

static bool live_buffer(const ShipFrame *frame,int32_t kind)
{
    for(int32_t i=(frame->tail+1)&7;i!=frame->head;i=(i+1)&7)
        if(frame->commands[i].kind==kind)return true;
    return false;
}

bool ship_frame_redraw(ShipFrame *frame,uint32_t scene,int *x,int *y)
{
    if(!scene)return false;
    int32_t target=-1;
    for(int32_t i=0;i<8;++i){
        const ShipFrameCommand *command=&frame->commands[i];
        if(command->kind==-1 && command->display && frame->queued_scene[i]==scene &&
           (target<0 || command->sequence>frame->commands[target].sequence))target=i;
    }
    if(target<0)return false;
    /* Its draws run back to the barrier before it, each in its own buffer and
     * all retired: a live one would draw again. */
    uint16_t buffers=0;
    bool skipped=false;
    uint32_t sequence=frame->commands[target].sequence,first=sequence;
    for(int32_t i=(target+7)&7;;i=(i+7)&7){
        const ShipFrameCommand *command=&frame->commands[i];
        if(i==target || command->sequence!=--sequence)return false;
        if(command->kind==-1)break;
        if(command->kind<0 || command->kind>=frame->count || buffers&(1u<<command->kind) ||
           live(frame,i))return false;
        buffers|=(uint16_t)(1u<<command->kind);
        skipped|=command->skipped;
        first=sequence;
    }
    /* Uploads after its first draw change its textures, and a later claim
     * rebuilds its buffers. The picture after the next one may have drawn
     * over its page or changed what its tables link. */
    const uint32_t last=frame->commands[target].sequence;
    uint32_t next=0,newest=0;
    for(int32_t i=0;i<8;++i){
        const ShipFrameCommand *command=&frame->commands[i];
        if(command->sequence<=first)continue;
        if(command->kind==-2)return false;
        if(command->sequence<=last)continue;
        if(command->kind==-1){
            if(!next || command->sequence<next)next=command->sequence;
        }else{
            if(buffers&(1u<<command->kind))return false;
            if(command->sequence>newest)newest=command->sequence;
        }
    }
    bool building=false;
    for(int32_t k=0;k<frame->count;++k){
        if(!frame->buffers[k].claimed || live_buffer(frame,k))continue;
        if(buffers&(1u<<k))return false;
        building=true;
    }
    if(next && (building || newest>next))return false;
    if(skipped){
        /* Views that were drawn stay; draw the skipped ones in queue order. */
        gpu_aside_begin();
        for(uint32_t s=first;s<last;++s)
            for(int32_t i=0;i<8;++i){
                const ShipFrameCommand *command=&frame->commands[i];
                if(command->sequence!=s || !command->skipped || command->kind<0)continue;
                const ShipOrderingTag *tag=&frame->buffers[command->kind].ot[1073];
                for(;;){
                    if(getlen(tag))gpu_gp0_list((const uint32_t *)(tag+1),getlen(tag));
                    if(isendprim(tag))break;
                    tag=nextPrim(tag);
                }
            }
        gpu_aside_end();
        for(int32_t i=(target+7)&7;frame->commands[i].kind!=-1;i=(i+7)&7)
            frame->commands[i].skipped=false;
        ship_scene_drawn(scene);
    }
    *x=frame->commands[target].display->disp.x;
    *y=frame->commands[target].display->disp.y;
    return true;
}

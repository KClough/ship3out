/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "frame_internal.h"
#include "ship_abort.h"
void ship_frame_resize(ShipFrame *frame,heap_blk *heap,int32_t count)
{
    const uint32_t clamped=count>=4;
    if(clamped)count=3;
    assert(count>=0);
    ship_frame_enter(frame);
    if(count<frame->count){
        for(int32_t i=frame->count-1;i>=count;--i){
            ShipFrameBuffer *buffer=&frame->buffers[i];
            ship_heap_free(heap,(uintptr_t)buffer->ot);
            ship_heap_free(heap,(uintptr_t)buffer->packets);
#if !defined(SHIP_PSX) && !defined(SHIP_DS3D)
            ship_heap_free(heap,(uintptr_t)buffer->quads);
            ship_heap_free(heap,(uintptr_t)buffer->triangles);
#endif
        }
    }
    if(frame->count<count){
        for(int32_t i=frame->count;i<count;++i){
            ShipFrameBuffer *buffer=&frame->buffers[i];
            buffer->ot=ship_heap_alloc_rear(heap,1074*sizeof *buffer->ot);
#ifdef SHIP_PSX
            PsxPacketPage *page = ship_heap_alloc_rear(heap, sizeof *page);
            if (!buffer->ot || !page) abort();
            buffer->packets = page->packets;
            buffer->quads = page->quads;
            buffer->triangles = page->triangles;
#else
            buffer->packets=ship_heap_alloc_rear(heap,SHIP_FRAME_PACKET_BYTES);
#ifdef SHIP_DS3D
            /* hw_track queues strip jobs in packets, not FT4/FT3 pools. */
            if(!buffer->ot || !buffer->packets)abort();
            buffer->quads=NULL;
            buffer->triangles=NULL;
#else
            buffer->quads=ship_heap_alloc_rear(heap,750*sizeof *buffer->quads);
            buffer->triangles=ship_heap_alloc_rear(heap,190*sizeof *buffer->triangles);
            if(!buffer->ot || !buffer->packets || !buffer->quads || !buffer->triangles)abort();
#endif
#endif
#ifndef SHIP_DS3D
            for(unsigned j=0;j<750;++j)SetPolyFT4(&buffer->quads[j]);
            for(unsigned j=0;j<190;++j)SetPolyFT3(&buffer->triangles[j]);
#endif
            buffer->claimed=0;ClearOTagR(buffer->ot,1074);
        }
    }
    frame->count=count;
    ship_frame_leave(frame);
}

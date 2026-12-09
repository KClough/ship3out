/* Retail instructions, without SDK bindings, versus native ring ownership. */
#include <assert.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cd_stream.h"
#include "movie_stream.h"

#define GUARD 32u
#define STACK 0x801ff000u
#define OUTPUT 0x80040000u
#define MOVIE 0x80041000u
enum { EMU, INTR, CCHANNEL, CHANNEL, FRAME, RGB, END, MASK, FINAL,
       WRITE, READY_INDEX, READ, SIZE, START, MODE, FRAME_ID, FIELDS };
enum { SET, CLEAR, STREAM, SET_MASK, READY, NEXT, FREE, BACK, TO_POS, TO_INT, MOVIE_NEXT, RECEIVE };
static FILE *output;
static unsigned sectors, calls, sequences;
static uint8_t *pools[2];
static MovieState *movie;
#define RECEIVE_BYTES (8u*2048u)
static uint8_t *receive_source;
static uintptr_t receive_base;
static volatile int32_t *const fields[FIELDS] = {
    NULL,&StCdIntrFlag,&CChannel,&StCHANNEL,&Stframe_no,&StRgb24,
    &StEndFrame,&StSTART_FLAG,&StFinalSector,&StRingIdx1,&StRingIdx2,&StRingIdx3,
    &StRingSize,&StStartFrame,&StMode,&next_frameid
};
static u_long *next_data,*next_header;
static CdlLOC location;
static int32_t fade;
static uint32_t field(unsigned i)
{
    return (uint32_t)*fields[i];
}
static void set(unsigned i,uint32_t value)
{
    *fields[i]=(int32_t)value;
}
static uintptr_t ring_address(unsigned owner)
{
    return (uintptr_t)(pools[owner]+GUARD);
}
static StHEADER *ring(unsigned owner) { return (StHEADER *)(pools[owner]+GUARD); }
static void raw(const void *p,size_t size) { assert(fwrite(p,1,size,output)==size); }
static void emit(uint32_t value) { uint8_t bytes[4]={value,value>>8,value>>16,value>>24}; raw(bytes,4); }
static void pointer(uintptr_t value)
{
    if(!value){emit(0);emit(0);return;}
    for(unsigned i=0;i<2;++i){uintptr_t base=ring_address(i);
        if(value>=base-GUARD&&value<=base+sectors*2048u+GUARD){emit(i+1);emit((uint32_t)(value-base));return;}}
    if(receive_source&&value>=receive_base-GUARD&&value<=receive_base+RECEIVE_BYTES+GUARD){
        emit(3);emit((uint32_t)(value-receive_base));return;}
    abort();
}
#include "psyz_cd_stream_receive.inc"
static void movie_dump(void)
{
    for(unsigned i=0;i<2;++i)emit(movie->vlc_size[i]);
    for(unsigned i=0;i<2;++i)pointer((uintptr_t)movie->vlc_buf[i]);
    emit(movie->vlc_id);
    for(unsigned i=0;i<2;++i)pointer((uintptr_t)movie->img_buf[i]);
    emit(movie->img_id);raw(movie->buffers,sizeof movie->buffers);
    emit(movie->index);emit((uint16_t)movie->current_x);emit((uint16_t)movie->current_y);
    emit((uint16_t)movie->slice_w);emit((uint16_t)movie->slice_h);
    emit(movie->busy);emit(movie->scaled);emit(movie->first_column);emit(movie->state);
    emit((uint16_t)movie->offset_x);emit((uint16_t)movie->offset_y);
    assert(!movie->environments);pointer((uintptr_t)movie->ring);
    emit(movie->frame);emit(movie->start);emit(movie->end);emit(movie->rate);emit(movie->fade_frames);
}
static void dump(void)
{
    for(unsigned i=0;i<FIELDS;++i){
        if(i==EMU){
            pointer((uintptr_t)StEmu_Addr);
        }else emit(field(i));
    }
    if(receive_source)receive_dump();
    pointer((uintptr_t)StRingAddr);emit((uint16_t)Stsector_offset);
    emit(StFunc1==StClearRing);emit(StFunc2==StClearRing);
    raw(&previous_frame_location,4);raw(&location,4);emit((uint32_t)fade);
    pointer((uintptr_t)next_data);pointer((uintptr_t)next_header);
    movie_dump();
    for(unsigned i=0;i<2;++i)raw(pools[i],sectors*2048u+2*GUARD);
}
static uint32_t invoke(unsigned op,uint32_t a,uint32_t b,uint32_t c,uint32_t d)
{
    ++calls;uint32_t result=0;uintptr_t payload=0;
    switch(op){
    case SET:StSetRing((u_long *)ring(a),b);break;
    case CLEAR:StClearRing();break;
    case STREAM:StSetStream(a,b,c,d&1?StClearRing:NULL,d&2?StClearRing:NULL);break;
    case SET_MASK:StSetMask(a,b,c);break;
    case READY:data_ready_callback();break;
    case NEXT:result=StGetNext(&next_data,&next_header);break;
    case FREE:result=StFreeRing((u_long *)((uint8_t *)ring(a)+sectors*32u+b*2016u));break;
    case BACK:result=(uint32_t)StGetBackloc(&location);break;
    case TO_POS:assert(CdIntToPos((int32_t)a,&location)==&location);result=1;break;
    case TO_INT:result=(uint32_t)CdPosToInt(&location);break;
    case MOVIE_NEXT:payload=(uintptr_t)ship_movie_next(movie,&fade);break;
    case RECEIVE:{CdlLOC loc;memcpy(&loc,&d,4);ship_cd_stream_buffered((int)a,(uint8_t)b,loc,c!=0);break;}
    default:abort();
    }
    emit(op);emit(a);emit(b);emit(c);emit(d);emit(result);pointer(payload);dump();return result;
}
static void begin(unsigned n,unsigned count)
{
    ++sequences;sectors=count;
    for(unsigned k=0;k<2;++k){size_t bytes=sectors*2048u+2*GUARD;
        pools[k]=malloc(bytes);assert(pools[k]);
        if(sizeof(void *)>4)assert((uintptr_t)pools[k]>UINT32_MAX);
        for(size_t i=0;i<bytes;++i)pools[k][i]=(uint8_t)(n*31u+i*17u+k*53u);
    }
    for(unsigned i=1;i<FIELDS;++i)set(i,0x13579bdfu+n*977u-i*613u);
    StRingAddr=ring(1);Stsector_offset=0x7fff;StFunc1=StFunc2=NULL;
    StEmu_Addr=(const uint8_t *)ring_address(1);
    memcpy(&previous_frame_location,(uint8_t[]){8,0x49,0x59,0x41},4);
    memcpy(&location,(uint8_t[]){0x17,0x39,0x5a,0xa5},4);fade=n%3?0:(int32_t)n+1;
    next_data=(u_long *)((uint8_t *)ring(1)+sectors*32u);next_header=(u_long *)ring(1);
    movie=malloc(sizeof *movie);assert(movie);
    memset(movie,0xa6,sizeof *movie);
    movie->vlc_buf[0]=movie->vlc_buf[1]=movie->img_buf[0]=movie->img_buf[1]=movie->ring=NULL;
    movie->environments=NULL;
    emit(n);emit(count);invoke(SET,0,count,0,0);
}
static void finish(void)
{
    free(movie);free(pools[0]);free(pools[1]);
}
static void frame_header(unsigned owner,unsigned index,unsigned n,unsigned length)
{
    StHEADER *h=&ring(owner)[index];h->id=3;h->type=0xabcd;h->secCount=0;
    h->nSectors=length;h->frameCount=n+1;h->frameSize=length*2016u;
    h->width=(uint16_t)(n%3?320:65535);h->height=(uint16_t)(n%3?240:32768);
    h->loc=(CdlLOC){0x12,0x34,0x56,0x78};
}
static void ownership_cases(void)
{
    static const unsigned sizes[]={1,2,4,8,32};
    for(unsigned n=0;n<96;++n){begin(n,sizes[n%5]);
        invoke(STREAM,n%4?0xffffffffu:2u,n*977u,n%2?0:0xffffffffu,n%7?0:3);
        invoke(NEXT,0,0,0,0);
        unsigned index=sectors>1?1:0,length=sectors-index<3?sectors-index:3;
        frame_header(0,index,n,length);set(READY_INDEX,index);set(WRITE,index+length);set(READ,index);set(FINAL,1);
        invoke(READY,0,0,0,0);invoke(NEXT,0,0,0,0);invoke(NEXT,0,0,0,0);
        set(MODE,0);invoke(BACK,0,0,0,0);set(MODE,n+1);invoke(BACK,0,0,0,0);
        if(n%11==0)ring(0)[index].nSectors=0;
        else if(n%13==0)ring(0)[index].nSectors=0xffff;
        else if(n%17==0)ring(0)[index].nSectors=0x8000;
        invoke(FREE,0,index,0,0);invoke(FREE,0,index,0,0);
        ring(0)[sectors-1].id=1;set(READ,sectors-1);
        if(sectors>1){frame_header(0,0,n+256,1);ring(0)[0].id=2;}
        invoke(NEXT,0,0,0,0);invoke(FREE,0,0,0,0);
        invoke(SET_MASK,0x80000000u,n,1-n%2,0);invoke(CLEAR,0,0,0,0);
        invoke(SET,1,sectors,0,0);invoke(NEXT,0,0,0,0);finish();
    }
}
static void movie_cases(void)
{
    for(unsigned n=0;n<128;++n){begin(n+1024,4);invoke(STREAM,n&1,0,UINT32_MAX,0);
        frame_header(0,0,n,2);set(READY_INDEX,0);set(WRITE,2);set(READ,0);invoke(READY,0,0,0,0);
        movie->start=n%4==0?INT32_MIN:n%4==1?INT32_MAX:56000;
        movie->end=n%4==0?INT32_MAX:n%4==1?INT32_MIN:57000;
        movie->fade_frames=(int32_t[]){0,8,120,INT32_MAX,INT32_MIN,-8,-9,-1}[n%8];
        movie->scaled=(int32_t[]){0,1,2,-1}[n%4];movie->state=n%3?0:2;
        invoke(MOVIE_NEXT,0,0,0,0);invoke(FREE,0,0,0,0);
        if(field(READ)<sectors)invoke(MOVIE_NEXT,0,0,0,0);
        finish();
    }
}
static void location_cases(void)
{
    begin(2048,1);
    static const int32_t values[]={INT32_MIN,INT32_MIN+149,-45151,-45150,-45149,-226,-225,-224,
        -151,-150,-149,-76,-75,-74,-1,0,1,74,75,76,4349,4350,4351,4499,4500,4501,
        449849,449850,449851,INT32_MAX-150,INT32_MAX-149,INT32_MAX};
    for(unsigned i=0;i<sizeof values/sizeof *values;++i){invoke(TO_POS,(uint32_t)values[i],0,0,0);invoke(TO_INT,0,0,0,0);}
    for(unsigned n=0;n<256;++n){uint8_t bytes[4]={n,(uint8_t)(n*73u),(uint8_t)(n*199u),0x5a};
        memcpy(&location,bytes,4);
        invoke(TO_INT,0,0,0,0);
    }
    finish();
}
#include "psyz_cd_stream_receive_cases.inc"
int main(int argc,char **argv)
{
    assert(argc==2);output=fopen(argv[1],"wb");assert(output);
    ownership_cases();movie_cases();location_cases();receive_cases();assert(fclose(output)==0);
    printf("CD stream: %u calls, %u evolving sequences; ownership, receiver, callbacks, movie frames and BCD\n",calls,sequences);
    return 0;
}

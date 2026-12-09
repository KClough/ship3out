/* Real native IRQ delivery, cancellation and reentrant ring consumption. */
#include "cd_stream.h"
#include "pal.h"
#include <libapi.h>
#include <libetc.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

extern void Psyz_KernelDmaComplete(int channel);
static unsigned frames, other_dma;
static bool detach_in_frame;
static uint32_t storage[8*2048/4];

static void other_complete(void)
{
    ++other_dma;
    assert(CD_cbready==NULL);
}

static void ready(u_char intr,u_char *result)
{
    assert(intr==CdlDataReady&&result[0]==CdlStatRead);
    StCdIntrFlag=0;
}

static void frame_complete(void)
{
    assert(StFinalSector==1&&StRingIdx2==2);
    u_long *data=NULL,*header=NULL;
    assert(StGetNext(&data,&header)==0&&header==(u_long *)storage);
    assert(data==(u_long *)((uint8_t *)storage+8*32));
    assert(((StHEADER *)header)->frameCount==73&&*(uint32_t *)data==0x76543210);
    assert(StGetNext(&data,&header)==1);
    assert(StFreeRing(data)==0&&StRingIdx3==2);
    ++frames;
    if(detach_in_frame)StUnSetRing();
}

int main(void)
{
    for(unsigned i=0;i<64;++i){
        ship_psyz_clock_reset();frames=other_dma=0;
        memset(storage,0xa5,sizeof storage);StSetRing((u_long *)storage,8);
        StSetStream(0,0,UINT32_MAX,frame_complete,NULL);
        StHEADER *header=(StHEADER *)storage;
        *header=(StHEADER){.id=3,.nSectors=2,.frameCount=73,.loc={0,2,0,1}};
        *(uint32_t *)((uint8_t *)storage+8*32)=0x76543210;
        StRingIdx1=2;StRingIdx2=0;StFinalSector=1;
        CdDataCallback(data_ready_callback);CdReadyCallback(ready);
        DMACallback(4,other_complete);
        EnterCriticalSection();Psyz_KernelDmaComplete(3);Psyz_KernelDmaComplete(4);
        assert(frames==0&&other_dma==0);
        StUnSetRing();
        assert(frames==0&&other_dma==1&&StFinalSector==1&&header->id==3);
        assert(CD_cbready==NULL&&ship_psyz_interrupts_enabled());
        ExitCriticalSection();Psyz_KernelDmaComplete(3);
        assert(frames==0);
        detach_in_frame=(i&1)!=0;
        CdDataCallback(data_ready_callback);CdReadyCallback(ready);
        Psyz_KernelDmaComplete(3);
        assert(frames==1&&StFinalSector==0&&header->id==0);
        if(!detach_in_frame)StUnSetRing();
        Psyz_KernelDmaComplete(3);
        assert(frames==1&&CD_cbready==NULL);
        DMACallback(4,NULL);
    }
    puts("CD callbacks: 64 canceled/reinstalled/reentrant native DMA lifetimes");
    return 0;
}

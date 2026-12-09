static void receive_cases(void)
{
    for(unsigned n=0;n<224;++n){
        unsigned variant=n/14;
        begin(4096+n,8);invoke(STREAM,variant&1,0,variant&2?0:UINT32_MAX,variant&4?3:0);
        set(CHANNEL,variant&8?31:0);
        set(MODE,0);
        receive_source=malloc(RECEIVE_BYTES+2*GUARD);assert(receive_source);
        receive_base=(uintptr_t)(receive_source+GUARD);
        if(sizeof(void *)>4)assert(receive_base>UINT32_MAX);
        StEmu_Addr=(const uint8_t *)receive_base;StEmu_Idx=0;ship_cd_stream_state=0x12345678;
        ship_cd_stream_header=ring(1);StRingBase=(uint8_t *)ring(1)+256;
        for(size_t i=0;i<RECEIVE_BYTES+2*GUARD;++i)receive_source[i]=(uint8_t)(n*19u+i*71u);
        for(unsigned i=0;i<8;++i){StHEADER *h=(StHEADER *)(receive_source+GUARD+i*2048);
            *h=(StHEADER){.id=0x160,.type=(uint16_t)(0x8001|((variant&8)&&i>=2?31<<10:0)),.secCount=i%2,.nSectors=2,
                .frameCount=0x10000u+1+i/2,.frameSize=4032,.width=320,.height=192,
                .dummy1=0xabcd0123,.dummy2=0x76543210,.loc={1,2,3,4}};
        }
        StHEADER *first=(StHEADER *)(receive_source+GUARD);
        unsigned kind=n%14;
        switch(kind){
        case 0:invoke(RECEIVE,5,0,0,0x12121212);invoke(RECEIVE,1,4,0,0x12121212);break;
        case 1:invoke(RECEIVE,1,0,1,0x12121212);break;
        case 2:first->id=0x999;invoke(RECEIVE,1,0,0,0x12121212);first->id=0x160;break;
        case 3:first->type=0x401;invoke(RECEIVE,1,0,0,0x12121212);first->type=0x8001;break;
        case 4:first->secCount=1;break;
        case 5:((StHEADER *)((uint8_t *)first+2048))->frameCount=2;break;
        case 6:set(START,3);set(MASK,1);break;
        case 7:set(START,0x10003);set(MASK,1);break;
        case 8:set(END,1);break;
        case 9:set(WRITE,6);set(READY_INDEX,6);set(READ,6);set(END,0);break;
        case 10:set(WRITE,6);set(READY_INDEX,6);set(READ,6);set(END,UINT32_MAX);ring(0)[0].id=4;break;
        case 11:set(FINAL,1);invoke(RECEIVE,1,0,0,0x12121212);set(FINAL,0);break;
        case 12:case 13:
            if(kind==12)StFunc2=replace_stream;else StFunc1=replace_stream;
            if(kind==12)set(END,1);
            break;
        default:break;
        }
        for(unsigned step=0;step<8;++step){
            unsigned index=StEmu_Idx;bool live=StEmu_Addr!=NULL;
            if(index>=8||!live)break;
            invoke(RECEIVE,1,0,0,(step&1)?0x34343434:0x12121212);
            invoke(NEXT,0,0,0,0);
            if((step&1)&&kind!=10){
                unsigned read=field(READ);
                if(read<sectors&&ring(0)[read].id==4)invoke(FREE,0,read,0,0);
            }
        }
        receive_dump();
        free(receive_source);
        receive_source=NULL;receive_base=0;finish();
    }
}

#include "startup_services.h"
#include "wipe/spu.h"

static void service_movie_input(FILE *out)
{
    static const uint16_t kinds[]={0x4100,0x2300,0x7300,0x41ff};
    static const uint16_t buttons[]={0,8,0x4000,0x4008,0xffff};
    static ShipControllerPoll poll;
    ShipFrame frame={0};
    for(unsigned scenario=0;scenario<320;++scenario) {
        memset(&poll,0,sizeof poll);
        unsigned k=scenario%4,b=(scenario/4)%5;
        uint16_t previous=(scenario&32)?buttons[b]:0;
        uint16_t held=previous;
        ship_asset_put16(poll.current[0],kinds[k]);
        ship_asset_put16(poll.current[0]+2,(uint16_t)~buttons[b]);
        memset(poll.current[0]+4,(scenario&64)?64:0,4);
        poll.calibration[0].button_scale=128;
        poll.calibration[0].stick_scale=poll.calibration[0].twist_scale=256;
        poll.calibration[0].stick_center=poll.calibration[0].twist_center=128;
        for(unsigned i=0;i<4;++i)poll.axes[0][0][i]=1;
        int16_t x=123,y=456;
        int32_t first=(scenario&16)?0:1;
        ShipMovieInput input={&poll,&frame,201,&held};
        uint32_t skip=(uint32_t)ship_movie_input(&input,first,&x,&y);
        assert(x==0 && y==27);
        if(first==0 && kinds[k]!=0x2300)assert(skip==0);
        if(kinds[k]!=0x2300 && previous==buttons[b])assert(skip==0);
        word(out,skip);word(out,held);word(out,(uint16_t)y);
        assert(fwrite(poll.current,sizeof poll.current,1,out)==1);
        assert(fwrite(poll.axes,sizeof poll.axes,1,out)==1);
    }
    /* Approved M-only disconnected startup behavior, including reconnect. */
    for(unsigned i=0;i<2;++i) {
        memset(&poll,0,sizeof poll);poll.current[0][0]=i?0:255;
        uint16_t previous=0x4000;int16_t x,y;
        ShipMovieInput input={&poll,&frame,256,&previous};
        assert(ship_movie_input(&input,1,&x,&y)==0 && previous==0x4000);
        poll.current[0][0]=0;poll.current[0][1]=0x41;
        ship_asset_put16(poll.current[0]+2,0xbfff);
        assert(ship_movie_input(&input,1,&x,&y)==0 && previous==0x4000);
    }
}
static void service_movie_allocations(FILE *out)
{
    for(unsigned scenario=0;scenario<96;++scenario) {
        unsigned chosen=scenario%3,bytes=(scenario/3)*3,rounded=(bytes+3)&~3u;
        _Alignas(void *) uint8_t arenas[3][256];
        ShipResidentPool pools[3]={0};memset(arenas,0xa7,sizeof arenas);
        for(unsigned i=0;i<3;++i)pools[i]=(ShipResidentPool){arenas[i],i<chosen?0:256,0};
        uint8_t *payload=ship_movie_allocate(pools,(int32_t)bytes);
        assert(payload>=arenas[chosen] && payload+rounded<=arenas[chosen]+256);
        assert((uintptr_t)payload%_Alignof(void *)==0);
        assert(pools[chosen].cursor==(uint32_t)(payload+rounded-arenas[chosen]));
        assert(ship_asset_u32(payload-4)==rounded && payload[rounded]==0xa7);
        memset(payload,0x53,rounded);
        word(out,chosen);word(out,ship_asset_u32(payload-4));
        assert(fwrite(payload,1,rounded,out)==rounded);
    }
    typedef struct Node { struct Node *next; uint32_t value; } Node;
    uint8_t *arena=malloc(4096);assert(arena);
    ShipResidentPool pools[3]={{arena,4096,0}};
    Node *head=NULL;
    for(unsigned i=0;i<64;++i){Node *node=ship_movie_allocate(pools,sizeof *node);node->next=head;node->value=i;head=node;}
    for(unsigned i=64;i;){--i;assert(head && head->value==i);head=head->next;}
    assert(!head);free(arena);
}
static void service_movie_disc(FILE *out)
{
    static const char *const names[]={"\\CURLY44.STR;1","curly44b.str","PSYG.STR;1","PSYGLEED.STR","WO3.STR","\\WIPEOUT3\\TRACKS01.PBP;1"};
    ShipDisc disc={0};assert(ship_disc_open(&disc,manifest_path));
    for(unsigned i=0;i<sizeof names/sizeof *names;++i) {
        int32_t start,end;
        ship_movie_sectors(&disc,names[i],&start,&end);
        assert(end>start);word(out,(uint32_t)start);word(out,(uint32_t)end);
    }
    for(unsigned i=0;i<2;++i) {
        CdlLOC locations[100];memset(locations,0x3b+i,sizeof locations);int32_t count;
        int32_t result=ship_movie_toc(&disc,locations,&count);assert(disc.mode==5);
        assert(result==14 && count==14);
        word(out,(uint32_t)count);assert(fwrite(locations,sizeof locations,1,out)==1);
    }
    ship_disc_close(&disc);
}
#include "modern_race_samples.inc"
static void service_sound_startup(FILE *out)
{
    static ShipSoundState sound;
    static int32_t map[64];static int16_t current[32][2],target[32][2];
    static uint8_t ram[0x80000];
    uint8_t *samples[65]={0};unsigned count=0;
    for(;count<64;++count) {
        uint32_t location=asset_word(0x80067168+count*4);if(!location)break;
        uint8_t header[48];asset_bytes(location,header,48);
        uint32_t bytes=(ship_asset_be32(header+12)+63u)&~63u;
        samples[count]=malloc(48+bytes);assert(samples[count]);
        asset_bytes(location,samples[count],48+bytes);
    }
    assert(count>0 && count<64);
    uint8_t records[129*8];
    for(unsigned scenario=0;scenario<2;++scenario) {
        memset(&sound,0,sizeof sound);memset(map,0xa5,sizeof map);
        memset(current,0xa5,sizeof current);memset(target,0xa5,sizeof target);
        sound.master_volume[0]=75;sound.master_volume[1]=76;sound.cd_volume=191;
        uint32_t random=0;
        SetRCnt(0xf2000001u,0,0x100);ResetRCnt(0xf2000001u);
        ShipSoundStartup startup={.sound=&sound,.sample_map=map,.current=current,.target=target,
            .random=&random,.mode=(uint8_t)scenario,.allocation_records=records,.samples=samples};
        ship_sound_startup(&startup);
        assert(random==0x12345678 && sound.ready==1 && sound.uploaded_bytes>0);
        for(unsigned i=0;i<64;++i)assert(map[i]>=0);
        for(unsigned i=0;i<32;++i)for(unsigned j=0;j<2;++j)assert(current[i][j]==0 && target[i][j]==0);
        word(out,random);word(out,sound.uploaded_bytes);word(out,sound.ready);
        assert(fwrite(sound.samples,sizeof sound.samples,1,out)==1);
        sound_tables_capture(out,&sound);
        assert(fwrite(map,sizeof map,1,out)==1);
        assert(fwrite(current,sizeof current,1,out)==1 && fwrite(target,sizeof target,1,out)==1);
        for(unsigned i=0;i<128;++i)if(sound.samples[i].size) {
            uint32_t bytes=(uint32_t)sound.samples[i].size;
            assert(bytes<=sizeof ram);
            spu_read_ram((uint32_t)sound.samples[i].spu_addr,ram,bytes);
            assert(i<count && memcmp(ram,samples[i]+48,bytes)==0);
            assert(fwrite(ram,bytes,1,out)==1);
        }
        uint8_t header[48];
        memcpy(header,samples[0],sizeof header);
        service_race_samples(out,&sound,map,header);
    }
    for(unsigned i=0;i<count;++i)free(samples[i]);
}
static void startup_service_cases(FILE *out)
{
    service_movie_input(out);service_movie_allocations(out);
    if(have_manifest)service_movie_disc(out);
    if(exe)service_sound_startup(out);
}

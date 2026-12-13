#include "ship_appearance.h"
#include "track_path.h"
#define PREPARE_REF(p) (p)
#define PREPARE_NO_BRANCH NULL

static void prepare_path_cases(FILE *out)
{
    static const char *const suffixes[]={".PBP",".pbp;1","",".tex"};
    uint8_t numbers[22];
    asset_bytes(0x8016d918,numbers,sizeof numbers);
    for(unsigned scenario=0;scenario<168;++scenario){
        char *path=(char *)geometry,*suffix=(char *)geometry+0x100;
        uint8_t *table=geometry+0x200;
        unsigned index=scenario%21+1;
        for(unsigned i=0;i<21;++i)table[i]=numbers[scenario&1?20-i:i];
        strcpy(suffix,suffixes[(scenario/21)%4]);memset(path,0x5b,64);
        ship_track_path(path,(uint8_t)index,suffix,(scenario&2)!=0,(scenario&4)?-1:0,table);
        assert(strncmp(path,"c:\\wipeout",10)==0);
        assert(fwrite(path,64,1,out)==1);
    }
}
static void prepare_appearance_cases(FILE *out)
{
    static const uint32_t masks[]={0x8000,0x10000,0x80000,0x40000,0x20000};
    static const int32_t timers[]={-1,0,1,79,80,81,6560,INT32_MAX};
    static const int16_t phases[]={INT16_MIN,-4097,-1,0,1,7,8,4095,INT16_MAX};
    static const int32_t frames[]={INT32_MIN,-7,-6,-5,0,5,6,7,INT32_MAX};
    for(unsigned scenario=0;scenario<512;++scenario){
        unsigned index=scenario%15;
        Ship *ship=&ships[index];memset(ship,0x5b,sizeof *ship);
        ship->flags_ec=0;
        for(unsigned i=0;i<5;++i)if(scenario&(1u<<i))ship->flags_ec|=masks[i];
        ship->flags=scenario&32?0x4000:0;
        int32_t timer=timers[(scenario/64)%8],frame=frames[(scenario/7)%9];
        int16_t phase=phases[scenario%9];
        uint8_t *rgb=geometry+0x100;memset(rgb,0x5b,8);
        rgb[0]=(uint8_t)(scenario*37);rgb[1]=(uint8_t)(scenario*79);rgb[2]=(uint8_t)(scenario*19);
        ship_colour(ship,timer,phase,frame,rgb);
        for(unsigned i=3;i<8;++i)assert(rgb[i]==0x5b);
        assert(fwrite(rgb,8,1,out)==1);
        ObjectHeader *node=(ObjectHeader *)(geometry+0x300);
        TransformObject *transform=(TransformObject *)(geometry+0x400);
        memset(node,0x97,sizeof *node);memset(transform,0xa6,sizeof *transform);
        node->transform=PREPARE_REF(transform);
        ship->origin=(SVECTOR){(int16_t)(scenario*239),(int16_t)(-32000+(int)scenario*127),
            (int16_t)(scenario*997),0x5b6c};
        ship->pos=(VECTOR){(int32_t)(0x7ffff000u+scenario*131u),-100000+(int32_t)scenario*239,
            (int32_t)(0x80001000u-scenario*67u),0x5b6c};
        for(unsigned i=0;i<3;++i)ship->angle[i]=phases[(scenario+i)%9];
        Gte *live=&gte;
        gte_reset(live);
        for(unsigned i=0;i<32;++i){gte_write_data(live,i,0x789abcdeu+i*91u);gte_write_ctrl(live,i,0xabcd9876u+i*83u);}
        ship_model_place(live,ship,node);
        assert(fwrite(ship->trail_center_bytes,16,1,out)==1);
        assert(fwrite(transform,68,1,out)==1);
        for(unsigned i=0;i<32;++i){word(out,gte_read_data(live,i));word(out,gte_read_ctrl(live,i));}
    }
}
static void prepare_route_cases(FILE *out)
{
    static const int32_t modes[]={0,1,7,8,12};
    for(unsigned scenario=0;scenario<92;++scenario){
        arenas();memset(geometry,0x5b,0x6000);memset(setup,0,sizeof *setup);
        bool large=scenario>=90;
        unsigned topology=large?0:scenario%3,section_count=large?321:5;
        TrackPoint *points=(TrackPoint *)(geometry+0x100);
        TrackFace *faces=(TrackFace *)(geometry+0x800);
        Circuit *c=(Circuit *)(geometry+0x1000);memset(c,0,sizeof *c);
        Section *s=(Section *)(large?(uint8_t *)temp+0x10000:geometry+0x1800);memset(s,0,section_count*sizeof *s);
        ShipSectionMarker *bonus=(ShipSectionMarker *)(geometry+0x3000);
        RouteMarker *markers;
        TrackFace **glow;
        int32_t *glow_count;
        int32_t *count=(int32_t *)(geometry+0x5a00),*main_count,*route_count;
        int16_t (*routes)[3]=(int16_t (*)[3])(geometry+0x5b00);
        uint16_t *counter=(uint16_t *)(geometry+0x5c00);
        const RosterEntry options={.weapons_enabled=(scenario&4)!=0};
        setup->checkpoints_enabled=(scenario&8)!=0;
        markers=(RouteMarker *)(geometry+0x5000);glow=(TrackFace **)(geometry+0x5400);
        int32_t gc=123,mc=-1,rc=-2;glow_count=&gc;main_count=&mc;route_count=&rc;
        Gte *live=&gte;
        for(unsigned i=0;i<8;++i)points[i]=(TrackPoint){(i>=4?800:0)+((i&3)>=2?800:0),0,(i&1)?600:0};
        for(unsigned i=0;i<20;++i){memset(&faces[i],0x5b,sizeof faces[i]);
            for(unsigned v=0;v<4;++v)faces[i].point[v]=((i&3)>=2?4:0)+v;
            faces[i].flags=(i&3)==1?1:0;
            if((i&3)==1||(i&3)==2){
                if(scenario&16)faces[i].flags|=2;
                if(scenario&32)faces[i].flags|=8;
                if(scenario&64)faces[i].flags|=0x40;
            }
        }
        c->points=PREPARE_REF(points);c->point_count=8;c->faces=PREPARE_REF(faces);c->face_count=20;
        if(large)for(unsigned i=0;i<20;++i)faces[i].flags&=(uint8_t)~0x4a;
        c->sections=PREPARE_REF(s);c->section_count=section_count;
        unsigned ring=large?section_count:3;
        for(unsigned i=0;i<section_count;++i){s[i].branch=PREPARE_NO_BRANCH;s[i].face=(i%5)*4;s[i].face_count=4;
            s[i].next=PREPARE_REF(&s[(i+1)%ring]);s[i].prev=PREPARE_REF(&s[(i+ring-1)%ring]);s[i].route=-123;}
        if(topology){
            unsigned fork=topology==1?0:2,junction=topology==1?2:0;
            s[fork].branch=PREPARE_REF(&s[3]);s[3].flags=8;
            s[3].next=PREPARE_REF(&s[4]);s[4].next=PREPARE_REF(&s[junction]);
            s[junction].branch=PREPARE_REF(&s[1]);
        }
        for(unsigned i=0;i<16;++i)bonus[i]=(ShipSectionMarker){.section=PREPARE_REF(&s[0]),.kind=-123,.value=456,.timer=-789};
        memset(markers,0xa7,3*sizeof *markers);memset(glow,0,128*sizeof *glow);
        for(unsigned i=0;i<3;++i){routes[i][0]=large?i*160:i==2?(topology==2?5:4):i*2;routes[i][1]=123;routes[i][2]=-456;
            markers[i].face=PREPARE_REF(&faces[1]);markers[i].section=PREPARE_REF(&s[0]);}
        *count=scenario%3;*counter=scenario&1?UINT16_MAX:17;gte_reset(live);
        ShipSectionMarkers state={.gte=live,.circuit=c,.markers=markers,.glow_faces=glow,.glow_count=glow_count,
            .game_mode=modes[scenario%5],.strip_glow=(scenario&1)!=0,.white_pads=(scenario&2)!=0,
            .challenge_kind=scenario%3,.bonus_options=&options,.setup=setup};
        ship_circuit_markers_build(&state,bonus,count,counter,routes,main_count,route_count);
        assert(*route_count==(large?321:topology==0?3:topology==1?5:6));
        assert(*main_count==(large?321:topology==2?4:3));
        assert(s[0].route==(topology==2?5:0));
        word(out,*count);word(out,*counter);word(out,*glow_count);word(out,*main_count);word(out,*route_count);
        for(unsigned i=0;i<section_count;++i){
            if(large)assert(s[i].route==(int16_t)i);
            word(out,(uint16_t)s[i].route);word(out,s[i].branch==PREPARE_NO_BRANCH);
        }
        for(unsigned i=0;i<16;++i){word(out,(uint32_t)((Section *)host(bonus[i].section)-s));
            word(out,(uint16_t)bonus[i].kind);assert(fwrite(bonus[i].unused,2,1,out)==1);word(out,bonus[i].value);word(out,bonus[i].timer);}
        for(int32_t i=0;i<*glow_count;++i)word(out,(uint32_t)((TrackFace *)host((const void *)(uintptr_t)glow[i])-faces));
        for(unsigned i=0;i<3;++i){marker_dump(out,&markers[i],faces,(Section *)host(markers[i].section));
            word(out,(uint32_t)((Section *)host(markers[i].section)-s));}
        assert(fwrite(faces,20*sizeof *faces,1,out)==1);
        for(unsigned i=0;i<32;++i){word(out,gte_read_data(live,i));word(out,gte_read_ctrl(live,i));}
    }
}
static void prepare_cases(FILE *out)
{
    if(exe)prepare_path_cases(out);
    prepare_appearance_cases(out);prepare_route_cases(out);
    printf("race preparation: %s512 tint/placement pairs, 92 complete circuit walks\n",
           exe?"168 track paths, ":"");
}
#undef PREPARE_REF
#undef PREPARE_NO_BRANCH

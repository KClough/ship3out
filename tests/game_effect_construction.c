/* Execute original EXE instructions without native bindings. Canonicalize
 * native owner identities/packet headers, never game scalar/RNG/GTE bits. */
#include "backdrop_storage.h"
#include "weather_simulation.h"
#include "effect_simulation.h"
#include "full_effects.h"
#include "racer_effects.h"
#include "racer_state.h"
#include "ship.h"
#include "heap.h"
#include "asset.h"
#include <assert.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gte_state.h"
static ShipBackdropStorage storage;
static uint8_t *temp,*main_heap;
static Gte native_gte;
static uint32_t random_state;
static ObjectHeader *models;
static TransformObject *transforms;
static VariableRecordTableEntry (*tables)[8];
static uint8_t (*records)[144];
static EventScript *scripts;
static Section *sections;
static Circuit *circuit;
static TrackPoint *points;
static TrackFace *faces;
static LaneTable *lanes;
static BackdropState *backdrop;
static FILE *output;
static unsigned bound_calls,init_calls,direction_calls,point_calls,lane_calls;
static void raw(const void *p,size_t bytes) { assert(fwrite(p,bytes,1,output)==1); }
static void word(uint32_t value) { uint8_t b[4]; ship_asset_put32(b,value); raw(b,4); }
static void *owner(unsigned kind,unsigned index)
{
    return kind==0 ? (void *)&models[index] : kind==1 ? (void *)&transforms[index] : (void *)&sections[index];
}
static void *live(const void *p,size_t bytes)
{
    (void)bytes; return (void *)p;
}
static uint32_t section_id(const Section *section)
{
    for (unsigned i=0;i<30;++i) if (section==owner(2,i)) return i+1;
    abort();
}
static Gte *gte_state(void)
{
    return &native_gte;
}
static void capture_gte(void) { for (unsigned i=0;i<32;++i) { word(gte_read_data(gte_state(),i)); word(gte_read_ctrl(gte_state(),i)); } }
static void seed(uint32_t value)
{
    random_state=value;
}
static void capture_rng(void)
{
    word(random_state);
}
static void reset_heap(unsigned pattern)
{
    memset(temp,pattern,0x20000); memset(main_heap,pattern,0x20000);
    ship_heap_init(temp,0x20000,main_heap,0x20000);
}
static void inputs(unsigned pattern)
{
    memset(models,pattern,8*sizeof *models); memset(transforms,pattern,8*sizeof *transforms);
    memset(scripts,pattern,8*sizeof *scripts); memset(records,pattern,8*sizeof *records);
    for (unsigned i=0;i<8;++i) {
        snprintf(models[i].list.name,16,"FOUNTAIN_%u",i+4);
        models[i].list.count=6; models[i].transform=owner(1,i);
        models[i].next=i<7?owner(0,i+1):NULL;
        models[i].list.table=tables[i]; models[i].list.records=(VariableRecord *)records[i];
        transforms[i].local_tx=(int32_t)(0x7fffff00u+i*1781u);
        transforms[i].local_ty=(int32_t)(0x80000300u-i*879u);
        transforms[i].local_tz=(int32_t)i*271;
        for (unsigned j=0;j<8;++j)
            tables[i][j]=(VariableRecordTableEntry){(int16_t)(j*1673u-6000u),(int16_t)(j*977u-4000u),(int16_t)(3000u-j*337u)};
        for (unsigned j=0;j<6;++j) {
            records[i][j*24]=4; records[i][j*24+1]=2;
            for (unsigned k=0;k<4;++k) records[i][j*24+16+k]=(uint8_t)(k+(j==4?4:0));
        }
        scripts[i].obj=owner(0,i);
    }
    memset(sections,pattern,30*sizeof *sections); memset(circuit,0,sizeof *circuit);
    for (unsigned i=0;i<30;++i) {
        sections[i].next=owner(2,(i+1)%30); sections[i].face=(int16_t)(i%4);
        sections[i].pos[0]=(int32_t)(0x80000000u+i*137u);
        sections[i].pos[1]=(int32_t)(0x7fffffffu-i*997u);
        sections[i].pos[2]=-(int32_t)i*1297;
    }
    circuit->point_count=8; circuit->face_count=8; circuit->section_count=30;
    circuit->points=points; circuit->faces=faces; circuit->sections=sections;
    for (unsigned i=0;i<8;++i) {
        points[i]=(TrackPoint){(int32_t)(i*17917u-0x7fffffffu),(int32_t)(0x7fffffffu-i*9917u),(int32_t)i*337};
        memset(&faces[i],pattern,sizeof faces[i]);
        faces[i].point[0]=(int16_t)i; faces[i].point[3]=(int16_t)(7-i); faces[i].flags=i>=3?1:0x80;
    }
    gte_reset(gte_state());
    for (unsigned i=0;i<32;++i) { gte_write_data(gte_state(),i,0x91756400u+i*0x17123u); gte_write_ctrl(gte_state(),i,0x5b329500u+i*0x12479u); }
}
static void tank_names(unsigned mask)
{
    strcpy(models[4].list.name,mask&1?"TANK2_extra":"OTHER2");
    strcpy(models[5].list.name,mask&2?"TANK6":"OTHER6");
    strcpy(models[6].list.name,"TANK2_later"); strcpy(models[7].list.name,"TANK6_later");
    if (!(mask&4)) { strcpy(models[6].list.name,"NOT_A_TANK"); strcpy(models[7].list.name,"NOT_A_TANK"); }
}
static void capture_bounds(void)
{
    raw(storage.bounds.position,32); bool found=storage.bounds.kind==SHIP_BACKDROP_BOUND_RADIUS;
    word(found); if (!found) assert(storage.bounds.result.owner==&storage.bounds);
    word(found?storage.bounds.result.radius:1);
    capture_gte();
}
static void bound_cases(void)
{
    for (unsigned pattern=0;pattern<2;++pattern) for (unsigned mask=0;mask<8;++mask) {
        inputs(pattern?0xa7:0x5b); tank_names(mask);
        memset(&storage.bounds,pattern?0xa7:0x5b,sizeof storage.bounds);
        ship_backdrop_bounds(&storage.bounds,models,&native_gte);
        ++bound_calls; capture_bounds();
    }
}
static void capture_backdrop(void)
{
    raw(backdrop,28); raw(backdrop->groups,sizeof backdrop->groups); raw(backdrop->flags,4);
    for (int32_t i=0;i<backdrop->group_count;++i) {
        raw(live(backdrop->sprites[i],65*sizeof(BackdropSprite)),65*sizeof(BackdropSprite));
        raw(live(backdrop->objects[i],10*sizeof(BackdropObject)),10*sizeof(BackdropObject));
    }
    for (unsigned i=0;i<514;++i) {
        word(getlen(&storage.tiles[i])); raw(&storage.tiles[i].r0,12);
    }
    for (unsigned i=0;i<74;++i) {
        word(getlen(&storage.quads[i])); raw(&storage.quads[i].r0,32);
    }
    capture_rng(); capture_bounds();
}
static void constructor_cases(void)
{
    for (unsigned pattern=0;pattern<2;++pattern) for (unsigned groups=0;groups<16;++groups) {
        inputs(pattern?0xa7:0x5b); reset_heap(pattern?0xa7:0x5b); seed(0x9432abcdu+groups);
        memset(&storage,pattern?0xa7:0x5b,sizeof storage);
        for (unsigned again=0;again<2;++again) {
            for (unsigned i=0;i<4;++i) snprintf(models[i].list.name,16,(groups^(again?15:0))&(1u<<i)?"FOUNTAIN_%u":"OTHER_%u",i+4);
            tank_names((groups+again)%8);
            BackdropState before=*backdrop;
            ship_backdrop_init(&storage,ship_temp_heap,&random_state,models,scripts,8,&native_gte);
            for (int32_t i=backdrop->group_count;i<4;++i) {
                assert(backdrop->sprites[i]==before.sprites[i]); assert(backdrop->objects[i]==before.objects[i]);
            }
            ++init_calls; capture_backdrop();
        }
    }
}
static void capture_slot(const LaneSlot *slot,bool initialized,unsigned pattern)
{
    raw(slot->scaled,16); raw(&slot->pos,16);
    if (initialized) word(section_id(slot->section));
    else { const uint8_t *p=(const uint8_t *)&slot->section; for (unsigned i=0;i<sizeof slot->section;++i) assert(p[i]==pattern); word(0); }
    raw(slot->section_tail,sizeof slot->section_tail); raw(&slot->height,4); raw(slot->particles,288);
    raw(&slot->in_view_range,sizeof slot->in_view_range); raw(slot->view_range_pad,sizeof slot->view_range_pad);
}
static void lane_inputs(unsigned pattern)
{
    memset(lanes,pattern,sizeof *lanes); lanes->lane_count=2;
    for (unsigned lane=0;lane<2;++lane) lanes->start[lane]=owner(2,lane?29:0);
}
static void direction_cases(void)
{
    for (unsigned skip=0;skip<4;++skip) for (unsigned variant=0;variant<12;++variant) {
        inputs(0x5b); sections[0].face=(int16_t)skip;
        if (variant<3) points[3]=(TrackPoint){variant?INT32_MAX:INT32_MIN,0,0};
        if (variant==2) points[4]=points[3];
        points[7].vy=(int32_t)(0x80000000u+variant*0x14300001u);
        VECTOR direction={31,71,97,(int32_t)0x91827364}; int32_t height=(int32_t)0xaabbccdd;
        Gte outside={0}; Gte *previous=ship_psyz_gte_bind(&outside);
        ship_weather_direction(circuit,&sections[0],&direction,&height,&native_gte);
        assert(ship_psyz_gte_bind(previous)==&outside);
        ++direction_calls; raw(&direction,16); word((uint32_t)height); capture_gte();
    }
}
static void weather_cases(void)
{
    static const uint32_t seeds[]={0,1,0xffffffff,0x9432abcd};
    for (unsigned lane=0;lane<2;++lane) for (unsigned end=0;end<2;++end)
        for (unsigned column=0;column<12;++column) for (unsigned s=0;s<4;++s) {
            inputs(0x5b); lane_inputs(0x5b); unsigned row=end?29:0;
            LaneSlot slot; memset(&slot,0x5b,sizeof slot); slot.section=owner(2,row);
            slot.pos=(VECTOR){INT32_MIN,INT32_MAX,-371,0x17171717}; seed(seeds[s]);
            LaneSlot backing[30]; memset(backing,0x5b,sizeof backing); backing[row]=slot;
            lanes->slots[lane]=backing;
            ship_weather_point_respawn(lanes,&random_state,lane,row,column); slot=backing[row];
            ++point_calls; capture_slot(&slot,true,0x5b); capture_rng(); capture_gte();
        }
    for (unsigned pattern=0;pattern<2;++pattern) for (int32_t count=-1;count<=2;++count)
        for (unsigned s=0;s<4;++s) {
            unsigned byte=pattern?0xa7:0x5b; inputs(byte); lane_inputs(byte); reset_heap(byte); seed(seeds[s]);
            lanes->lane_count=count;
            ship_weather_lanes_init(lanes,ship_temp_heap,&random_state,circuit,&native_gte);
            ++lane_calls; raw(lanes,16); word(byte*0x01010101u); /* Retired retail +0x10: the fill. */
            for (unsigned lane=0;lane<2;++lane) word(section_id(lanes->start[lane]));
            for (int32_t lane=0;lane<count;++lane) {
                const LaneSlot *rows=live(lanes->slots[lane],31*sizeof *rows);
                for (unsigned row=0;row<31;++row) capture_slot(&rows[row],row<30,byte);
            }
            capture_rng(); capture_gte();
        }
}
static unsigned weather_init_calls;
static void weather_gpu_cases(void)
{
    static const uint32_t seeds[]={0,1,0xffffffff,0x9432abcd};
    static const int32_t counts[]={30,30,30,1,0,-1,17};
    for (unsigned pattern=0;pattern<2;++pattern) for (unsigned variant=0;variant<7;++variant)
        for (unsigned s=0;s<4;++s) {
            unsigned byte=pattern?0xa7:0x5b;
            uint32_t retained=byte*0x01010101u;
            inputs(byte); reset_heap(byte); seed(seeds[s]);
            memset(lanes,byte,sizeof *lanes);
            circuit->section_count=counts[variant];
            for (unsigned i=0;i<30;++i) sections[i].route=0;
            if (variant!=2) {
                sections[variant==0?0:29].route=90;
                sections[variant==0?1:15].route=236;
            }
            ShipWeatherStorage weather; memset(&weather,byte,sizeof weather);
            LaneTable *saved_lanes=lanes; lanes=&weather.state;
            for (unsigned again=0;again<2;++again) {
                ship_weather_init(&weather,ship_temp_heap,&random_state,circuit,&native_gte);
                assert((uintptr_t)weather.tiles>UINT32_MAX || sizeof(void *)==4);
                assert(lanes->lane_count==2 && lanes->params[0]==720 && lanes->params[1]==200 && lanes->params[2]==200);
                raw(lanes,16); word(retained); /* Retired retail +0x10: the fill. */
                for (unsigned lane=0;lane<2;++lane) {
                    Section *expected=owner(2,0);
                    for (int32_t visited=0;visited<counts[variant];++visited) {
                        const Section *current=live(expected,sizeof *current);
                        if (current->route==(lane?236:90)) break;
                        expected=current->next;
                    }
                    assert(lanes->start[lane]==expected);
                    word(section_id(lanes->start[lane]));
                    const LaneSlot *rows=live(lanes->slots[lane],31*sizeof *rows);
                    for (unsigned row=0;row<31;++row) capture_slot(&rows[row],row<30,byte);
                }
                for (unsigned i=0;i<416;++i) {
                    const TILE *tile=&weather.tiles[i];
                    assert(getaddr(tile)==(UINTPTR_MAX/255)*byte);
                    assert(getlen(tile)==3 && tile->code==0x62 && tile->w==2 && (tile->h==1 || tile->h==2));
                    assert(tile->r0==byte && tile->g0==byte && tile->b0==byte);
                    assert((uint16_t)tile->x0==(uint16_t)retained && (uint16_t)tile->y0==(uint16_t)retained);
                    word(getlen(tile)); raw(&tile->r0,12);
                }
                for (unsigned i=0;i<402;++i) {
                    const TILE_1 *dot=&weather.dots[i];
                    assert(getaddr(dot)==(UINTPTR_MAX/255)*byte);
                    /* Separate approved profile, not original RGB parity or a cleared pool. */
                    assert(dot->r0==byte && dot->g0==byte && dot->b0==byte);
                    assert(getlen(dot)==(i<400?2:byte) && dot->code==(i<400?0x6a:byte));
                    assert((uint16_t)dot->x0==(uint16_t)retained && (uint16_t)dot->y0==(uint16_t)retained);
                    word(getlen(dot)); word(dot->code); raw(&dot->x0,4);
                }
                ++weather_init_calls; capture_rng(); capture_gte();
            }
            lanes=saved_lanes;
        }
}
static LaneSlot *update_rows[2];
static DebrisRecord *debris_records;
static DebrisRing *debris_ring;
static ViewObject *test_view;
static ViewCamera *test_camera;
static Ship *test_ship;
static Racer *test_racers;
static unsigned update_calls,bank_calls,debris_calls,section_calls,eligible_calls;
static void simulation_setup(void)
{
    test_view=malloc(sizeof *test_view); test_camera=malloc(sizeof *test_camera);
    test_ship=malloc(sizeof *test_ship); test_racers=malloc(3*sizeof *test_racers);
    debris_ring=malloc(sizeof *debris_ring); debris_records=malloc(128*sizeof *debris_records);
    for(unsigned lane=0;lane<2;++lane) update_rows[lane]=malloc(31*sizeof **update_rows);
    assert(test_view && test_camera && test_ship && test_racers && debris_ring && debris_records && update_rows[0] && update_rows[1]);
    test_camera->object=test_view;
#if UINTPTR_MAX>UINT32_MAX
    assert((uintptr_t)debris_records>UINT32_MAX && (uintptr_t)test_racers>UINT32_MAX && (uintptr_t)update_rows[0]>UINT32_MAX);
#endif
}
static void update_cases(void)
{
    static const int32_t edge[]={-16385,-16384,-16383,0,16383,16384,INT32_MIN,INT32_MAX};
    static const int32_t offset[]={0,1,-1,INT32_MIN,INT32_MAX,-32768,32768,0x12345678};
    static const uint16_t life[]={0,1,2,65535};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned variant=0;variant<24;++variant)
        for(int32_t count=-1;count<=2;++count) {
            unsigned byte=pattern?0xa7:0x5b; inputs(byte); lane_inputs(byte); lanes->lane_count=count;
            test_view->x=offset[variant%8]; test_view->y=offset[(variant/8)%8]; test_view->z=offset[(variant+3)%8];
            for(unsigned row=0;row<30;++row) {
                sections[row].pos[0]=edge[(row+variant)%8];
                sections[row].pos[1]=edge[(row/3+variant/8)%8];
                sections[row].pos[2]=edge[(row/7+variant/8)%8];
            }
            for(unsigned lane=0;lane<2;++lane) {
                memset(update_rows[lane],byte,31*sizeof **update_rows);
                lanes->slots[lane]=update_rows[lane];
                for(unsigned row=0;row<30;++row) {
                    LaneSlot *slot=&update_rows[lane][row]; slot->section=owner(2,(row+lane)%30);
                    slot->pos=(VECTOR){INT32_MIN,INT32_MAX,-371,(int32_t)0xaabbccdd};
                    slot->scaled[0]=INT32_MAX-(int32_t)row;
                    slot->scaled[1]=variant&1 ? INT32_MAX : -137;
                    slot->scaled[2]=INT32_MIN+(int32_t)row;
                    slot->height=(variant&2)?INT32_MAX:0;
                    for(unsigned column=0;column<12;++column) {
                        uint8_t *point=slot->particles+column*24;
                        ship_asset_put16(point,life[(column+row+variant)%4]);
                        ship_asset_put32(point+4,0x7fffffffu+row+column);
                        ship_asset_put32(point+8,(uint32_t)slot->height+(column%3)-1u);
                        ship_asset_put32(point+12,0x80000000u-row-column);
                    }
                }
            }
            seed(0x9432abcdu+variant);
            for(unsigned again=0;again<2;++again) {
                ship_weather_update(lanes,&random_state,test_view);
                ++update_calls; raw(lanes,16); word(byte*0x01010101u); /* Retired retail +0x10: the fill. */
                for(unsigned lane=0;lane<2;++lane) for(unsigned row=0;row<31;++row)
                    capture_slot(&update_rows[lane][row],row<30,byte);
                capture_rng(); capture_gte();
            }
        }
}
static void bank_cases(void)
{
    static const uint8_t modes[]={0,3,4,5,6,7,255};
    static const int32_t suppression[]={0,1,-1};
    static const int16_t displays[]={INT16_MIN,-1,0,1,2,INT16_MAX};
    for(unsigned m=0;m<7;++m) for(unsigned s=0;s<3;++s) for(unsigned d=0;d<6;++d)
        for(unsigned stride=0;stride<3;++stride) {
            lanes->params[1]=stride==0?0:stride==1?200:INT32_MAX;
            lanes->params[2]=stride==0?0:stride==1?200:INT32_MIN;
            backdrop->tile_count=stride==0?0:stride==1?256:INT32_MAX;
            backdrop->dot_bank_stride=stride==0?0:stride==1?17:(int32_t)0x91827364;
            backdrop->poly_count=stride==0?0:stride==1?36:INT32_MIN;
            ShipEffectBanks banks={(int32_t)0x12345678,(int32_t)0x89abcdef,(int32_t)0xfedcba98};
            ship_effect_banks(&banks,suppression[s],modes[m],displays[d],
                !suppression[s]&&modes[m]==4?lanes:NULL,!suppression[s]&&modes[m]==6?backdrop:NULL);
            ++bank_calls; word((uint32_t)banks.tile); word((uint32_t)banks.dot); word((uint32_t)banks.quad);
            capture_rng(); capture_gte();
        }
}
static unsigned debris_fill;
static void reset_debris(unsigned byte,int32_t mask,int32_t index)
{
    memset(debris_records,byte,128*sizeof *debris_records); memset(debris_ring,byte,sizeof *debris_ring);
    debris_ring->mask=mask; debris_ring->index=index;
    debris_ring->records=debris_records;
    debris_ring->walls=NULL;
    debris_fill=byte*0x01010101u;
}
static void capture_ring(void)
{
    raw(debris_ring,8); word(debris_fill); /* Retired retail +0x08: the fill. */
}
static void capture_debris(void)
{
    capture_ring();
    assert(debris_ring->records==debris_records);
    word(1); raw(debris_records,128*sizeof *debris_records); capture_rng(); capture_gte();
}
static unsigned camera_debris_calls;
static void camera_debris_cases(void)
{
    static const int32_t masks[]={-2,0,1,3,7,127};
    static const int32_t edge[]={0,1,-1,10000,INT32_MIN,INT32_MAX,46341,-46341,32769};
    static const int16_t changes[]={0,1,INT16_MIN};
    static const uint8_t lives[]={0,1,2,255};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned m=0;m<6;++m)
        for(unsigned e=0;e<9;++e) for(unsigned c=0;c<3;++c) for(unsigned l=0;l<4;++l) {
            unsigned byte=pattern?0xa7:0x5b;
            inputs(byte); reset_debris(byte,masks[m],-17); seed(0x9432abcd);
            test_view->x=edge[e]; test_view->y=edge[(e+3)%9]; test_view->z=edge[(e+6)%9];
            int32_t previous[3]={edge[(e+1)%9],edge[(e+4)%9],edge[(e+7)%9]};
            for(unsigned i=0;i<128;++i) {
                DebrisRecord *record=&debris_records[i];
                record->lifecycle[0]=i%5==1?0:i%5==2?0xa7:1;
                record->lifecycle[1]=lives[l];
                record->lifecycle[2]=i%5==3?0:i%5==4?3:1;
            }
            DebrisRecord before[128]; memcpy(before,debris_records,sizeof before);
            if(masks[m]<=0) debris_ring->records=NULL;
            ship_effect_debris_camera(debris_ring,previous,test_view,changes[c]);
            assert(debris_ring->records==(masks[m]>0?debris_records:NULL));
            assert(previous[0]==test_view->x && previous[1]==test_view->y && previous[2]==test_view->z);
            raw(previous,12); capture_ring();
            for(unsigned i=0;i<128;++i) {
                const DebrisRecord *record=&debris_records[i];
                bool reached=(int32_t)i<masks[m] && before[i].lifecycle[0] && before[i].lifecycle[2]==1;
                if(!reached) assert(!memcmp(record,&before[i],sizeof *record));
                else {
                    assert(record->lifecycle[1]==(uint8_t)(lives[l]-1));
                    assert(record->lifecycle[0]==(record->lifecycle[1]?before[i].lifecycle[0]:0));
                    assert(record->tail_color_high==before[i].tail_color_high);
                }
                /* Every common record byte compares; the explicitly approved
                 * padding profiles above are checked, not normalized. */
                raw(record,0x27); raw((const uint8_t *)record+0x28,8);
            }
            ++camera_debris_calls; capture_rng(); capture_gte();
        }
}
static void debris_cases(void)
{
    static const int32_t masks[]={0,1,3,7,127};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned m=0;m<5;++m)
        for(unsigned start=0;start<4;++start) for(unsigned n=0;n<5;++n) {
            int32_t mask=masks[m],index=start==0?0:start==1?mask:start==2?INT32_MAX:-1;
            int32_t count=n==0?-2:n==1?0:n==2?1:n==3?2:mask+3;
            reset_debris(pattern?0xa7:0x5b,mask,index); seed(pattern?UINT32_MAX:0x9432abcd);
            VECTOR position={INT32_MIN,INT32_MAX,-32768,0x77777777};
            VECTOR velocity={INT32_MAX,INT32_MIN,pattern?-200:199,0x55555555};
            ship_effect_debris_spawn(debris_ring,&random_state,count,&position,&velocity,NULL);
            ++debris_calls; capture_debris();
        }
}
static void section_cases(void)
{
    static const int32_t progress_inputs[]={-33,-1,0,1,31,32,33,63,64,511,512,513,544};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned direction=0;direction<2;++direction)
        for(unsigned flags=0;flags<3;++flags) for(unsigned m=0;m<2;++m) for(unsigned p=0;p<13;++p) {
            unsigned byte=pattern?0xa7:0x5b; inputs(byte); reset_debris(byte,m?7:0,m?7:0);
            for(unsigned row=0;row<30;++row) {
                sections[row].prev=owner(2,(row+29)%30);
                sections[row].flags=flags==0?0:flags==1?1:(uint16_t)(row&1);
            }
            int32_t progress=progress_inputs[p]; int32_t height=pattern?INT32_MIN:8192;
            Section *first=progress<32?NULL:owner(2,pattern?29:0);
            test_camera->section=first; test_view->y=height; test_ship->flags=direction?0x80000008u:0x12345670u;
            seed(pattern?UINT32_MAX:0x9432abcd);
            ship_effect_section_debris(debris_ring,&random_state,first,test_ship->flags,height,&progress);
            ++section_calls; word((uint32_t)progress); capture_debris();
        }
}
static void eligible_cases(void)
{
    static const uint8_t sides[]={0,1,2,255};
    static const uint32_t words[]={0,1,2,3,4,5,6,7,0x80000000,0x80000001,0x80000002,UINT32_MAX};
    static const uint32_t states[]={0,1,2,3,4,5,6,7,0x80000000,0x80000001,UINT32_MAX};
    for(unsigned side=0;side<4;++side) for(unsigned index=0;index<3;++index)
        for(unsigned w=0;w<12;++w) for(unsigned s=0;s<11;++s) {
            memset(test_racers,0x5b,3*sizeof *test_racers); test_racers[index].local_view_slot=sides[side];
            uint32_t result;
            result=ship_effect_eligible(&test_racers[index],words[w],states[s]);
            ++eligible_calls; word(result); capture_rng(); capture_gte();
        }
}

static Racer *burst_racer_backing, *burst_racers;
static Ship *burst_ships;
static unsigned type_calls,mode_calls,bit_calls,pair_calls,burst_calls;
static void burst_setup(void)
{
    burst_racer_backing=malloc(5*sizeof(Racer)); burst_ships=malloc(3*sizeof(Ship));
    assert(burst_racer_backing && burst_ships);
#if UINTPTR_MAX>UINT32_MAX
    assert((uintptr_t)burst_racer_backing>UINT32_MAX && (uintptr_t)burst_ships>UINT32_MAX);
#endif
    burst_racers=burst_racer_backing+2;
}
static void racer_predicate_cases(void)
{
    static const uint8_t types[]={0,1,2,128,255},modes[]={0,1,2,255};
    static const int32_t indices[]={INT32_MIN,-2,-1,0,1,2};
    for(unsigned t=0;t<5;++t) for(unsigned m=0;m<4;++m) for(unsigned n=0;n<6;++n) {
        memset(burst_racer_backing,0x5b,5*sizeof(Racer));
        int32_t index=indices[n];
        for(unsigned i=0;i<3;++i) { burst_racers[i].control_type=types[t]?0:1; burst_racers[i].participant_enabled=modes[m]?0:1; }
        if(index>=0) { burst_racers[index].control_type=types[t]; burst_racers[index].participant_enabled=modes[m]; }
        uint32_t result;
        result=ship_racer_type_zero(index<0?NULL:burst_racers,index);
        ++type_calls; word(result); capture_rng(); capture_gte();
        result=ship_racer_type_zero_mode_one(index<0?NULL:burst_racers,index);
        ++mode_calls; word(result); capture_rng(); capture_gte();
    }
    static const uint8_t sides[]={0,1,2,255};
    static const int32_t bit_indices[]={-2,-1,0,1,2};
    static const uint32_t words[]={0,1,2,3,4,8,15,16,17,18,31,32,33,34,48,63,0x80000000,0x80000001,0x80000030,UINT32_MAX};
    for(unsigned side=0;side<4;++side) for(unsigned n=0;n<5;++n)
        for(unsigned w=0;w<20;++w) for(unsigned paired=0;paired<2;++paired) {
            memset(burst_racer_backing,0xa7,5*sizeof(Racer)); int32_t index=bit_indices[n];
            for(int32_t i=-2;i<3;++i) burst_racers[i].local_view_slot=sides[side]==1?0:1;
            if(index!=-1) burst_racers[index].local_view_slot=sides[side];
            uint32_t result;
            result=paired?ship_racer_button_held((int32_t)words[w],index==-1?NULL:&burst_racers[index]):
                          ship_racer_effect_bit(index==-1?NULL:burst_racers,index,words[w]);
            if(paired) ++pair_calls; else ++bit_calls;
            word(result); capture_rng(); capture_gte();
        }
}
static void burst_cases(void)
{
    struct Scenario {
        int32_t alternate,primary,secondary;
        uint8_t mode,type,control,primary_side,secondary_side,word;
        uint32_t flags;
    };
    static const struct Scenario cases[]={
        {0,0,1,0,0,0,1,0,2,0},
        {0,0,1,0,1,0,1,0,2,0},
        {0,0,1,2,0,1,1,0,2,0},
        {0,0,1,2,0,1,1,0,2,4},
        {0,0,1,2,0,1,1,0,2,0x10000},
        {0,0,1,2,0,1,1,0,2,0x10004},
        {0,0,1,2,0,1,1,0,2,8},
        {0,0,1,2,1,1,1,0,2,0x10004},
        {0,0,1,2,0,0,1,0,2,0x10004},
        {0,0,1,2,0,2,1,0,2,0x10004},
        {0,0,1,1,0,1,1,0,2,0x10004},
        {0,0,1,255,0,1,1,0,2,0x10004},
        {0,0,1,0,0,0,1,0,0,0},
        {0,0,1,0,0,0,0,1,32,0},
        {0,0,1,0,0,0,2,1,32,0},
        {0,0,1,0,0,0,255,1,32,0},
        {0,0,1,0,0,0,1,0,32,0},
        {0,0,1,0,0,0,0,1,2,0},
        {0,-1,1,0,0,0,1,0,255,0},
        {1,0,1,2,0,1,1,0,2,0x10004},
        {-1,-1,1,2,0,1,0,1,1,0x10004},
        {INT32_MIN,-1,2,0,1,0,1,0,16,0},
        {1,0,1,0,0,0,1,0,16,0},
        {1,0,1,0,0,0,0,1,2,0},
        {1,-1,-1,0,0,0,1,0,255,0},
        {1,0,INT32_MIN,0,0,0,1,0,2,0},
        {0,0,INT32_MIN,0,0,0,1,0,2,0},
        {0,0,1,0,255,255,0,1,255,UINT32_MAX},
        {0,0,1,0,0,0,1,0,128,0},
        {0,-2,1,0,0,0,2,1,32,0},
        {1,-1,-2,0,0,0,0,1,1,0},
        {0,0,1,0,0,0,1,0,3,0}
    };
    static const int32_t masks[]={0,3,31,127};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned m=0;m<4;++m)
        for(int32_t source=0;source<3;++source) for(unsigned scenario=0;scenario<sizeof cases/sizeof *cases;++scenario) {
            const struct Scenario *c=&cases[scenario]; unsigned byte=pattern?0xa7:0x5b;
            memset(burst_racer_backing,byte,5*sizeof(Racer)); memset(burst_ships,byte,3*sizeof(Ship));
            burst_racers[source].control_type=c->type; burst_racers[source].participant_enabled=c->control;
            if(c->primary>=-2) burst_racers[c->primary].local_view_slot=c->primary_side;
            if(c->secondary>=-2) burst_racers[c->secondary].local_view_slot=c->secondary_side;
            for(unsigned i=0;i<3;++i) burst_ships[i].view_mask=0;
            burst_ships[source].view_mask=c->word; burst_ships[source].flags=c->flags;
            burst_ships[source].pos=(VECTOR){(int32_t)(0x7ffffff0u+(uint32_t)source*113u),
                pattern?INT32_MIN:INT32_MAX,-32768-source*791,0x17171717};
            reset_debris(byte,masks[m],pattern?INT32_MAX:masks[m]); seed(0x9432abcdu^scenario*0x12345u);
            ShipDebrisBurst context={.ships=burst_ships,.racers=burst_racers,
                .primary_index=c->primary,.secondary_index=c->secondary,.alternate_mode=c->alternate,.mode=c->mode};
            ship_effect_debris_burst(debris_ring,&random_state,&context,source);
            ++burst_calls; capture_debris();
        }
}

static FILE *update_codes;
static unsigned dispatcher_calls;
/* RGBC and RGB FIFO CODE bytes go to the separate profile. */
static void capture_gte_codes(void)
{
    for(unsigned i=0;i<32;++i) {
        uint32_t value=gte_read_data(gte_state(),i);
        if(i==6 || (i>=20 && i<=22)) {
            uint8_t b[4]; ship_asset_put32(b,value); raw(b,3);
            assert(fwrite(b+3,1,1,update_codes)==1);
        } else word(value);
        word(gte_read_ctrl(gte_state(),i));
    }
}
enum { RETAIL_EVENT_SLOTS = 256 };

static void reset_pal_event_ring(ShipEventStorage *events,unsigned byte,uint32_t index)
{
    events->index=index;
    memset(events->records,byte,RETAIL_EVENT_SLOTS*sizeof *events->records);
    memset(events->lifetimes,0,RETAIL_EVENT_SLOTS*sizeof *events->lifetimes);
    events->mask=RETAIL_EVENT_SLOTS-1;
}

static void dispatcher_cases(void)
{
    ParticlePoolRecord *particle_rows;
    ShipEventStorage *event_owner;
    BackdropSprite (*sprites)[2]; BackdropObject (*objects)[2];
    particle_rows=malloc(31*sizeof *particle_rows); event_owner=malloc(sizeof *event_owner);
    sprites=malloc(2*sizeof *sprites); objects=malloc(2*sizeof *objects);
    assert(particle_rows && event_owner && sprites && objects);
#if UINTPTR_MAX>UINT32_MAX
    assert((uintptr_t)particle_rows>UINT32_MAX && (uintptr_t)event_owner>UINT32_MAX);
#endif
    static const uint8_t modes[]={0,3,4,5,6,7,255};
    static const int32_t suppression[]={0,-1,1}, timers[]={0,1,30,-1,INT32_MIN};
    static const int32_t progress_values[]={0,31,32,511};
    static const uint8_t life[]={0,1,2,8};
    for(unsigned c=0;c<384;++c) {
        unsigned byte=c&1?0xa7:0x5b;
        inputs(byte); lane_inputs(byte); reset_debris(byte,7,0);
        int32_t suppressed=suppression[(c/7)%3], enabled=(c/21)%2;
        uint8_t mode=modes[c%7]; int32_t race_state=(c/9)&1?2:1;
        int32_t progress=progress_values[(c/5)%4], lightning=-7, remaining=timers[(c/3)%5];
        int16_t changed=c&4?0:-1;
        int32_t previous[3]={17,-29,41};
        test_view->x=23; test_view->y=-37; test_view->z=53;
        test_ship->flags=c&2?8:0; burst_ships[2].section=owner(2,3);
        for(unsigned i=0;i<30;++i) {
            sections[i].prev=owner(2,(i+29)%30); sections[i].flags=(i+c)%3==0?1:0;
            sections[i].pos[0]=(i&1)?16384:0; sections[i].pos[1]=0; sections[i].pos[2]=0;
        }
        sections[3].route=(int16_t)(215+(c/42)%4);
        test_camera->section=owner(2,0);
        for(unsigned i=0;i<128;++i) debris_records[i].lifecycle[0]=0;
        debris_records[0].lifecycle[0]=1; debris_records[0].lifecycle[1]=life[(c+1)%4];
        debris_records[0].lifecycle[2]=1;
        debris_records[7].lifecycle[0]=1; debris_records[7].lifecycle[1]=8;
        debris_records[7].lifecycle[2]=2; /* spare mask-th row must survive */
        for(unsigned lane=0;lane<2;++lane) {
            memset(update_rows[lane],byte,31*sizeof **update_rows);
            lanes->slots[lane]=update_rows[lane];
            for(unsigned row=0;row<30;++row) {
                LaneSlot *slot=&update_rows[lane][row]; slot->section=owner(2,row);
                slot->scaled[0]=11; slot->scaled[1]=17; slot->scaled[2]=-13;
                slot->pos=(VECTOR){100,200,300,0x17171717}; slot->height=500;
                for(unsigned column=0;column<12;++column) {
                    uint8_t *point=slot->particles+24*column;
                    ship_asset_put16(point,(uint16_t)(column%3));
                    ship_asset_put32(point+4,123); ship_asset_put32(point+8,490+column);
                    ship_asset_put32(point+12,345);
                }
            }
        }
        memset(backdrop,byte,sizeof *backdrop); backdrop->group_count=2;
        backdrop->sprite_count=2; backdrop->object_count=2;
        memset(sprites,byte,2*sizeof *sprites); memset(objects,byte,2*sizeof *objects);
        for(unsigned group=0;group<2;++group) {
            memset(&backdrop->groups[group],0,sizeof backdrop->groups[group]);
            backdrop->groups[group].origin.vx=group?32768:0;
            for(unsigned i=0;i<4;++i) backdrop->groups[group].delta[i]=(VECTOR){31,63,127,0};
            backdrop->sprites[group]=sprites[group]; backdrop->objects[group]=objects[group];
            for(unsigned i=0;i<2;++i) {
                sprites[group][i].life=i?0:1; sprites[group][i].vx=7;
                sprites[group][i].vy=-11; sprites[group][i].vz=13;
                objects[group][i].life=i?0:1; objects[group][i].vx=7;
                objects[group][i].vy=-11; objects[group][i].vz=13; objects[group][i].variant=(int32_t)i;
            }
        }
        memset(particle_rows,byte,31*sizeof *particle_rows);
        for(unsigned i=0;i<31;++i) {
            ParticleRecord *p=&particle_rows[i].body;
            p->active=i<4?1:0; p->id=i; p->kind=i&1?1:0;
            p->progress=i&1?4095:0; p->progress_rate=1; p->section=owner(2,0);
        }
        reset_pal_event_ring(event_owner,byte,byte);
        for(unsigned i=0;i<RETAIL_EVENT_SLOTS;++i) {
            EventRec48 *e=&event_owner->records[i]; e->active=(i<4 || i>=254)?1:0;
            e->id=i&1?3:0; e->word_24=i&1?4095:0; e->stack_arg1=1;
        }
        seed(c&8?0x9432abcd:8);
        VECTOR position={100,200,300,0x17171717},velocity={11,-13,17,0x27272727};
        ship_effect_debris_spawn(debris_ring,&random_state,2,&position,&velocity,NULL);
        ShipDebrisEffects debris={.debris=*debris_ring,.random_state=&random_state};
        ShipParticleStorage particle_owner={.records=particle_rows};
        ShipRenderer renderer={.gte=gte_state()};
        bool needs_camera=!suppressed && (enabled || mode==4 || mode==6);
        ShipEffects effects={.renderer=&renderer,.camera=needs_camera?test_camera:NULL};
        ShipEffectUpdate state={.debris=&debris,.particles=&particle_owner,.events=event_owner,
            .weather=!suppressed && mode==4?lanes:NULL,.backdrop=!suppressed && mode==6?backdrop:NULL,
            .primary=!suppressed && enabled?test_ship:NULL,
            .viewed=!suppressed && enabled && mode==7?&burst_ships[2]:NULL,
            .progress=progress,.suppressed=suppressed,.debris_enabled=enabled,.race_state=race_state,
            .lightning=lightning,.lightning_remaining=remaining,.camera_changed=changed,.mode=mode,.step.count=1};
        memcpy(state.previous,previous,12);
        debris_records[1].lifecycle[1]=life[c%4]; debris_records[2].lifecycle[1]=life[(c+2)%4];
        for(unsigned step=0;step<3;++step) {
            uint8_t before_codes[128],before_gte[4];
            for(unsigned i=0;i<128;++i) before_codes[i]=debris_records[i].tail_color_high;
            before_gte[0]=gte_read_data(gte_state(),6)>>24;
            for(unsigned i=0;i<3;++i) before_gte[i+1]=gte_read_data(gte_state(),20+i)>>24;
            ship_effect_update(&effects,&state); *debris_ring=debris.debris;
            progress=state.progress; lightning=state.lightning; remaining=state.lightning_remaining;
            memcpy(previous,state.previous,12);
            unsigned faded=0;
            for(unsigned i=0;i<128;++i) {
                DebrisRecord *r=&debris_records[i];
                bool gray=i<7 && r->lifecycle[0] && r->lifecycle[2]==2;
                faded+=gray;
                assert(r->tail_color_high==(gray?0:before_codes[i]));
                raw(r,39); raw((uint8_t *)r+40,8);
                assert(fwrite(&r->tail_color_high,1,1,update_codes)==1);
            }
            assert((gte_read_data(gte_state(),6)>>24)==(faded?0:before_gte[0]));
            for(unsigned i=0;i<3;++i)
                assert((gte_read_data(gte_state(),20+i)>>24)==(i+faded<3?before_gte[i+faded+1]:0));
            word((uint32_t)debris_ring->index); word((uint32_t)progress); raw(previous,12);
            word((uint32_t)lightning); word((uint32_t)remaining); capture_rng();
            word(event_owner->index);
            raw(event_owner->records,RETAIL_EVENT_SLOTS*sizeof *event_owner->records);
            for(unsigned i=0;i<31;++i) {
                ParticleRecord *p=&particle_rows[i].body;
                raw(&particle_rows[i].slot_prefix,4); raw(p,0x24);
                assert(p->section==owner(2,0)); word(1); raw(&p->progress,0x30);
            }
            for(unsigned lane=0;lane<2;++lane) for(unsigned row=0;row<31;++row)
                capture_slot(&update_rows[lane][row],row<30,byte);
            raw(backdrop,28); raw(backdrop->groups,sizeof backdrop->groups); raw(backdrop->flags,4);
            raw(sprites,2*sizeof *sprites); raw(objects,2*sizeof *objects);
            capture_gte_codes();
            ++dispatcher_calls;
        }
    }
    free(particle_rows); free(event_owner); free(sprites); free(objects);
    printf("effect dispatcher: %u coupled updates; actual pools/RNG/GTE, separate raw record/CODE profiles\n",dispatcher_calls);
}
static unsigned wreck_calls,wreck_particles,wreck_events,wreck_trails;
static void wreck_cases(void)
{
    enum { WRECK_COUNT=8 };
    ParticlePoolRecord *rows; ShipEventStorage *events; DebrisTrailRing *ring;
    DebrisRecord *trails; ObjectHeader *choices; int16_t *order; uint8_t *spans;
    rows=malloc(31*sizeof *rows); events=malloc(sizeof *events); ring=malloc(sizeof *ring);
    trails=malloc(64*sizeof *trails); choices=malloc(3*sizeof *choices);
    order=malloc(WRECK_COUNT*sizeof *order); spans=malloc(WRECK_COUNT);
    assert(rows && events && ring && trails && choices && order && spans);
    static const int16_t permutation[WRECK_COUNT]={5,2,7,0,3,6,1,4};
    /* Each set ends for every count: retail spins when the RNG's bit
     * correlations never draw a differing pair. */
    static const uint8_t span_sets[2][WRECK_COUNT]={{0,1,0,2,0,0,3,0},{0,4,0,0,0,0,0,0}};
    static const uint8_t counts[3]={8,5,3}, words[4]={0x11,0x01,0x10,0x11};
    static const uint32_t free_counts[3]={31,1,0};
    for(unsigned c=0;c<1152;++c) {
        const unsigned byte=(c>>9)&1?0xa7:0x5b; const int32_t index=(int32_t)(c%3);
        const int32_t hidden_ship=(index+(int32_t)((c/24)%3))%3, bit_index=(int32_t)((c/7)%3);
        const bool enabled=(c/144)%2; const uint32_t free_count=free_counts[(c/288)%3];
        const int32_t mask=(c/17)%4?31:1, start=(c/13)%2?mask*2-1:0;
        memset(burst_racer_backing,byte,5*sizeof(Racer)); memset(burst_ships,byte,3*sizeof(Ship));
        for(int32_t i=-2;i<3;++i) burst_racers[i].local_view_slot=(uint8_t)((c/11+(unsigned)(i+2))%2);
        burst_racers[-2].ship_index=(uint8_t)bit_index;
        burst_racers[index].control_type=(c/72)%2?0:1; burst_racers[index].ship_index=(uint8_t)hidden_ship;
        burst_ships[hidden_ship].flags_ec=(c/12)%2?4:0;
        Ship *ship=&burst_ships[index];
        ship->flags_ec=((c/3)%2?0x8000u:0)|(index==hidden_ship?ship->flags_ec:0);
        ship->view_mask=words[(c/5)%4]; ship->section=owner(2,3);
        switch((c/19)%3) {
        case 0: ship->pos=(VECTOR){1000+index,-2000,3000,0}; memcpy(ship->dir,(int32_t[3]){4096,-4096,2048},12); break;
        case 1: ship->pos=(VECTOR){0x7ffffff0,INT32_MIN,-32768,0}; memcpy(ship->dir,(int32_t[3]){INT32_MAX,INT32_MIN,-1},12); break;
        default: ship->pos=(VECTOR){32700,-32760,0,0}; memcpy(ship->dir,(int32_t[3]){123456,-654321,77777},12); break;
        }
        memset(rows,byte,31*sizeof *rows);
        reset_pal_event_ring(events,byte,(c/23)%2?255:7);
        for(unsigned i=0;i<31;++i) rows[i].body.section=owner(2,0);
        memset(ring,byte,sizeof *ring); memset(trails,byte,64*sizeof *trails);
        ring->mask=mask; ring->index=start;
        memset(choices,byte,3*sizeof *choices);
        for(unsigned i=0;i<3;++i) choices[i].list.vertex_count=counts[i];
        memcpy(order,permutation,sizeof permutation); memcpy(spans,span_sets[(c/5)%2],WRECK_COUNT);
        const int32_t random_a=(int32_t)(c*0x9e3779b9u), random_b=(int32_t)(c*0x85ebca6bu+77u);
        seed(0x9432abcdu^c*0x12345u);
        uint32_t free_indices[31];
        for(unsigned i=0;i<31;++i) free_indices[i]=(i*7+c)%31;
        ring->records=trails;
        ShipParticleStorage particles={.records=rows,.free_count=free_count};
        memcpy(particles.free_indices,free_indices,sizeof free_indices);
        const ShipWreckSmoke smoke={.ships=burst_ships,.racers=burst_racers,.viewed=&burst_racers[-2],
            .particles=&particles,.events=events,.trails=ring,.trail_choices=&choices[index],
            .trail_order=order,.trail_spans=spans,.trail_count=WRECK_COUNT,.trails_enabled=enabled,
            .random_a=random_a,.random_b=random_b,.random_state=&random_state};
        ship_effect_wreck_smoke(&smoke,index);
        const uint32_t remaining=particles.free_count;
        memcpy(free_indices,particles.free_indices,sizeof free_indices);
        assert(ring->records==trails);
        word(remaining); raw(free_indices,sizeof free_indices);
        wreck_particles+=free_count-remaining;
        for(unsigned i=0;i<31;++i) {
            ParticleRecord *p=&rows[i].body;
            raw(&rows[i].slot_prefix,4); raw(p,0x23); word(section_id(p->section)); raw(&p->progress,0x30);
            const uint8_t code=(uint8_t)(p->src_word>>24);
            assert(code==byte || code==0);
            assert(fwrite(&code,1,1,update_codes)==1);
        }
        word(events->index); wreck_events+=events->index!=((c/23)%2?255u:7u);
        for(unsigned i=0;i<RETAIL_EVENT_SLOTS;++i) {
            const EventRec48 *e=&events->records[i];
            raw(e,0x23); raw((const uint8_t *)e+0x24,12);
            const uint8_t code=(uint8_t)(e->src_word>>24);
            assert(code==byte || code==0);
            assert(fwrite(&code,1,1,update_codes)==1);
        }
        raw(ring,8); raw(trails,64*sizeof *trails); wreck_trails+=trails[start].lifecycle[1]==60;
        capture_rng(); capture_gte_codes(); ++wreck_calls;
    }
    free(rows); free(events); free(ring); free(trails); free(choices); free(order); free(spans);
    printf("wreck smoke: %u original/native calls, %u particle records, %u glow events, %u trail bursts; full pools/rings/RNG/GTE, separate approved CODE profile\n",
           wreck_calls,wreck_particles,wreck_events,wreck_trails);
}

static void full_ship_cases(void)
{
    static ShipFullEffects full;
    Ship ships[2] = {0};
    Racer racers[2] = {{.local_view_slot = 1}, {.local_view_slot = 2, .ship_index = 1}};
    ShipDebrisEffects native = {.ships = ships, .trails_enabled = true};
    DebrisRecord records[128] = {0};
    DebrisRing ring = {.mask = 127, .records = records};
    uint32_t rng = 991;
    ShipDebrisBurst burst = {.ships = ships, .racers = racers, .secondary_index = 1, .full = &full};
    ship_full_effects_init(&full, &native, 123);
    ships[0].flags = 4; /* Own cockpit is not a distance miss. */
    ship_effect_debris_burst(&ring, &rng, &burst, 0);
    burst.visibility_mode = 2;
    burst.mode = 2;
    racers[0].participant_enabled = 1;
    ship_effect_debris_burst(&ring, &rng, &burst, 0);
    assert(full.random == 123 && !full.debris.debris.index);
    burst.mode = 0;
    for (unsigned phase = 0; phase < 8; ++phase) {
        burst.step = (ShipMotionStep){8, phase};
        ships[0].pos.vx = 90000 + phase * 100;
        ship_full_effects_update(&full, burst.step);
        ship_effect_debris_burst(&ring, &rng, &burst, 0);
        assert(full.debris.debris.index == (int)(phase + 1) * 12);
        assert(full.sparks[1].position[0] == ships[0].pos.vx + full.update.births.pit[1].x);
    }
    assert(rng == 991 && !ring.index);
    ship_full_effects_update(&full, (ShipMotionStep){8, 0});
    assert(!full.sparks[1].lifecycle[0] && full.sparks[13].lifecycle[0]);
    ship_full_effects_update(&full, (ShipMotionStep){0});
    assert(!full.sparks[96].lifecycle[0]);
    burst.step = (ShipMotionStep){0};
    burst.alternate_mode = 1;
    ships[0].view_mask = 0x10;
    ship_effect_debris_burst(&ring, &rng, &burst, 0);
    assert(ring.index == 24 && full.debris.debris.index == 96);
    ships[0].view_mask = 0;
    ship_effect_debris_burst(&ring, &rng, &burst, 0);
    assert(ring.index == 24 && full.debris.debris.index == 120);

    /* A larger viewed hull has invalid order entries for this wreck.
     * Only one pair is usable and repeated random selection can cycle. */
    const ObjectHeader model = {.list.vertex_count = 8};
    const int16_t order[] = {8, 3, 6, 0, 5, 4, 2, 1, 7};
    const uint8_t spans[] = {1, 1, 0, 0, 0, 0, 0, 0, 0};
    static ShipEventStorage events;
    events.mask = 255;
    ShipParticleStorage particles = {0}; /* exhausted native pool */
    DebrisRecord native_arcs[64] = {0};
    DebrisTrailRing native_trails = {.records = native_arcs, .mask = 31};
    ShipWreckSmoke smoke = {.ships = ships, .racers = racers, .viewed = racers,
        .trails = &native_trails,
        .particles = &particles, .events = &events, .random_state = &rng, .full = &full,
        .trail_choices = &model, .trail_count = 9, .trail_order = order, .trail_spans = spans,
        .trails_enabled = true};
    ships[1].pos = (VECTOR){90000, -80000, 70000, 0};
    ships[1].section = &sections[3];
    ship_full_effects_init(&full, &native, 123);
    ship_effect_particle_rebuild(&full.particles);
    const uint32_t before = rng;
    ships[1].flags_ec = 4;
    ship_effect_wreck_smoke(&smoke, 1);
    assert(!full.events.index && full.trails[2].lifecycle[0]);
    assert(full.trails[2].head_rgb[0] == 1 && full.trails[2].lifecycle[1] == 60);
    assert(full.trails[2].fade_span_or_direction == 3 && full.trails[3].fade_span_or_direction == 6);
    ships[1].flags_ec = 0;
    ship_effect_wreck_smoke(&smoke, 1);
    assert(rng == before && !events.index && full.events.index == 1);
    assert(full.debris.trails.lifetimes[1] == 2 && !full.trails[0].lifecycle[0]);
    const EventRec48 *glow = &full.events.records[1];
    assert(glow->id == 3 && glow->data[0] == 90000 - 63 && (int32_t)glow->data[1] == -80000);
    unsigned ids = 0;
    for (unsigned i = 0; i < 31; ++i) {
        const ParticleRecord *p = &full.puffs[i].body;
        if (!p->active) continue;
        assert(p->section == ships[1].section && p->data0 == glow->data[0] && p->data2 == glow->data[2]);
        ids |= 1u << p->id;
    }
    assert(ids == ((1u << 3) | 1) || ids == ((1u << 4) | (1u << 3) | 2));
    const uint32_t remaining = full.particles.free_count, private_rng = full.random;
    smoke.trails_enabled = false;
    ships[1].view_mask = 1;
    ship_effect_wreck_smoke(&smoke, 1);
    assert(events.index == 1 && (int32_t)events.records[1].data[0] == (int16_t)glow->data[0]);
    assert(full.random == private_rng && full.particles.free_count == remaining);
    ships[1].view_mask = 0;
    ships[1].flags_ec = 0x8000;
    smoke.random_a = 2;
    ship_effect_wreck_smoke(&smoke, 1);
    assert(full.random == private_rng);
    smoke.random_a = 0;
    ship_effect_wreck_smoke(&smoke, 1);
    assert(full.particles.free_count == remaining - 1 && full.events.index == 1);
}

static void full_clock_cases(void)
{
    static ShipFullEffects full;
    Ship ships[2] = {0};
    VariableRecordTableEntry vertices[2] = {0};
    TransformObject transform = {0};
    ObjectHeader model = {.list.table = vertices, .transform = &transform};
    ObjectHeader *hulls[] = {&model, &model};
    ShipDebrisEffects native = {.models = hulls, .ships = ships, .trails_enabled = true};
    for (unsigned steps = 1; steps <= 8; steps *= 8) {
        ship_full_effects_init(&full, &native, 123);
        ship_full_effects_update(&full, (ShipMotionStep){steps, 0});
        /* A fountain born in the view tail moves on the following step,
         * but only counts its lifetime on phase zero. */
        const VECTOR origin = {.vx = 90000}, velocity = {.vy = 19}, zero = {0};
        ship_effect_event_spawn(&full.events, 0, &origin, &velocity, &zero, 0, 63, 2);
        EventRec48 *drop = &full.events.records[1];
        for (unsigned tick = 1; tick <= 66 * steps; ++tick) {
            ship_full_effects_update(&full, (ShipMotionStep){steps, tick % steps});
            if (tick == steps) assert(drop->data[0] == 90000 && drop->data[1] == 19 && drop->word_24 == 63);
            assert(!!drop->active == (tick < 66 * steps));
        }
    }
    /* Both wrecks use the same model, but not the same world origin.
     * The model's native matrix and dirty bit must remain untouched. */
    for (unsigned owner = 0; owner < 2; ++owner) {
        ships[owner].pos.vx = owner ? -70000 : 80000;
        for (unsigned i = 0; i < 2; ++i) {
            DebrisRecord *point = &full.trails[2 * owner + i];
            *point = (DebrisRecord){.lifecycle = {1, 60, 3}, .head_rgb = {owner},
                                    .fade_span_or_direction = (int)i};
        }
    }
    ship_full_effects_update(&full, (ShipMotionStep){8, 0});
    assert(full.trails[0].position[0] == 80000 && full.trails[2].position[0] == -70000);
    const TransformObject untouched = {0};
    assert(!memcmp(&transform, &untouched, sizeof transform));

    /* A contact on the last phase must still expire after switching to PAL. */
    const VECTOR zero = {0};
    ship_effect_debris_spawn(&full.debris.debris, &full.random, 8, &zero, &zero, NULL);
    ship_full_effects_update(&full, (ShipMotionStep){8, 7});
    assert(full.sparks[1].lifecycle[1] == 7);
    for (unsigned i = 0; i < 7; ++i) ship_full_effects_update(&full, (ShipMotionStep){0});
    assert(!full.sparks[1].lifecycle[0]);
    ship_full_effects_init(&full, &native, 123);
    assert(!full.trails[0].lifecycle[0] && !full.events.index && !full.debris.debris.index);
}

int main(int argc,char **argv)
{
    assert(argc==3); output=fopen(argv[1],"wb"); update_codes=fopen(argv[2],"wb");
    assert(output && update_codes);
    models=malloc(8*sizeof *models); transforms=malloc(8*sizeof *transforms); tables=malloc(8*sizeof *tables);
    records=malloc(8*sizeof *records); scripts=malloc(8*sizeof *scripts); sections=malloc(30*sizeof *sections);
    points=malloc(8*sizeof *points); faces=malloc(8*sizeof *faces); circuit=malloc(sizeof *circuit);
    lanes=malloc(sizeof *lanes); temp=malloc(0x20000); main_heap=malloc(0x20000); backdrop=&storage.state;
    assert(models && transforms && tables && records && scripts && sections && points && faces && circuit && lanes && temp && main_heap);
#if UINTPTR_MAX>UINT32_MAX
    assert((uintptr_t)models>UINT32_MAX && (uintptr_t)temp>UINT32_MAX && (uintptr_t)lanes>UINT32_MAX);
#endif
    bound_cases(); constructor_cases(); direction_cases(); weather_cases(); weather_gpu_cases();
    printf("weather GPU construction: %u original/native allocations and reentries; route boundaries, full lane/RNG/GTE, all packet fields with separate approved RGB profiles\n",weather_init_calls);
    simulation_setup(); update_cases(); bank_cases(); camera_debris_cases(); debris_cases(); section_cases(); eligible_cases();
    printf("camera debris: %u original/native visits; wrapped motion/brightness, history resets, life wrap/expiry, mask boundaries, full common record/RNG/GTE and separate padding profiles\n",camera_debris_calls);
    burst_setup(); racer_predicate_cases(); burst_cases(); dispatcher_cases(); wreck_cases();
    full_clock_cases();
    full_ship_cases();
    printf("burst: %u zero-type, %u mode-one, %u bit, %u paired-bit, %u full ship bursts; full retained backing/RNG/GTE\n",type_calls,mode_calls,bit_calls,pair_calls,burst_calls);
    printf("simulation: %u weather updates, %u bank selections, %u debris insertions, %u section producers, %u eligibility queries; full scalar/backing/RNG/GTE\n",update_calls,bank_calls,debris_calls,section_calls,eligible_calls);
    printf("construction: %u TANK bounds, %u full backdrop constructors/reentries, %u directions, %u point respawns, %u lane constructors; scalar/backing/RNG/payload/full GTE\n",bound_calls,init_calls,direction_calls,point_calls,lane_calls);
    assert(!fclose(output) && !fclose(update_codes));
    for(unsigned lane=0;lane<2;++lane) free(update_rows[lane]);
    free(burst_racer_backing); free(burst_ships);
    free(test_view); free(test_camera); free(test_ship); free(test_racers); free(debris_ring); free(debris_records);
    free(main_heap); free(temp); free(lanes); free(circuit); free(faces); free(points); free(sections);
    free(scripts); free(records); free(tables); free(transforms); free(models);
    return 0;
}

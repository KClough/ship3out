/* Original EXE execution has no native bindings. Compare semantic native
 * owners, all output/retained scalar bytes and every GTE register. */
#include "camera_simulation.h"
#include "camera_update.h"
#include "camera_player.h"
#include "model_geometry.h"
#include "ship_neighbor.h"
#include "ship_geometry.h"
#include "racer_effects.h"
#include "track_geometry.h"
#include "collision_vectors.h"
#include "ship_control.h"
#include "weapon_records.h"
#include "circuit_ops.h"
#include "track_wave.h"
#include "race_selection.h"
#include "progression.h"
#include "racer_feedback.h"
#include "racer_state.h"
#include "random_records.h"
#include "game_scalars.h"
#include "variable_record_ops.h"
#include "transform_ops.h"
#include "graphics.h"
#include "effects.h"
#include "asset.h"
#include "gte_state.h"
#include "racer_recording.h"
#include "control_frame.h"
#include "race_finish.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "weapon_dispatch.h"
static Gte native_gte;
static FILE *output;
static Ship *ships;
static Section *sections;
static Racer *racers;
static ViewCamera *camera;
static ViewObject *object;
static TransformObject *matrix;
static CircuitConfig *config;
static CircuitEntry *entries;
static int32_t *params;
static ShipCameraRoute route;
static unsigned up_calls, attached_calls, orbit_calls, route_calls, fixed_calls;
static unsigned replay_calls, stationary_calls, chase_calls, selection_calls, peek_calls;
static unsigned selection_targets[4];
static Gte *gte;
static const int16_t angles[]={INT16_MIN,-4097,-4096,-2049,-2048,-1025,-1024,-1,0,1,1024,2048,4095,4096,INT16_MAX};
static void word(uint32_t value)
{
    uint8_t data[4]; ship_asset_put32(data,value); assert(fwrite(data,4,1,output)==1);
}
static void raw(const void *data,size_t size)
{
    assert(fwrite(data,size,1,output)==1);
}
/* The retired retail bytes G no longer stores: the reset pattern they held. */
static unsigned reset_byte;
static void fill(size_t size)
{
    for(size_t i=0;i<size;++i) assert(fputc((int)reset_byte,output)!=EOF);
}
static void setup(void)
{
    ships=malloc(20*sizeof *ships); sections=malloc(32*sizeof *sections); racers=malloc(32*sizeof *racers);
    camera=malloc(sizeof *camera); object=malloc(sizeof *object); matrix=malloc(sizeof *matrix);
    config=malloc(sizeof *config); entries=malloc(8*sizeof *entries); params=malloc(16*sizeof *params);
    assert(ships && sections && racers && camera && object && matrix && config && entries && params);
#if UINTPTR_MAX>UINT32_MAX
    assert((uintptr_t)ships>UINT32_MAX && (uintptr_t)racers>UINT32_MAX && (uintptr_t)matrix>UINT32_MAX);
#endif
    gte=&native_gte; ship_psyz_gte_bind(gte);
    _Static_assert(sizeof(CircuitEntry)==232,"fixed scalar route entry");
}
static void reset(unsigned pattern)
{
    unsigned byte=pattern?0xa7:0x5b; reset_byte=byte;
    memset(ships,byte,3*sizeof *ships); memset(sections,byte,32*sizeof *sections); memset(racers,byte,3*sizeof *racers);
    memset(camera,byte,sizeof *camera); memset(object,byte,sizeof *object); memset(matrix,byte,sizeof *matrix);
    memset(config,byte,sizeof *config); memset(entries,byte,8*sizeof *entries); memset(params,byte,16*sizeof *params);
    for(unsigned i=0;i<3;++i) {
        ships[i].pos=(VECTOR){(int32_t)(0x7ffffff0u+i*0x12345u),pattern?INT32_MIN:INT32_MAX,-300000-(int32_t)i*197,0x17171717};
        ships[i].ship_index=i; racers[i].ship_index=(i+1)%3;
        ships[i].section=&sections[i+1]; racers[i].camera=camera; racers[i].camera_transform=object;
    }
    camera->object=object; camera->section=sections; object->rotation=(MATRIX *)matrix;
    matrix->parent=NULL;
    memset(&route,byte,sizeof route); route.entries=entries; route.entry=entries; route.views=config->view; route.racers=racers;
    route.lens_left=NULL; route.lens_right=NULL;
    route.class_width=512; route.class_height=256;
    gte_reset(gte);
    for(unsigned i=0;i<32;++i) {
        gte_write_data(gte,i,0x12345678u^(i*0x10903u)^pattern);
        gte_write_ctrl(gte,i,0x34567891u^(i*0x7010du)^pattern);
    }
}
static void capture_gte(void)
{
    for(unsigned i=0;i<32;++i) word(gte_read_data(gte,i));
    for(unsigned i=0;i<32;++i) word(gte_read_ctrl(gte,i));
}
static void capture_camera(void)
{
    assert(camera->object==object && object->rotation==(MATRIX *)matrix);
    assert(camera->section>=sections && camera->section<sections+32); word((uint32_t)(camera->section-sections));
    for(unsigned i=0;i<3;++i) word((int32_t)camera->rot[i]);
    fill(6);
    for(unsigned i=0;i<3;++i) word((int32_t)camera->lag[i]);
    fill(2); raw(&camera->flag_1c,1); fill(3);
    raw(object->local_basis_bytes,sizeof object->local_basis_bytes); word(object->x); word(object->y); word(object->z);
    raw(object->cached_transform,sizeof object->cached_transform); word((int32_t)object->transform_dirty); raw(object->dirty_pad,sizeof object->dirty_pad);
    const MATRIX *rotation=(const MATRIX *)matrix;
    for(unsigned row=0;row<3;++row) for(unsigned col=0;col<3;++col) word((int32_t)rotation->m[row][col]);
    raw(matrix->local_basis_pad,sizeof matrix->local_basis_pad); word(matrix->local_tx); word(matrix->local_ty); word(matrix->local_tz);
    raw(matrix->cached_transform,sizeof matrix->cached_transform); word((int32_t)matrix->transform_dirty); raw(matrix->dirty_pad,sizeof matrix->dirty_pad);
    assert(matrix->parent==NULL); word(matrix->unknown_48); word(matrix->unknown_4c);
    capture_gte();
}
static void up_cases(void)
{
    for(unsigned x=0;x<15;++x) for(unsigned y=0;y<15;++y) for(unsigned z=0;z<15;++z) {
        reset((x+y+z)&1); ships[2].angle[0]=angles[x]; ships[2].angle[1]=angles[y]; ships[2].angle[2]=angles[z];
        ship_camera_up(params,&ships[2]);
        for(unsigned i=0;i<4;++i) word(params[i]);
        capture_gte(); ++up_calls;
    }
}
static void camera_cases(void)
{
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned selected=0;selected<3;++selected) for(unsigned angle=0;angle<15;++angle) {
        reset(pattern); racers[2].ship_index=selected;
        for(unsigned i=0;i<3;++i) for(unsigned a=0;a<3;++a) ships[i].angle[a]=angles[(angle+a*3+i*5)%15];
        Ship before[3]; Racer racer_before[3]; memcpy(before,ships,sizeof before); memcpy(racer_before,racers,sizeof racer_before);
        ship_camera_attached(camera,&racers[2],ships);
        assert(!memcmp(before,ships,sizeof before) && !memcmp(racer_before,racers,sizeof racer_before));
        capture_camera(); ++attached_calls;
        for(unsigned phase=0;phase<15;++phase) {
            racers[2].replay_camera_timer=angles[phase]; memcpy(racer_before,racers,sizeof racer_before);
            ship_camera_orbit(camera,&racers[2],ships,(selected+1)%3,gte);
            assert(!memcmp(before,ships,sizeof before) && !memcmp(racer_before,racers,sizeof racer_before));
            capture_camera(); ++orbit_calls;
        }
    }
}
static void route_setup(unsigned source,unsigned position,unsigned viewport,unsigned pattern)
{
    static const int16_t modes[]={-1,0,1,2,-2};
    reset(pattern);
    for(unsigned i=0;i<4;++i) {
        CircuitEntry *entry=&entries[i]; entry->position_mode=modes[position];
        entry->duration=i==0?16:i==1?32:i==2?7:0; entry->next_index=i==3?-1:(int32_t)i+1;
        entry->position_x=(int32_t)(0x7ffffff0u-i*0x12345u); entry->position_y=-20001-(int32_t)i*777; entry->position_z=(int32_t)(0x80000020u+i*555u);
        entry->blend=(int16_t)(i*17003u-27001u); entry->pull=(int16_t)(12001u-i*20003u); entry->distance=(int16_t)(i*30001u+17u);
        entry->forward_offset=(int32_t)(0x7fffff01u-i*70007u); entry->vertical_offset=(int32_t)(0x80012345u+i*55007u); entry->lateral_offset=(int32_t)(0x12345789u-i*30001u);
        entry->viewport_width.word=viewport==0 || viewport==1?512:viewport==2?513:viewport==3?(int32_t)0xf00d0200u:511;
        entry->viewport_height.word=viewport==0?256:viewport==1 || viewport==2?257:259;
    }
    for(unsigned i=0;i<3;++i) {
        racers[i].camera_left=512; racers[i].camera_right=256;
        ships[i].dir[0]=4096; ships[i].dir[1]=-991; ships[i].dir[2]=2027;
        ships[i].lateral_x=-4096; ships[i].lateral_y=3023; ships[i].lateral_z=705;
        ships[i].up_axis[0]=501; ships[i].up_axis[1]=-7001; ships[i].up_axis[2]=INT32_MAX;
    }
    unsigned target=(source+pattern+1)%3;
    if(viewport==4) racers[target].camera_left=513;
    if(viewport==5) { route.class_width=0x10000; racers[target].camera_left=0; }
    ships[source].ship_index=target;
}
static void route_call(unsigned fixed,unsigned entry_index,unsigned source,int32_t range,int32_t view,int32_t param)
{
    route.entry=&entries[entry_index];
    Ship ship_before[3]; Racer racer_before[3]; CircuitEntry entries_before[8]; CircuitConfig config_before;
    memcpy(ship_before,ships,sizeof ship_before); memcpy(racer_before,racers,sizeof racer_before); memcpy(entries_before,entries,sizeof entries_before);
    memcpy(&config_before,config,sizeof config_before);
    if(fixed) ship_camera_route_static(&route,params,&params[4],&params[5],&params[6],range,&ships[source]);
    else ship_camera_route(&route,params,&params[4],&params[5],&params[6],range,&ships[source],view,param);
    assert(!memcmp(ship_before,ships,sizeof ship_before) && !memcmp(entries_before,entries,sizeof entries_before) && !memcmp(&config_before,config,sizeof config_before));
    for(unsigned i=0;i<3;++i) {
        size_t offset=offsetof(Racer,camera_left),tail=offset+4;
        assert(!memcmp(&racer_before[i],&racers[i],offset));
        assert(!memcmp((uint8_t *)&racer_before[i]+tail,(uint8_t *)&racers[i]+tail,sizeof(Racer)-tail));
        word((int32_t)racers[i].camera_left); word((int32_t)racers[i].camera_right);
    }
    for(unsigned i=0;i<8;++i) word(params[i]);
    word(route.trace.range); word(route.trace.scaled); word(route.trace.duration); word(route.trace.param); word(route.trace.route_duration); word(route.trace.remaining);
    capture_gte(); if(fixed) ++fixed_calls; else ++route_calls;
}
static void route_cases(void)
{
    static const int32_t ranges[]={-2147483000,-33,-1,0,1,15,16,17,47,48,49,54,55,56,100,2147483000};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned source=0;source<3;++source)
        for(unsigned position=0;position<5;++position) for(unsigned mode=0;mode<3;++mode)
            for(unsigned initial=0;initial<3;++initial) for(unsigned r=0;r<16;++r) {
                route_setup(source,position,(r+position+initial+source)%6,pattern);
                static const int32_t viewport_words[]={0x8000,-32768,32767,(int32_t)0xf00d0200u,0x1000200,512,INT32_MIN,INT32_MAX};
                for(unsigned i=0;i<4;++i) {
                    entries[i].viewport_width.word=viewport_words[(i+r+initial)%8];
                    entries[i].viewport_height.word=viewport_words[(i*3+r+position+source)%8];
                }
                unsigned view=(source+position)&1; config->view[view].mode=mode;
                config->view[view].route_duration=mode==1?0:pattern?-31:37;
                route_call(0,initial==2?3:initial,source,ranges[r],view,pattern?INT32_MAX:3);
            }
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned source=0;source<3;++source)
        for(unsigned position=0;position<5;++position) for(unsigned viewport=0;viewport<6;++viewport) {
            route_setup(source,position,viewport,pattern);
            route.views=NULL; route.entries=NULL;
            route_call(1,viewport%4,source,pattern?INT32_MIN:INT32_MAX,INT32_MIN,INT32_MAX);
        }
}
static unsigned blend_calls, blend_static_calls, blend_held_calls;
/* 800f3388 for both defined view modes. Other modes abort natively (no range). */
static void blend_cases(void)
{
    static const int32_t clocks[]={-5,0,7,400};
    static const int32_t limits[]={-1,-7,0,6,8,INT32_MAX};
    static const int32_t timers[]={-3,0,1,400,INT32_MIN};
    static const unsigned views[]={0,1,2,CIRCUIT_VIEW_COUNT-1};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned vi=0;vi<sizeof views/sizeof *views;++vi) for(unsigned mode=0;mode<2;++mode)
        for(unsigned blend_mode=0;blend_mode<3;++blend_mode) for(unsigned variant=0;variant<24;++variant) {
            const unsigned view=views[vi];
            unsigned source=variant%3,initial=(variant/3)%3,selected=(variant/4)%3,first=(variant+1)%4;
            int32_t clock=clocks[variant%4],state=variant%2?2:0;
            uint8_t replay=(uint8_t)((variant/6)%3);
            route_setup(source,(variant+mode)%5,(variant+view)%6,pattern);
            if(variant%4==3) for(unsigned i=0;i<4;++i) entries[i].pull=0;
            for(unsigned i=0;i<3;++i) ships[i].timer=timers[(variant+i*2)%5];
            for(unsigned i=0;i<32;++i) {
                for(unsigned axis=0;axis<3;++axis)
                    sections[i].pos[axis]=(int32_t)(0x7fff0000u*(axis+1)+i*0x1234567u*(axis+2)+pattern*0x9e3779b9u);
                sections[i].next=&sections[(i+1)%32];
            }
            unsigned at=source+1,start=variant%3==0?at:variant%3==1?(at+31)%32:(at+20)%32;
            for(unsigned v=0;v<CIRCUIT_VIEW_COUNT;++v) {
                CircuitView *cv=&config->view[v];
                cv->mode=v==view?(int32_t)mode:(int32_t)(1-mode);
                cv->section=&sections[start];
                cv->entry_a=(int32_t)((variant+v)%4); cv->entry_b=(int32_t)((variant/2+v+1)%3);
                cv->param_a=pattern?INT32_MAX:3+(int32_t)variant; cv->param_b=pattern?-5:(int32_t)variant*7;
                cv->route_duration=pattern?-31:37; cv->limit=limits[(variant+v*2+blend_mode)%6];
            }
            const int32_t *candidates[3]={&config->view[view].entry_a,&config->view[view].entry_b,&config->view[view^1].entry_b};
            int32_t held[3]={(int32_t)0x80000011u,-1234567,(int32_t)(0x13579bdu*(variant+1))},flag=pattern?7:-1;
            Ship ship_before[3]; Racer racer_before[3]; CircuitEntry entries_before[8]; CircuitConfig config_before;
            memcpy(ship_before,ships,sizeof ship_before); memcpy(racer_before,racers,sizeof racer_before); memcpy(entries_before,entries,sizeof entries_before);
            route.entry_index=candidates[initial]; route.entry=&entries[first]; route.entry_b_mode=state;
            memcpy(&config_before,config,sizeof config_before);
            ShipCameraBlend blend={.route=&route,.ships=ships,.selected=(int32_t)selected,.clock=clock,
                                   .blend_mode=(int32_t)blend_mode,.replay=replay,.held={held[0],held[1],held[2]},.blend_flag=flag};
            ship_camera_blend(&blend,params,params+4,params+8,params+12,&ships[source],(int32_t)view,gte);
            assert(route.entry_index==candidates[initial] && route.entry==&entries[first]);
            word(route.entry_index==candidates[0]?0:route.entry_index==candidates[1]?1:route.entry_index==candidates[2]?2:UINT32_MAX);
            word((uint32_t)(route.entry-entries)); assert(route.entry_b_mode==state);
            for(unsigned i=0;i<3;++i) held[i]=blend.held[i];
            flag=blend.blend_flag;
            assert(!memcmp(ship_before,ships,sizeof ship_before) && !memcmp(entries_before,entries,sizeof entries_before));
            for(unsigned v=0;v<CIRCUIT_VIEW_COUNT;++v) { word(config->view[v].limit); config_before.view[v].limit=config->view[v].limit; }
            assert(!memcmp(&config_before,config,sizeof config_before));
            for(unsigned i=0;i<3;++i) {
                size_t offset=offsetof(Racer,camera_left),tail=offset+4;
                assert(!memcmp(&racer_before[i],&racers[i],offset));
                assert(!memcmp((uint8_t *)&racer_before[i]+tail,(uint8_t *)&racers[i]+tail,sizeof(Racer)-tail));
                word((int32_t)racers[i].camera_left); word((int32_t)racers[i].camera_right);
            }
            for(unsigned i=0;i<16;++i) word(params[i]);
            for(unsigned i=0;i<3;++i) word(held[i]);
            word(flag);
            word(route.trace.range); word(route.trace.scaled); word(route.trace.duration); word(route.trace.param); word(route.trace.route_duration); word(route.trace.remaining);
            capture_gte(); ++blend_calls;
            if(blend_mode==2 && initial==1 && state==2) ++blend_static_calls;
            if(blend_mode==0 && view==0 && !(config->view[0].limit==-1 || (ships[source].timer>0 && replay==0))) ++blend_held_calls;
        }
}

static void spectator_lens(void)
{
    const CircuitEntry keys[] = {
        {.duration = 4, .next_index = 1, .viewport_width.word = 400, .viewport_height.word = 200},
        {.next_index = -1, .viewport_width.word = 600, .viewport_height.word = 300},
        {.next_index = -1, .viewport_width.word = 700, .viewport_height.word = 350},
    };
    CircuitView view = {.mode = 1, .entry_b = 2};
    Racer racer = {.camera_left = 123, .camera_right = 456};
    Ship ship = {.timer = 330};
    int16_t left = 0, right = 0;
    ShipCameraRoute route = {.entries = keys, .views = &view, .racers = &racer,
        .class_width = 512, .class_height = 256, .lens_left = &left, .lens_right = &right};
    ShipCameraBlend blend = {.route = &route, .ships = &ship, .blend_mode = 1};
    int32_t eye[3], a[3], b[3], roll;
    /* Entry B must retain the interpolated lens from A. */
    ship_camera_blend(&blend, eye, a, b, &roll, &ship, 0, gte);
    assert(left == 500 && right == 250);
    assert(racer.camera_left == 123 && racer.camera_right == 456);
    /* The next shot starts at class defaults, so a terminal key can set its lens. */
    view.entry_a = 2;
    ship_camera_blend(&blend, eye, a, b, &roll, &ship, 0, gte);
    assert(left == 700 && right == 350);
    assert(racer.camera_left == 123 && racer.camera_right == 456);
}

static void timed_route_substeps(void)
{
    const CircuitEntry keys[] = {
        {.position_mode = -1, .duration = 2, .next_index = 1},
        {.position_mode = -1, .duration = 2, .next_index = 2, .position_x = 16},
        {.position_mode = -1, .next_index = -1, .position_x = 32},
    };
    CircuitView view = {.mode = 1, .limit = -1};
    Racer racer = {0};
    Ship ship = {.timer = 330};
    ShipCameraRoute route = {.entries = keys, .views = &view, .racers = &racer};
    ShipCameraBlend blend = {.route = &route, .ships = &ship, .blend_mode = 1, .timer_delta = 2};
    int32_t eye[3], a[3], b[3], roll;
    for (int32_t tick = 0; tick < 2; ++tick) {
        for (unsigned phase = 0; phase < 8; ++phase) {
            blend.step = (ShipMotionStep){8, phase};
            ship_camera_blend(&blend, eye, a, b, &roll, &ship, 0, gte);
            assert(eye[0] == tick * 16 + 2 * (int32_t)(phase + 1));
        }
        ship.timer -= 2;
    }
    blend.replay = 1; /* The authored launch holds a single shot. */
    ship_camera_blend(&blend, eye, a, b, &roll, &ship, 0, gte);
    assert(eye[0] == 32);
}

static void distance_route_substeps(void)
{
    const CircuitEntry keys[] = {
        {.position_mode = -1, .duration = 32, .next_index = 1},
        {.position_mode = -1, .next_index = -1, .position_x = 8192},
    };
    Section section = {0};
    CircuitView view = {.section = &section, .mode = 0, .route_duration = 8192, .param_a = 32, .param_b = 32};
    Racer racer = {0};
    Ship ship = {.section = &section};
    ShipCameraRoute route = {.entries = keys, .views = &view, .racers = &racer};
    ShipCameraBlend blend = {.route = &route, .blend_mode = 1};
    int32_t eye[3], a[3], b[3], roll;
    for (unsigned phase = 0; phase < 8; ++phase) {
        blend.step = (ShipMotionStep){8, phase};
        ship.pos.vx = 4096 + 8 * (int32_t)phase;
        ship_camera_blend(&blend, eye, a, b, &roll, &ship, 0, gte);
        assert(eye[0] == ship.pos.vx);
    }
}

static void mixed_route_substeps(void)
{
    CircuitEntry keys[] = {
        {.position_mode = 1, .position_x = 8192, .next_index = 1, .duration = 256},
        {.blend = 256, .next_index = -1},
        {.position_mode = 1, .next_index = -1},
    };
    Section section = {0};
    CircuitView view = {.section = &section, .mode = 0, .route_duration = 2048, .param_a = 256,
                        .param_b = 256, .entry_b = 2};
    Racer racer = {0};
    Ship ship = {.section = &section};
    ShipCameraRoute route = {.entries = keys, .views = &view, .racers = &racer};
    ShipCameraBlend blend = {.route = &route, .blend_mode = 1};
    int32_t eye[3], a[3], b[3], roll;
    for (unsigned phase = 0; phase < 8; ++phase) {
        blend.step = (ShipMotionStep){8, phase};
        ship.pos.vx = 1000 + (int32_t)phase;
        ship_camera_blend(&blend, eye, a, b, &roll, &ship, 0, gte);
        assert(eye[0] == ship.pos.vx * 4);
    }
    /* A constant pull along X must stay constant across a 64-unit boundary. */
    keys[0].position_mode = 0;
    keys[0].pull = keys[1].pull = 32;
    for (ship.pos.vx = 1019; ship.pos.vx < 1027; ship.pos.vx++) {
        ship_camera_blend(&blend, eye, a, b, &roll, &ship, 0, gte);
        assert(eye[0] == ship.pos.vx - 512);
    }
}

/* These adapters bind the same actual native handlers to Racer's existing
 * two-argument callback ABI. No stub replaces a selected camera operation. */
static VECTOR *stationary_position;
static uint8_t replay_override;
static int32_t section_mode, selected_ship;
static ShipReplaySelection selection;
static void replay_select(ViewCamera *cam,Racer *racer)
{
    (void)cam; ship_camera_replay_select(&selection,racer);
    racer->f39c(racer->camera,racer);
}
static void replay_moving(ViewCamera *cam,Racer *racer)
{
    ship_camera_replay_orbit(cam,racer,ships,replay_override,replay_select,gte,(ShipMotionStep){0});
}
static void replay_orbit(ViewCamera *cam,Racer *racer)
{
    ship_camera_orbit(cam,racer,ships,selected_ship,gte);
}
static void replay_chase(ViewCamera *cam,Racer *racer)
{
    ship_camera_chase(cam,racer,ships,section_mode,gte);
}
static void replay_stationary(ViewCamera *cam,Racer *racer)
{
    ship_camera_replay_fixed(cam,racer,ships,stationary_position,replay_override,replay_select,gte,(ShipMotionStep){0});
}
static unsigned handler_id(const Racer *racer)
{
    void (*const ids[])(ViewCamera *,Racer *)={replay_moving,replay_orbit,replay_chase,replay_stationary,replay_select};
    for(unsigned i=0;i<5;++i) if(racer->f39c==ids[i]) return i;
    abort();
}
static void replay_setup(unsigned source,unsigned style,unsigned pattern)
{
    reset(pattern);
    static VECTOR native_stationary;
    stationary_position=&native_stationary;
    *stationary_position=(VECTOR){(int32_t)(0x7ffffff0u+style),-1937,(int32_t)(0x80000020u-style),0x175a2193};
    for(unsigned i=0;i<32;++i) {
        sections[i].pos[0]=(int32_t)(0x80000020u+i*57001u);
        sections[i].pos[1]=(int32_t)(0x7fffff00u-i*701u);
        sections[i].pos[2]=(int32_t)(0x12345u+i*27001u);
        sections[i].flags=(i==3?16:0)|(i==19?(style&1?8:0)|(style&2?4:0):0);
        sections[i].next=&sections[(i+1)%32]; sections[i].prev=&sections[(i+31)%32]; sections[i].branch=NULL;
    }
    if(style&4) {
        sections[3].branch=&sections[19];
    }
    static const int32_t directions[]={INT32_MIN,-4097,-4096,-17,-8,-1,0,1,7,8,4096,4097,INT32_MAX};
    for(unsigned i=0;i<3;++i) {
        racers[i].ship_index=(source+i)%3;
        racers[i].camera_sink=(int32_t)(pattern?0x7fffff01u-style*19:0x80000007u+style*37);
        for(unsigned axis=0;axis<3;++axis) {
            ships[i].angle[axis]=angles[(style+i*3+axis*5)%15];
            ships[i].dir[axis]=directions[(style+i*5+axis*3)%13];
        }
        racers[i].f39c=replay_moving;
    }
    for(unsigned axis=0;axis<3;++axis) camera->lag[axis]=angles[(style+axis*5)%15];
    replay_override=0; section_mode=(int32_t[]){0,1,2,-1}[style%4]; selected_ship=(source+1)%3;
    selection=(ShipReplaySelection){.ships=ships,.random_a=(int32_t)(0x7fffff01u+style*3u),
        .random_b=(int32_t)(style*0x1234567u),.override=&replay_override};
    selection.handlers[0]=replay_moving; selection.handlers[1]=replay_orbit;
    selection.handlers[2]=replay_chase; selection.handlers[3]=replay_stationary;
}
static void replay_call(unsigned which)
{
    Racer before[3]; Ship ships_before[3]; Section sections_before[32];
    memcpy(before,racers,sizeof before); memcpy(ships_before,ships,sizeof ships_before); memcpy(sections_before,sections,sizeof sections_before);
    ShipReplaySelection selection_before=selection;
    if(which==0) replay_moving(camera,&racers[2]);
    else if(which==1) replay_chase(camera,&racers[2]);
    else if(which==2) replay_stationary(camera,&racers[2]);
    else replay_select(camera,&racers[2]);
    assert(!memcmp(&selection_before,&selection,sizeof selection));
    assert(!memcmp(sections_before,sections,sizeof sections_before));
    for(unsigned i=0;i<3;++i) {
        Racer *old=&before[i],*now=&racers[i];
        /* The only Racer writes in this closure are the actual vertical
         * history, phase and installed callback; all other bytes survive. */
        if(i==2) { old->camera_sink=now->camera_sink; old->replay_camera_timer=now->replay_camera_timer; old->f39c=now->f39c; }
        assert(!memcmp(old,now,sizeof *old));
        if(which==3 && i==racers[2].ship_index) ships_before[i].flags=ships[i].flags;
        assert(!memcmp(&ships_before[i],&ships[i],sizeof ships[i]));
        word((uint32_t)racers[i].camera_sink); word((int32_t)racers[i].replay_camera_timer);
        word(handler_id(&racers[i])); word(ships[i].flags);
    }
    word(stationary_position->vx); word(stationary_position->vy); word(stationary_position->vz); word(stationary_position->pad);
    word(replay_override); capture_camera();
    if(which==3) { unsigned selected=handler_id(&racers[2]); assert(selected<4); ++selection_targets[selected]; }
    if(which==0) ++replay_calls; else if(which==1) ++chase_calls; else if(which==2) ++stationary_calls; else ++selection_calls;
}
static void replay_cases(void)
{
    static const int16_t phases[]={0,1,2,149,150,-1,INT16_MIN,INT16_MAX};
    static const uint8_t overrides[]={0,1,255};
    for(unsigned which=0;which<3;++which) for(unsigned pattern=0;pattern<2;++pattern)
        for(unsigned source=0;source<3;++source) for(unsigned style=0;style<15;++style)
            for(unsigned phase=0;phase<8;++phase) for(unsigned override=0;override<3;++override) {
                if(which==1 && override!=0) continue;
                replay_setup(source,style,pattern);
                racers[2].replay_camera_timer=phases[phase]; replay_override=overrides[override];
                /* Chase has no phase/override input. Vary its narrowing and
                 * history boundary here instead of duplicating identical calls. */
                if(which==1) {
                    for(unsigned axis=0;axis<3;++axis) camera->lag[axis]=phases[(phase+axis*3)%8];
                    racers[2].camera_sink=(int32_t)(phase*0x24924925u+pattern*17u);
                }
                replay_call(which);
            }
    /* Actual consecutive camera updates retain lag, fixed view and callbacks;
     * expiry installs selection, and invoking that callback executes the newly
     * selected real camera body rather than a callback stub. */
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned which=0;which<3;++which) {
        replay_setup(1,9,pattern); racers[2].replay_camera_timer=2;
        for(unsigned frame=0;frame<155;++frame) {
            if(frame==77) replay_override=255;
            if(handler_id(&racers[2])==4) replay_call(3);
            else replay_call(which);
        }
    }
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned source=0;source<3;++source)
        for(unsigned style=0;style<16;++style) for(unsigned flag=0;flag<4;++flag)
            for(unsigned override=0;override<3;++override) {
                replay_setup(source,style,pattern); replay_override=overrides[override];
                ships[racers[2].ship_index].flags_ec=(uint32_t[]){0,0x8000,0x10000,UINT32_MAX}[flag];
                ships[racers[2].ship_index].flags=(uint32_t[]){0,4,0x10004,UINT32_MAX}[style%4];
                replay_call(3);
            }
}

static void replay_substeps(void)
{
    for (unsigned fixed = 0; fixed < 2; ++fixed) {
        replay_setup(1, 9, 0);
        Racer *racer = &racers[2];
        Ship *ship = &ships[racer->ship_index];
        racer->f39c = fixed ? replay_stationary : replay_moving;
        racer->replay_camera_timer = 0;
        for (int tick = 0; tick < 150; ++tick) {
            for (unsigned phase = 0; phase < 8; ++phase) {
                const ShipMotionStep step = {8, phase};
                ship->section = &sections[(1 + tick + phase) % 32];
                ship->pos.vx = 1000 * tick + 100 * (int32_t)phase;
                if (fixed) {
                    ship_camera_replay_fixed(camera, racer, ships, stationary_position, 0, replay_select, gte, step);
                    assert(camera->section == &sections[12]);
                    assert(object->x == (int32_t)(0u - (uint32_t)sections[12].pos[0]));
                } else {
                    ship_camera_replay_orbit(camera, racer, ships, 0, replay_select, gte, step);
                    assert(camera->section == ship->section);
                }
                assert(racer->replay_camera_timer == 149 - tick);
                assert(racer->f39c == (tick == 149 ? replay_select : fixed ? replay_stationary : replay_moving));
            }
        }
        replay_override = 1;
        racer->f39c(camera, racer);
        assert(!replay_override && racer->f39c == replay_orbit && camera->section == ships[selected_ship].section);
    }
}
static void peek_cases(void)
{
    static const int32_t part_a[]={0,1,-1,INT32_MIN,INT32_MAX,0x55555555,(int32_t)0xaaaaaaaau,-32769};
    reset(1);
    for(unsigned i=0;i<128;++i) for(unsigned a=0;a<8;++a) {
        int32_t b=(int32_t)(i*0x24924925u+((uint32_t)i<<16));
        word(ship_random_peek(part_a[a],b)); word(part_a[a]); word(b);
        capture_gte(); ++peek_calls;
    }
}

static unsigned neighbor_calls, reverse_calls, transform_calls, quad_calls, contains_calls;
static unsigned contained[2];
static void neighbor_cases(void)
{
    for(unsigned pattern=0;pattern<2;++pattern) for(int16_t count=1;count<=20;++count)
        for(unsigned style=0;style<8;++style) for(unsigned flags=0;flags<5;++flags) {
            reset(pattern); memset(ships,pattern?0xa7:0x5b,20*sizeof *ships);
            ShipListEntry native_order[20]; ShipListEntry *order=native_order;
            for(unsigned i=0;i<20;++i) {
                order[i]=(ShipListEntry){(int16_t)(0x7ff0u+i),(int16_t)(i%count)};
                ships[i].flags_ec=0xa5000011u;
                if(flags==1 || (flags==2 && i!=0) ||
                   (flags==3 && i!=(unsigned)((count-15%count)%count)) ||
                   (flags==4 && i!=(unsigned)((count-16%count)%count)))
                    ships[i].flags_ec|=0x8000;
            }
            int32_t self=style<4?(int32_t)(style%count):(int32_t)count;
            if(style&1) self=(int32_t)((uint32_t)self+0x12340000u);
            if(style==7) self=-65537;
            Ship before[20]; ShipListEntry order_before[20];
            memcpy(before,ships,sizeof before); memcpy(order_before,order,sizeof order_before);
            word(ship_neighbor(ships,order,count,self,0x8000u));
            assert(!memcmp(before,ships,sizeof before) && !memcmp(order_before,order,sizeof order_before));
            for(unsigned i=0;i<20;++i) { word(ships[i].flags_ec); word((int32_t)order[i].lap_position); word((int32_t)order[i].ship_index); }
            capture_gte(); ++neighbor_calls;
        }
}
static void reverse_call(void)
{
    Ship before[3]; Racer previous[3]; Section section_before[32];
    memcpy(before,ships,sizeof before); memcpy(previous,racers,sizeof previous); memcpy(section_before,sections,sizeof section_before);
    ship_camera_reverse(camera,&racers[2],ships,section_mode,gte);
    previous[2].camera_sink=racers[2].camera_sink;
    assert(!memcmp(previous,racers,sizeof previous) && !memcmp(before,ships,sizeof before) && !memcmp(section_before,sections,sizeof section_before));
    for(unsigned i=0;i<3;++i) word(racers[i].camera_sink);
    capture_camera(); ++reverse_calls;
}
static void reverse_cases(void)
{
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned source=0;source<3;++source)
        for(unsigned style=0;style<15;++style) for(unsigned branch=0;branch<2;++branch) {
            replay_setup(source,style,pattern);
            ships[racers[2].ship_index].flags=branch?0xa5000004u:0xa5000000u;
            reverse_call();
            for(unsigned frame=0;frame<12;++frame) {
                ships[racers[2].ship_index].flags^=4;
                ships[racers[2].ship_index].pos.vx=(int32_t)((uint32_t)ships[racers[2].ship_index].pos.vx+0x10003u);
                reverse_call();
            }
        }
}
static void transform_cases(void)
{
    static const int32_t indices[]={-9,-8,-1,0,1,2,3,17,254,255,256,257,299,300};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned style=0;style<9;++style) {
        reset(pattern);
        VariableRecordList native_list; VariableRecordList *list=&native_list;
        VariableRecordTableEntry native_table[324]; VariableRecordTableEntry *table=native_table;
        memset(list,pattern?0xa7:0x5b,sizeof *list);
        for(unsigned i=0;i<324;++i) table[i]=(VariableRecordTableEntry){angles[(i+style)%15],angles[(i*3+style)%15],angles[(i*7+style)%15]};
        list->table=table+12;
        if(style<3) {
            for(unsigned i=0;i<5;++i) gte_write_ctrl(gte,i,0);
            gte_write_ctrl(gte,0,style==0?4096:0x80007fff);
            gte_write_ctrl(gte,2,style==0?4096:0x7fff8000);
            gte_write_ctrl(gte,4,style==0?4096:0x7fff);
            for(unsigned i=5;i<8;++i) gte_write_ctrl(gte,i,style==0?0:style==1?INT32_MIN:INT32_MAX);
        }
        VariableRecordList before=*list; VariableRecordTableEntry table_before[324]; memcpy(table_before,table,sizeof table_before);
        for(unsigned index=0;index<sizeof indices/sizeof indices[0];++index) {
            VECTOR *out=(VECTOR *)params;
            Gte other; memset(&other,0x99,sizeof other); Gte other_before=other;
            ship_psyz_gte_bind(&other);
            ship_model_vertex_transform(out,list,indices[index],gte);
            assert(ship_psyz_gte_bind(gte)==&other && !memcmp(&other,&other_before,sizeof other));
            assert(!memcmp(&before,list,sizeof before) && !memcmp(table_before,table,sizeof table_before));
            word(out->vx); word(out->vy); word(out->vz); word(out->pad); capture_gte(); ++transform_calls;
        }
    }
}
static void quad_cases(void)
{
    static const int32_t coordinates[]={0,1,-1,63,64,4095,4096,46340,46341,65535,-65536,INT32_MIN,INT32_MAX};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned style=0;style<512;++style) {
        reset(pattern); VECTOR points[4];
        for(unsigned i=0;i<4;++i) points[i]=(VECTOR){coordinates[(style+i*3)%13],coordinates[(style/13+i*5)%13],coordinates[(style/169+i*7)%13],(int32_t)(0xa5570000u+i)};
        if(style<3) {
            points[0]=(VECTOR){-4096,-4096,0,1}; points[1]=(VECTOR){4096,-4096,0,2};
            points[2]=(VECTOR){-4096,4096,0,3}; points[3]=(VECTOR){4096,4096,0,4};
            if(style==1) points[0]=(VECTOR){0,0,0,INT32_MIN};
            if(style==2) for(unsigned i=0;i<4;++i) points[i].vx=(int32_t)((uint32_t)points[i].vx-20000u);
        }
        word(ship_quad_angle(points[0],points[1],points[2],points[3],gte));
        raw(points,sizeof points); capture_gte(); ++quad_calls;
    }
}
static void contains_cases(void)
{
    static const int32_t heights[]={0,1,-1,4096,-4097,INT32_MIN,INT32_MAX};
    static const int32_t modes[]={1,0,2,-1};
    static const int32_t coords[]={0,2048,-2048,4096,-4096,4097,-4097,65535,INT32_MIN,INT32_MAX};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned style=0;style<20;++style)
        for(unsigned height=0;height<7;++height) for(unsigned mode=0;mode<4;++mode) {
            reset(pattern);
            Circuit native_circuit; Circuit *circuit=&native_circuit;
            TrackFace native_faces[2]; TrackFace *faces=native_faces;
            TrackPoint native_points[8]; TrackPoint *points=native_points;
            memset(circuit,pattern?0xa7:0x5b,sizeof *circuit); memset(faces,pattern?0xa7:0x5b,2*sizeof *faces);
            circuit->point_count=8; circuit->face_count=2;
            circuit->points=points; circuit->faces=faces;
            for(unsigned i=0;i<8;++i) points[i]=(TrackPoint){i%4<2?-4096:4096,0,(i&1)?4096:-4096};
            for(unsigned i=4;i<8;++i) { points[i].vx+=8192; points[i].vz+=2048; }
            faces[0].point[0]=0; faces[0].point[1]=1; faces[0].point[2]=3; faces[0].point[3]=2;
            faces[1].point[0]=4; faces[1].point[1]=5; faces[1].point[2]=7; faces[1].point[3]=6;
            faces[0].normal=(Normal){style<10?0:angles[style-10],4096,style<10?0:angles[(style-10+7)%15]};
            VECTOR position={coords[style%10],style<10?0:coords[(style+3)%10],coords[(style/10)%10],0x73737373};
            Circuit before=*circuit; TrackFace faces_before[2]; TrackPoint points_before[8];
            memcpy(faces_before,faces,sizeof faces_before); memcpy(points_before,points,sizeof points_before);
            uint32_t result;
            result=ship_face_contains(circuit,faces,position,heights[height],modes[mode],gte);
            assert(result<2); ++contained[result]; word(result);
            assert(!memcmp(&before,circuit,sizeof before) && !memcmp(faces_before,faces,sizeof faces_before) && !memcmp(points_before,points,sizeof points_before));
            raw(faces,2*sizeof *faces); raw(points,8*sizeof *points); capture_gte(); ++contains_calls;
        }
    assert(contained[0] && contained[1]);
}

static unsigned nearest_calls, contact_calls, orientation_calls, angle_calls, place_calls;
static Circuit *geometry_circuit;
static TrackFace *geometry_faces;
static TrackPoint *geometry_points;
static void geometry_setup(unsigned source,unsigned style,unsigned pattern)
{
    replay_setup(source,style,pattern);
    static Circuit circuit;
    static TrackFace faces[96];
    static TrackPoint points[128];
    geometry_circuit=&circuit; geometry_faces=faces; geometry_points=points;
    memset(geometry_circuit,pattern?0xa7:0x5b,sizeof *geometry_circuit);
    memset(geometry_faces,pattern?0xa7:0x5b,96*sizeof *geometry_faces);
    geometry_circuit->point_count=128; geometry_circuit->face_count=96; geometry_circuit->section_count=32;
    geometry_circuit->sections=sections; geometry_circuit->faces=geometry_faces; geometry_circuit->points=geometry_points;
    static const int32_t offsets[]={0,1749,1750,1751,3699,3700,3701,-32768,32767};
    for(unsigned i=0;i<32;++i) {
        sections[i].pos[0]=style<9?0:(int32_t)(i*1701u-15000u);
        sections[i].pos[1]=style<9?0:(int32_t)(i*137u-1100u);
        sections[i].pos[2]=style<9?0:(int32_t)(i*2531u-27000u);
        if(style>=20) { sections[i].pos[0]=(int32_t)(0x7ffffff0u+i*1701u); sections[i].pos[1]=(int32_t)(0x80000017u-i*137u); }
        if(style<9) sections[i].flags=pattern?2:0;
        else sections[i].flags|=(i+style)%7==0?2:0;
        sections[i].route=(int16_t)(i*1037u-15000u); sections[i].face=(int16_t)(i*3);
        for(unsigned corner=0;corner<4;++corner) {
            geometry_points[i*4+corner]=(TrackPoint){
                (int32_t)((uint32_t)sections[i].pos[0]+(corner<2?0xfffff000u:4096u)),
                sections[i].pos[1],
                (int32_t)((uint32_t)sections[i].pos[2]+(corner&1?4096u:0xfffff000u))};
        }
        for(unsigned f=0;f<3;++f) {
            TrackFace *face=&geometry_faces[i*3+f];
            face->point[0]=(int16_t)(i*4); face->point[1]=(int16_t)(i*4+1);
            face->point[2]=(int16_t)(i*4+3); face->point[3]=(int16_t)(i*4+2);
            face->normal=(Normal){style>=18?angles[(i+style)%15]:0,4096,style>=18?angles[(i+style+5)%15]:0};
            face->flags=1;
        }
        if(style&1) geometry_faces[i*3].flags=0;
    }
    if(style>=12) {
        sections[2].branch=&sections[23]; sections[5].branch=&sections[19];
        sections[1].flags|=style&1?16:0;
        sections[19].flags=(sections[19].flags&~12u)|((style&1)?4:0)|((style&2)?8:0);
    }
    for(unsigned i=0;i<3;++i) {
        unsigned index=(i+3)%32;
        ships[i].pos=(VECTOR){style<9?offsets[style]:(int32_t)((uint32_t)sections[index].pos[0]+i*2301u-2177u),
            style<9?0:(int32_t)((uint32_t)sections[index].pos[1]+i*1407u-55u),
            style<9?0:(int32_t)((uint32_t)sections[index].pos[2]+i*3801u-3111u),0x63637373};
        ships[i].handler=NULL;
        ships[i].flags=0xa5000030u^(i*0x31u); ships[i].flags_ec=0xf00d2017u^(i*0x10003u);
        ships[i].section=&sections[index]; ships[i].last_section=&sections[31-i];
        racers[i].control_type=(uint8_t)((i+style)%3==0?0:(i+style)&1?1:255);
    }
}
static uint32_t geometry_section_id(const Section *section)
{
    assert(section>=sections && section<sections+32); return (uint32_t)(section-sections);
}
static void geometry_capture_ships(void)
{
    for(unsigned i=0;i<3;++i) {
        const Ship *ship=&ships[i]; assert(ship->handler==NULL);
        raw(ship,offsetof(Ship,handler));
        word(geometry_section_id(ship->section)); word(geometry_section_id(ship->last_section));
        size_t end=offsetof(Ship,unknown_169)+sizeof ship->unknown_169;
        raw(&ship->flags,end-offsetof(Ship,flags));
    }
    capture_gte();
}
static void section_cases(void)
{
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned style=0;style<24;++style)
        for(unsigned source=0;source<3;++source) for(unsigned containing=0;containing<2;++containing) {
            geometry_setup(source,style,pattern);
            Ship before[3]; Section section_before[32]; Racer racer_before[3];
            TrackFace faces_before[96]; TrackPoint points_before[128]; Circuit circuit_before=*geometry_circuit;
            memcpy(before,ships,sizeof before); memcpy(section_before,sections,sizeof section_before); memcpy(racer_before,racers,sizeof racer_before);
            memcpy(faces_before,geometry_faces,sizeof faces_before); memcpy(points_before,geometry_points,sizeof points_before);
            if(containing) ship_section_containing(&ships[source],geometry_circuit,gte);
            else ship_section_nearest(&ships[source],gte);
            before[source].section=ships[source].section; before[source].flags=ships[source].flags; before[source].flags_ec=ships[source].flags_ec;
            assert(!memcmp(before,ships,sizeof before) && !memcmp(section_before,sections,sizeof section_before) && !memcmp(racer_before,racers,sizeof racer_before));
            assert(!memcmp(faces_before,geometry_faces,sizeof faces_before) && !memcmp(points_before,geometry_points,sizeof points_before) && !memcmp(&circuit_before,geometry_circuit,sizeof circuit_before));
            geometry_capture_ships();
            if(containing) ++contact_calls; else ++nearest_calls;
        }
}
static void orientation_cases(void)
{
    static const int32_t counts[]={-1,0,1,2,3,5};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned style=0;style<24;++style)
        for(unsigned mode=0;mode<4;++mode) for(unsigned length=0;length<6;++length) {
            geometry_setup(style%3,style,pattern);
            ShipListEntry rows[5]; ShipListEntry *order=rows;
            for(unsigned i=0;i<5;++i) order[i]=(ShipListEntry){(int16_t)(i*23001u-11000u),(int16_t)((i*2+style)%3)};
            int32_t selected=(int32_t)(style%5)-1, race_mode=(int32_t[]){0,1,2,-1}[mode];
            Section section_before[32]; Racer racer_before[3]; TrackFace faces_before[96]; TrackPoint points_before[128];
            memcpy(section_before,sections,sizeof section_before); memcpy(racer_before,racers,sizeof racer_before);
            memcpy(faces_before,geometry_faces,sizeof faces_before); memcpy(points_before,geometry_points,sizeof points_before);
            ShipListEntry order_before[5]; memcpy(order_before,order,sizeof order_before);
            Gte other; memset(&other,0x99,sizeof other); Gte other_before=other;
            ship_psyz_gte_bind(&other);
            ship_orientation(ships,racers,order,counts[length],selected,race_mode,geometry_circuit,gte);
            assert(ship_psyz_gte_bind(gte)==&other && !memcmp(&other,&other_before,sizeof other));
            assert(!memcmp(section_before,sections,sizeof section_before) && !memcmp(racer_before,racers,sizeof racer_before));
            assert(!memcmp(faces_before,geometry_faces,sizeof faces_before) && !memcmp(points_before,geometry_points,sizeof points_before) && !memcmp(order_before,order,sizeof order_before));
            geometry_capture_ships(); ++orientation_calls;
        }
}
static void angle_cases(void)
{
    static const int32_t coordinates[]={0,1,-1,63,64,4095,4096,46340,46341,65535,-65536,INT32_MIN,INT32_MAX};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned style=0;style<1024;++style) {
        reset(pattern);
        VECTOR a={coordinates[style%13],coordinates[(style/13)%13],coordinates[(style/169)%13],0x75515117};
        VECTOR b={coordinates[(style+3)%13],coordinates[(style/13+5)%13],coordinates[(style/169+7)%13],(int32_t)0xafa32301u};
        if(style<4) { a=(VECTOR){4096,0,0,INT32_MAX}; b=(VECTOR){style==0?4096:style==1?-4096:0,style==2?4096:0,0,INT32_MIN}; }
        word(ship_vector_angle(a,b,gte));
        raw(&a,sizeof a); raw(&b,sizeof b); capture_gte(); ++angle_calls;
    }
}
static void place_cases(void)
{
    static const uint8_t counts[]={0,1,2,3,15,255};
    static const uint8_t destroyed[]={0,1,2,5,6,255};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned style=0;style<24;++style)
        for(unsigned self=0;self<3;++self) for(unsigned length=0;length<6;++length) {
            geometry_setup(self,style,pattern);
            int16_t rows[255]; int16_t *order=rows;
            for(unsigned i=0;i<255;++i) order[i]=(int16_t)((i*2+style)%3);
            for(unsigned i=0;i<3;++i) {
                ships[i].flags_ec=(style&1) && i==self?0x8000:((i+style)%7==0?0x8000:0x10000);
                ships[i].race_progress=(int32_t[]){0,-1,INT32_MIN,INT32_MAX}[(style+i*(style&1))%4];
                ships[i].lap_number=(int8_t[]){-128,-1,0,1,2,3,127}[(style+i)%7];
                racers[i].destroyed=destroyed[(style+i)%6];
                if(style>=18) { ships[i].flags_ec=0; ships[i].race_progress=17; racers[i].destroyed=0; }
            }
            Ship before[3]; Racer racer_before[3]; Section section_before[32]; int16_t order_before[255];
            memcpy(before,ships,sizeof before); memcpy(racer_before,racers,sizeof racer_before); memcpy(section_before,sections,sizeof section_before); memcpy(order_before,order,sizeof order_before);
            word(ship_race_place(ships,racers,order,counts[length],self,gte));
            assert(!memcmp(before,ships,sizeof before) && !memcmp(racer_before,racers,sizeof racer_before) && !memcmp(section_before,sections,sizeof section_before) && !memcmp(order_before,order,sizeof order_before));
            geometry_capture_ships(); ++place_calls;
        }
}

static unsigned classification_calls, feedback_reset_calls, feedback_request_calls, feedback_effect_calls, wall_soft_calls;
static const int32_t feedback_values[]={INT32_MIN,-1,0,1,5,INT32_MAX};
static void feedback_capture(void)
{
    for(unsigned i=0;i<3;++i) {
        const ShipRacerFeedback *r=&racers[i].feedback;
        word(r->enabled); word(r->request_value); word(r->request_priority);
        word(r->effect_value); word(r->effect_priority); word(r->effect_payload);
    }
}
static void classification_cases(void)
{
    static const uint8_t bytes[]={0,1,2,127,255};
    static const int32_t indices[]={INT32_MIN,-2,-1,0,1,2};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned kind=0;kind<5;++kind)
        for(unsigned mode=0;mode<5;++mode) for(unsigned index=0;index<6;++index) {
            reset(pattern);
            for(unsigned i=0;i<3;++i) { racers[i].control_type=bytes[(kind+i)%5]; racers[i].participant_enabled=bytes[(mode+i)%5]; }
            Racer before[3]; memcpy(before,racers,sizeof before);
            word(ship_racer_type_zero_mode_zero(indices[index]<0?NULL:racers,indices[index]));
            assert(!memcmp(before,racers,sizeof before));
            for(unsigned i=0;i<3;++i) { raw(&racers[i],5); fill(3); raw((const uint8_t *)&racers[i]+8,52-8); }
            feedback_capture(); capture_gte(); ++classification_calls;
        }
}
static void feedback_cases(void)
{
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned slot=0;slot<3;++slot) {
        reset(pattern); Racer before[3]; memcpy(before,racers,sizeof before);
        ship_racer_feedback_reset(&racers[slot].feedback);
        before[slot].feedback=racers[slot].feedback;
        assert(!memcmp(before,racers,sizeof before));
        feedback_capture(); capture_gte(); ++feedback_reset_calls;
    }
    for(unsigned effect=0;effect<2;++effect) for(unsigned pattern=0;pattern<2;++pattern)
        for(unsigned slot=0;slot<3;++slot) for(unsigned a=0;a<6;++a) for(unsigned b=0;b<6;++b)
        for(unsigned c=0;c<6;++c) for(unsigned d=0;d<6;++d) {
            reset(pattern);
            racers[slot].feedback=(ShipRacerFeedback){(int32_t)(0xa3510081u^slot),feedback_values[a],feedback_values[b],
                feedback_values[a],feedback_values[b],(int32_t)(0x7391aabbu^pattern)};
            Racer before[3]; memcpy(before,racers,sizeof before);
            int32_t payload=(int32_t)(0x80172341u^(a<<24)^(b<<16)^(c<<8)^d);
            if(effect) ship_racer_feedback_effect(&racers[slot].feedback,feedback_values[c],feedback_values[d],payload);
            else ship_racer_feedback_request(&racers[slot].feedback,feedback_values[c],feedback_values[d]);
            /* Compare the whole owner except the exact output lane. The
             * original EXE independently supplies every output word. */
            if(effect) {
                before[slot].feedback.effect_value=racers[slot].feedback.effect_value;
                before[slot].feedback.effect_priority=racers[slot].feedback.effect_priority;
                before[slot].feedback.effect_payload=racers[slot].feedback.effect_payload;
                ++feedback_effect_calls;
            } else {
                before[slot].feedback.request_value=racers[slot].feedback.request_value;
                before[slot].feedback.request_priority=racers[slot].feedback.request_priority;
                ++feedback_request_calls;
            }
            assert(!memcmp(before,racers,sizeof before));
            feedback_capture(); capture_gte();
        }
}
static void wall_soft_cases(void)
{
    static const int32_t distances[]={INT32_MIN,INT32_MIN+1,-1073741824,-600,-240,-41,-40,-1,0,1,INT32_MAX};
    static const int32_t selections[]={-1,0,1,2,255,INT32_MAX};
    static const int16_t normals[]={INT16_MIN,-4096,-1,0,1,4096,INT16_MAX};
    static const int16_t initial_levels[]={INT16_MIN,-101,-1,0,99,100,101,199,200,201,INT16_MAX};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned source=0;source<3;++source)
        for(unsigned target=0;target<3;++target) for(unsigned selected=0;selected<6;++selected)
        for(unsigned kind=0;kind<4;++kind) for(unsigned distance=0;distance<11;++distance) {
            unsigned style=kind+selected+source;
            geometry_setup(source,style,pattern);
            ships[source].ship_index=target;
            for(unsigned i=0;i<3;++i) {
                racers[i].control_type=(uint8_t[]){0,0,1,255}[(kind+i+3-target)%4];
                racers[i].participant_enabled=(uint8_t[]){0,1,0,2}[(kind+i+3-target)%4];
                racers[i].feedback.request_value=(int32_t[]){-1,5,6,INT32_MAX}[(distance+i)%4];
                racers[i].feedback.request_priority=(int32_t[]){-1,1,2,INT32_MAX}[(selected+i)%4];
                ships[i].vel=(VECTOR){(int32_t)(0x7fffffe0u+i*0x10203u),
                    (int32_t)(0x80000017u-i*137u),(int32_t)(0x193a7121u+i*197u),0x74746170};
            }
            TrackFace *face=&geometry_faces[0];
            face->normal=(Normal){normals[distance%7],normals[(distance+kind+2)%7],normals[(distance+source+4)%7]};
            TrackFace face_before=*face; Ship ship_before[3]; Racer racer_before[3];
            memcpy(ship_before,ships,sizeof ship_before); memcpy(racer_before,racers,sizeof racer_before);
            int16_t *levels;
            int16_t native_levels[2]; levels=native_levels;
            levels[0]=initial_levels[distance]; levels[1]=initial_levels[(distance+kind+1)%11];
            ship_wall_soft(&ships[source],face,distances[distance],racers,selections[selected],levels,false);
            ship_before[source].pos=ships[source].pos; ship_before[source].vel=ships[source].vel;
            racer_before[target].feedback.request_value=racers[target].feedback.request_value;
            racer_before[target].feedback.request_priority=racers[target].feedback.request_priority;
            assert(!memcmp(ship_before,ships,sizeof ship_before) && !memcmp(racer_before,racers,sizeof racer_before));
            assert(!memcmp(&face_before,face,sizeof face_before));
            word((int32_t)levels[0]); word((int32_t)levels[1]);
            raw(face,sizeof *face); feedback_capture(); geometry_capture_ships(); ++wall_soft_calls;
        }
}

static void wall_slide_cases(void)
{
    static const struct {
        Normal normal;
        int32_t distance;
        VECTOR incoming, expected;
    } cases[] = {
        {{4096, 0, 0}, -12, {-23, -275, 19000, 0}, {0, -275, 19000, 0}},
        {{3072, 0, -4096}, -41, {5916, 900, 4612, 0}, {6000, 900, 4500, 0}},
        {{0, 3072, -4096}, -40, {15000, 5916, 4612, 0}, {15000, 6000, 4500, 0}},
        {{3072, 0, -4096}, -40, {6000, 900, 4500, 0}, {6000, 900, 4500, 0}},
        {{3072, 0, -4096}, -12, {6084, 900, 4388, 0}, {6084, 900, 4388, 0}},
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        Ship ship = {.vel = cases[i].incoming};
        TrackFace face = {.normal = cases[i].normal};
        Racer racer = {0};
        int16_t levels[2] = {0};
        ship_wall_soft(&ship, &face, cases[i].distance, &racer, 0, levels, true);
        assert(ship.vel.vx == cases[i].expected.vx && ship.vel.vy == cases[i].expected.vy &&
               ship.vel.vz == cases[i].expected.vz);
    }
}

static unsigned active_order_calls, reset_flag_calls, disabled_calls, triangle_calls, signed_shift_calls;
static unsigned triangle_threshold[2];
static void active_order_cases(void)
{
    static const int16_t counts[]={INT16_MIN,-1,0,1,2,3,7,15,20};
    static const int16_t positions[]={INT16_MIN,-30000,-1,0,1,30000,INT16_MAX};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned style=0;style<24;++style)
        for(unsigned base=0;base<2;++base) for(unsigned length=0;length<9;++length) {
            geometry_setup(0,style,pattern);
            LapSlot native_slots[40]; ShipListEntry native_order[24]; int16_t native_count;
            LapSlot *backing=native_slots; ShipListEntry *order=native_order; int16_t *count=&native_count;
            memset(backing,pattern?0xa7:0x5b,40*sizeof *backing);
            for(unsigned i=0;i<40;++i) backing[i].pos=style<4?17:positions[(i+style)%7];
            Ship source[3]; memcpy(source,ships,sizeof source);
            for(unsigned i=0;i<20;++i) {
                ships[i]=source[i%3]; ships[i].lap_slot=(int16_t)(i%40)-8;
                ships[i].flags_ec=(ships[i].flags_ec&~0x8000u)|
                    (style%3==1 || (style%3==2 && (i+style)%3==0)?0x8000u:0u);
                ships[i].pos.vx=(int32_t)((uint32_t)ships[i].pos.vx+i*1701u);
                ships[i].pos.vy=(int32_t)((uint32_t)ships[i].pos.vy-i*237u);
                if(style==6) backing[i].pos=(int16_t)i;
                if(style==7) backing[i].pos=(int16_t)(20-i);
            }
            for(unsigned i=0;i<24;++i) {
                unsigned id=style%4==0?i%20:style%4==1?19-i%20:style%4==2?(i*7)%20:(i*11+3)%17;
                order[i]=(ShipListEntry){(int16_t)(0x2173u+i),(int16_t)((int32_t)id-(base?5:0))};
            }
            *count=counts[length];
            Ship before[20]; Section section_before[32]; LapSlot slot_before[40];
            memcpy(before,ships,sizeof before); memcpy(section_before,sections,sizeof section_before); memcpy(slot_before,backing,sizeof slot_before);
            ship_active_order(ships+(base?5:0),backing+8,order,count,gte);
            assert(!memcmp(before,ships,sizeof before) && !memcmp(section_before,sections,sizeof section_before) && !memcmp(slot_before,backing,sizeof slot_before));
            word((int32_t)*count);
            for(unsigned i=0;i<24;++i) { word((int32_t)order[i].lap_position); word((int32_t)order[i].ship_index); }
            capture_gte(); ++active_order_calls;
        }
}
static void reset_flag_cases(void)
{
    _Static_assert(sizeof(RacerResetBlock)==508,"pointer-free reset block");
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned selected=0;selected<3;++selected)
        for(unsigned alias=0;alias<4;++alias) {
            reset(pattern);
            static RacerResetBlock native_blocks[9]; RacerResetBlock *blocks=native_blocks;
#if UINTPTR_MAX>UINT32_MAX
            assert((uintptr_t)blocks>UINT32_MAX);
#endif
            memset(blocks,pattern?0xa7:0x5b,9*sizeof *blocks);
            for(unsigned i=0;i<3;++i) {
                unsigned a=3*i+1, b=3*i+2;
                if(alias==1) b=a;
                if(alias==2) a=(3*i+3)%9;
                if(alias==3) { a=1; b=2; }
                racers[i].engine_trail_bank=&blocks[3*i]; racers[i].wingtip_trail_0=&blocks[a]; racers[i].wingtip_trail_1=&blocks[b];
            }
            Racer before[3]; memcpy(before,racers,sizeof before);
            ship_racer_reset_flags(racers,(int32_t)selected);
            assert(!memcmp(before,racers,sizeof before));
            raw(blocks,9*sizeof *blocks); capture_gte(); ++reset_flag_calls;
        }
}
static void disabled_cases(void)
{
    static const uint16_t counts[]={0,1,2,3,15,20,32};
    static const uint8_t types[]={0,1,2,255};
    static const uint8_t destroyed[]={0,1,2,5,255};
    static const int32_t values[]={INT32_MIN,-1,0,4,5,6,INT32_MAX};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned style=0;style<16;++style)
        for(unsigned length=0;length<7;++length) {
            reset(pattern); memset(racers,pattern?0xa7:0x5b,32*sizeof *racers);
            int32_t native_counters[32]; int32_t *counters=native_counters;
            for(unsigned i=0;i<32;++i) {
                racers[i].control_type=types[(i+style)%4]; racers[i].destroyed=destroyed[(i+style)%5]; counters[i]=values[(i+style)%7];
                if(style==0) racers[i].control_type=255;
                if(style==1) { racers[i].control_type=0; racers[i].destroyed=0; }
                if(style==2 || style==3) { racers[i].control_type=0; racers[i].destroyed=1; counters[i]=style==2?4:5; }
                if(style>=4 && style<=6) {
                    racers[i].control_type=i+1==counts[length]?0:255; racers[i].destroyed=style==6?0:1; counters[i]=style==5?5:4;
                }
                if(style==7) { racers[i].control_type=i==counts[length]/2?0:2; racers[i].destroyed=2; counters[i]=INT32_MIN; }
            }
            Racer before[32]; int32_t counter_before[32]; memcpy(before,racers,sizeof before); memcpy(counter_before,counters,sizeof counter_before);
            word(ship_racers_disabled(counts[length]?racers:NULL,
                counts[length] && style>1?counters:NULL,counts[length]));
            assert(!memcmp(before,racers,sizeof before) && !memcmp(counter_before,counters,sizeof counter_before));
            for(unsigned i=0;i<32;++i) { word(racers[i].control_type); word(racers[i].destroyed); word((uint32_t)counters[i]); }
            capture_gte(); ++disabled_calls;
        }
}
static void triangle_cases(void)
{
    static const int32_t coordinates[]={0,1,-1,63,64,4095,4096,46340,46341,65535,-65536,INT32_MIN,INT32_MAX};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned style=0;style<2048;++style) {
        reset(pattern);
        VECTOR a={coordinates[style%13],coordinates[(style/13)%13],coordinates[(style/169)%13],0x75515117};
        VECTOR b={coordinates[(style+3)%13],coordinates[(style/13+5)%13],coordinates[(style/169+7)%13],(int32_t)0xafa32301u};
        VECTOR c={coordinates[(style+7)%13],coordinates[(style/13+11)%13],coordinates[(style/169+2)%13],0x6c6c6c6c};
        if(style==0) { a=(VECTOR){4096,0,0,0}; b=(VECTOR){-2048,3547,0,1}; c=(VECTOR){-2048,-3547,0,2}; }
        if(style==1) { a=(VECTOR){4096,0,0,0}; b=a; c=a; }
        if(style==2) a=(VECTOR){0,0,0,INT32_MIN};
        if(style==3) { a=(VECTOR){4096,0,0,INT32_MAX}; b=(VECTOR){-4096,0,0,INT32_MIN}; c=a; }
        int32_t sum;
        sum=ship_triangle_angle(a,b,c,gte);
        word((uint32_t)sum); ++triangle_threshold[sum>=30000];
        raw(&a,sizeof a); raw(&b,sizeof b); raw(&c,sizeof c); capture_gte(); ++triangle_calls;
    }
    assert(triangle_threshold[0] && triangle_threshold[1]);
}
static void signed_shift_case(int32_t value,int32_t shift,unsigned pattern)
{
    reset(pattern); word((uint32_t)value); word((uint32_t)shift);
    word((uint32_t)ship_signed_shift(value,shift));
    capture_gte(); ++signed_shift_calls;
}
static void signed_shift_cases(void)
{
    static const int32_t values[]={INT32_MIN,INT32_MIN+1,-65537,-65536,-32769,-32768,-4097,-4096,-65,-64,-63,-1,0,1,63,64,65,4095,4096,32767,65535,INT32_MAX-1,INT32_MAX};
    static const int32_t shifts[]={INT32_MIN,-65,-33,-32,-31,-1,0,1,2,3,4,5,6,7,12,16,30,31,32,33,63,64,INT32_MAX};
    for(unsigned pattern=0;pattern<2;++pattern) {
        for(unsigned v=0;v<sizeof values/sizeof *values;++v)
            for(unsigned s=0;s<sizeof shifts/sizeof *shifts;++s) signed_shift_case(values[v],shifts[s],pattern);
        for(int32_t value=INT16_MIN;value<=INT16_MAX;value+=127) {
            signed_shift_case(value,3,pattern); signed_shift_case(value,6,pattern);
        }
    }
}

static unsigned dot_calls, cross_calls, delta_calls, surface_push_calls, weapon_projection_calls;
static void collision_vector_cases(void)
{
    static const int32_t values[]={INT32_MIN,INT32_MIN+1,-65537,-65536,-32769,-4097,-1,0,1,4095,32767,46341,65535,INT32_MAX};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned style=0;style<1024;++style) {
        reset(pattern);
        VECTOR a={values[style%14],values[(style/14)%14],values[(style/196)%14],0x17381920};
        VECTOR b={values[(style+5)%14],values[(style/14+7)%14],values[(style/196+11)%14],(int32_t)0xaabbccdd};
        if(style==0) a=b=(VECTOR){0,0,0,INT32_MIN};
        if(style==1) { a=(VECTOR){512,0,0,INT32_MAX}; b=(VECTOR){0,512,0,INT32_MIN}; }
        word((uint32_t)ship_vector_dot(a,b));
        raw(&a,sizeof a); raw(&b,sizeof b); capture_gte(); ++dot_calls;
        for(unsigned operation=0;operation<2;++operation) for(unsigned alias=0;alias<3;++alias) {
            VECTOR buffer[3]; VECTOR *work=buffer;
            work[0]=a; work[1]=b; memset(&work[2],pattern?0xa7:0x5b,sizeof *work);
            unsigned target=alias?alias-1:2;
            if(operation==0) ship_vector_cross(&work[target],work[0],work[1]);
            else ship_vector_delta(work[0],work[1],&work[target]);
            raw(work,3*sizeof *work); capture_gte();
            if(operation==0) ++cross_calls; else ++delta_calls;
        }
    }
}
static void surface_push_cases(void)
{
    static const int32_t contacts[]={INT32_MIN,-31,-1,0,1,30,31,32,INT32_MAX};
    static const int32_t speeds[]={INT32_MIN,-1,0,1,128,256,INT32_MAX};
    static const int32_t shifts[]={INT32_MIN,-33,-7,-6,-1,0,5,6,25,26,31,32,INT32_MAX};
    static const int16_t normals[]={INT16_MIN,-4097,-8,-1,0,1,7,8,4096,INT16_MAX};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned contact=0;contact<9;++contact)
        for(unsigned speed=0;speed<7;++speed) for(unsigned shift=0;shift<13;++shift) {
            geometry_setup(2,contact+speed+shift,pattern);
            TrackFace *face=geometry_faces;
            face->normal=(Normal){normals[(speed+shift)%10],normals[(contact+shift+3)%10],normals[(contact+speed+7)%10]};
            Ship before[3]; memcpy(before,ships,sizeof before); TrackFace face_before=*face;
            ship_surface_push(contact>=6?NULL:&ships[2],contact>=6?NULL:face,contacts[contact],speeds[speed],shifts[shift]);
            if(contacts[contact]<=0) before[2].pos=ships[2].pos;
            else if(contacts[contact]<31) before[2].vel=ships[2].vel;
            assert(!memcmp(before,ships,sizeof before) && !memcmp(&face_before,face,sizeof *face));
            word((uint32_t)contacts[contact]); word((uint32_t)speeds[speed]); word((uint32_t)shifts[shift]);
            raw(face,sizeof *face); geometry_capture_ships(); ++surface_push_calls;
        }
}
static void weapon_projection_cases(void)
{
    static const int32_t values[]={INT32_MIN,INT32_MIN+1,-65537,-4097,-65,-1,0,1,63,64,4096,65535,INT32_MAX};
    static const Normal normals[]={{0,4096,0},{4096,0,0},{0,0,-4096},{-2048,2048,2048},
        {0,0,0},{INT16_MIN,INT16_MIN,INT16_MIN},{INT16_MAX,-1,4097}};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned style=0;style<256;++style) for(unsigned alias=0;alias<3;++alias) {
        geometry_setup(0,style,pattern);
        TrackFace *face=&geometry_faces[style%96]; face->point[0]=(uint16_t)(style%128); face->normal=normals[style%7];
        VECTOR buffer[3]; VECTOR *work=buffer;
        work[0]=(VECTOR){values[style%13],values[(style/13)%13],values[(style/169)%13],INT32_MIN};
        work[1]=(VECTOR){values[(style+3)%13],values[(style/13+5)%13],values[(style/169+7)%13],INT32_MAX};
        memset(&work[2],pattern?0xa7:0x5b,sizeof *work); unsigned target=alias?alias-1:2;
        Circuit circuit_before=*geometry_circuit; TrackFace faces_before[96]; TrackPoint points_before[128];
        memcpy(faces_before,geometry_faces,sizeof faces_before); memcpy(points_before,geometry_points,sizeof points_before);
        ship_weapon_plane_projection((int32_t *)&work[target],work[0],geometry_circuit,face,work[1],gte);
        assert(!memcmp(&circuit_before,geometry_circuit,sizeof circuit_before));
        assert(!memcmp(faces_before,geometry_faces,sizeof faces_before) && !memcmp(points_before,geometry_points,sizeof points_before));
        raw(work,3*sizeof *work); raw(geometry_faces,sizeof faces_before); raw(geometry_points,sizeof points_before);
        capture_gte(); ++weapon_projection_calls;
    }
}

static unsigned magnitude_calls, inverse_calls, fold_calls, copy_calls, model_intersection_calls;
static unsigned model_intersection_results[2];
static void collision_scalar_cases(void)
{
    static const int32_t values[]={INT32_MIN,INT32_MIN+1,-65537,-65536,-46341,-4097,-1,0,1,4095,32767,46341,65535,INT32_MAX};
    for(unsigned pattern=0;pattern<2;++pattern) {
        for(unsigned style=0;style<2048;++style) {
            reset(pattern); VECTOR v={values[style%14],values[(style/14)%14],values[(style/196)%14],(int32_t)0xa1234567};
            word((uint32_t)ship_vector_magnitude(v,gte));
            raw(&v,sizeof v); capture_gte(); ++magnitude_calls;
        }
        for(int32_t cosine=-4095;cosine<=4095;++cosine) {
            reset(pattern); word((uint32_t)cosine);
            word((uint32_t)ship_inverse_angle(cosine));
            capture_gte(); ++inverse_calls;
        }
        static const uint32_t prefixes[]={0,0x80000000u,0x7ffff000u,0xfffff000u,0x12345000u};
        for(unsigned prefix=0;prefix<5;++prefix) for(uint32_t low=0;low<4096;++low) {
            reset(pattern); int32_t angle=(int32_t)(prefixes[prefix]|low); word((uint32_t)angle);
            word((uint32_t)ship_angle_fold(angle));
            capture_gte(); ++fold_calls;
        }
        for(unsigned style=0;style<512;++style) for(unsigned alias=0;alias<2;++alias) {
            reset(pattern);
            VECTOR buffer[2]; VECTOR *work=buffer;
            work[0]=(VECTOR){values[style%14],values[(style/14)%14],values[(style/196)%14],(int32_t)0xa1234567};
            memset(&work[1],pattern?0xa7:0x5b,sizeof *work);
            ship_vector_copy(&work[alias],work[0]);
            raw(work,2*sizeof *work); capture_gte(); ++copy_calls;
        }
    }
}
static void model_intersection_cases(void)
{
    static const unsigned kinds[]={1,5,2,6}, strides[]={12,20,24,28}, offsets[]={4,4,16,12};
    static const int16_t counts[]={-2,0,1,2,4};
    static const int32_t positions[]={0,0,32,-32,128,-128,8192,-8192,INT32_MAX,INT32_MIN};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned style=0;style<512;++style) {
        geometry_setup(0,style,pattern);
        ObjectHeader native_models[3]; ObjectHeader *models=native_models;
        TransformObject native_transforms[3]; TransformObject *transforms=native_transforms;
        VariableRecordTableEntry native_vertices[512]; VariableRecordTableEntry *vertices=native_vertices;
        uint8_t native_records[3*96]; uint8_t *records=native_records;
        ObjectHeader *native_table[3]; ObjectHeader **table=native_table;
        memset(models,pattern?0xa7:0x5b,3*sizeof *models);
        memset(transforms,pattern?0xa7:0x5b,3*sizeof *transforms);
        memset(records,pattern?0xa7:0x5b,3*96);
        for(unsigned mesh=0;mesh<2;++mesh) for(unsigned i=0;i<256;++i) {
            int16_t x=(int16_t)((int32_t)i*13-160),y=(int16_t)((int32_t)i*7-128),z=(int16_t)((int32_t)i*19-96);
            if(mesh==0 && i<3) { x=(int16_t[]){-128,128,0}[i];y=(int16_t[]){-128,-128,128}[i];z=0; }
            if(mesh==1 && i<4) { x=(int16_t[]){-64,64,0,0}[i];y=(int16_t[]){-64,-64,64,0}[i];z=(int16_t[]){-64,64,64,-64}[i]; }
            vertices[mesh*256+i]=(i&1)?(VariableRecordTableEntry){z,x,y}:(VariableRecordTableEntry){x,y,z};
        }
        for(unsigned i=0;i<3;++i) {
            transforms[i].parent=NULL; models[i].next=NULL;
            models[i].list.count=counts[(style/4)%5]; models[i].list.vertex_count=255;
            models[i].transform=&transforms[i]; models[i].list.table=vertices+(i&1)*256;
            models[i].list.records=(VariableRecord *)(records+i*96); table[i]=&models[i];
            uint8_t *cursor=records+i*96;
            for(unsigned j=0;j<4;++j) {
                unsigned kind=(j+style/20)%4; cursor[0]=(uint8_t)kinds[kind];
                unsigned index=(style/80)%3==0?0:(j==0?253:0);
                cursor[offsets[kind]]=(uint8_t)index;
                cursor[offsets[kind]+1]=(uint8_t)(index+1);cursor[offsets[kind]+2]=(uint8_t)(index+2);
                cursor+=strides[kind];
            }
        }
        ships[2].grid_slot=0; ships[0].grid_slot=1;
        ships[2].pos=(VECTOR){0,0,0,0x51525354};
        ships[0].pos=(VECTOR){positions[(style/2)%10],0,positions[(style/20)%10],0x61626364};
        for(unsigned i=0;i<3;++i) for(unsigned axis=0;axis<3;++axis)
            ships[i].angle[axis]=style<80?0:angles[(style/80+i+axis)%15];
        if(style%4==1) table[1]=table[0];
        if(style%4==2) models[1].transform=models[0].transform;
        int32_t first=style%4==3?0:2,second=0;
        Ship ships_before[3]; ObjectHeader models_before[3]; VariableRecordTableEntry vertices_before[512]; uint8_t records_before[3*96];
        memcpy(ships_before,ships,sizeof ships_before);memcpy(models_before,models,sizeof models_before);
        memcpy(vertices_before,vertices,sizeof vertices_before);memcpy(records_before,records,sizeof records_before);
        int32_t result;
        Gte other;memset(&other,0x99,sizeof other);Gte other_before=other;
        ship_psyz_gte_bind(&other);
        result=ship_models_intersect(first,second,ships,table,gte);
        assert(ship_psyz_gte_bind(gte)==&other && !memcmp(&other_before,&other,sizeof other));
        assert(result==0 || result==1); ++model_intersection_results[result]; word((uint32_t)result);
        assert(!memcmp(ships_before,ships,sizeof ships_before) && !memcmp(models_before,models,sizeof models_before));
        assert(!memcmp(vertices_before,vertices,sizeof vertices_before) && !memcmp(records_before,records,sizeof records_before));
        for(unsigned i=0;i<3;++i) {
            raw(&transforms[i],0x44);assert(transforms[i].parent==NULL);word(0);
            word((uint32_t)transforms[i].unknown_48);word((uint32_t)transforms[i].unknown_4c);
        }
        raw(vertices,sizeof vertices_before);raw(records,sizeof records_before);geometry_capture_ships();++model_intersection_calls;
    }
    assert(model_intersection_results[0] && model_intersection_results[1]);
}

static unsigned abs_calls, offset_peek_calls, face_offset_calls, edge_calls, wander_calls;
static unsigned avoidance_calls, avoidance_paths[3], forward_neighbor_calls, active_neighbor_calls, boost_calls;
static unsigned neighbor_found[2], wander_updates;
static int32_t *wander;
static const int32_t random_pairs[][2]={{0x12345678,16},{0x12345678,33},{-5,141},{0x7ffffff0,152},{INT32_MIN,153},{0x12345678,0}};
static void scalar_ai_cases(void)
{
    static const int32_t values[]={0,1,-1,2,-2,19,-19,20,-20,21,-21,32767,-32768,65535,-65536,INT32_MAX,INT32_MIN,INT32_MIN+1,0x55555555,(int32_t)0xaaaaaaaau};
    reset(0);
    for(unsigned i=0;i<sizeof values/sizeof *values;++i) {
        word((uint32_t)ship_abs(values[i]));
        capture_gte(); ++abs_calls;
    }
    for(unsigned i=0;i<64;++i) for(unsigned a=0;a<sizeof values/sizeof *values;++a) {
        int32_t b=(int32_t)(i*0x24924925u+((uint32_t)i<<16));
        word((uint32_t)ship_random_offset_peek(values[a],b)); word((uint32_t)values[a]); word((uint32_t)b);
        capture_gte(); ++offset_peek_calls;
    }
}
static void avoidance_state(unsigned variant,unsigned pattern)
{
    static int32_t native_wander[20]; wander=native_wander;
    static const int32_t seeds[]={300,-7,INT32_MIN,INT32_MAX,0,1,-1,255,-256};
    for(unsigned i=0;i<20;++i) wander[i]=seeds[(i+variant+pattern)%9];
}
static ShipAvoidance avoidance_context(unsigned variant)
{
    return (ShipAvoidance){geometry_circuit,racers,wander,random_pairs[variant%6][0],random_pairs[variant%6][1]};
}
static void avoidance_capture(void)
{
    raw(params,16*sizeof *params);
    for(unsigned i=0;i<20;++i) word((uint32_t)wander[i]);
    geometry_capture_ships();
}
static void avoidance_call(int16_t index,int16_t rival,unsigned variant)
{
    Circuit circuit_before=*geometry_circuit; TrackFace faces_before[96]; TrackPoint points_before[128]; Section section_before[32];
    memcpy(faces_before,geometry_faces,sizeof faces_before); memcpy(points_before,geometry_points,sizeof points_before);
    memcpy(section_before,sections,sizeof section_before);
    Racer racers_before[3]; memcpy(racers_before,racers,sizeof racers_before);
    ShipAvoidance context=avoidance_context(variant);
    ship_avoidance_steer(params,&context,ships,index,rival);
    assert(!memcmp(&circuit_before,geometry_circuit,sizeof circuit_before) && !memcmp(faces_before,geometry_faces,sizeof faces_before) &&
           !memcmp(points_before,geometry_points,sizeof points_before) && !memcmp(section_before,sections,sizeof section_before) &&
           !memcmp(racers_before,racers,sizeof racers_before));
    avoidance_capture(); ++avoidance_calls;
}
static void avoidance_cases(void)
{
    static const int16_t pairs[][2]={{0,1},{1,2},{2,0},{1,1}};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned style=0;style<24;++style) for(unsigned source=0;source<3;++source) {
        geometry_setup(source,style,pattern);
        for(unsigned i=0;i<3;++i) {
            int16_t lateral, longitudinal;
            memset(params,pattern?0xa7:0x5b,16*sizeof *params);
            ship_face_offsets(geometry_circuit,ships,(int16_t)i,(int16_t *)(void *)params,(int16_t *)(void *)((uint8_t *)params+6));
            memcpy(&lateral,params,2); memcpy(&longitudinal,(uint8_t *)params+6,2);
            word((uint32_t)(int32_t)lateral); word((uint32_t)(int32_t)longitudinal);
            raw(params,16*sizeof *params); geometry_capture_ships(); ++face_offset_calls;
        }
        for(unsigned face=source;face<96;face+=7) for(unsigned reverse=0;reverse<2;++reverse) {
            memset(params,pattern?0xa7:0x5b,16*sizeof *params);
            (reverse?ship_face_edge_reverse:ship_face_edge_forward)(params,geometry_circuit,&geometry_faces[face]);
            raw(params,16*sizeof *params); capture_gte(); ++edge_calls;
        }
        for(unsigned i=0;i<3;++i) for(unsigned variant=0;variant<6;++variant) {
            avoidance_state(variant+style,pattern); memset(params,pattern?0xa7:0x5b,16*sizeof *params);
            racers[i].control_type=(uint8_t)(variant%3==2?0:1+variant);
            unsigned face=(i*29+style*5+variant)%96;
            Racer racers_before[3]; memcpy(racers_before,racers,sizeof racers_before);
            const int32_t wander_before=wander[i];
            ShipAvoidance context=avoidance_context(variant+style);
            ship_wander_edge(params,&context,&geometry_faces[face],(int32_t)i);
            assert(!memcmp(racers_before,racers,sizeof racers_before));
            wander_updates+=wander[i]!=wander_before;
            avoidance_capture(); ++wander_calls;
        }
        for(unsigned pair=0;pair<4;++pair) {
            unsigned variant=(style+source+pair)%6;
            avoidance_state(variant,pattern); memset(params,pattern?0xa7:0x5b,16*sizeof *params);
            avoidance_call(pairs[pair][0],pairs[pair][1],variant);
        }
    }
    /* Axis-aligned section faces: edge (-8192,0,0), limit 512, and a ship x
     * offset of -8L gives lateral L, driving both clamps, the 20-unit window
     * and every clearance/order outcome. */
    static const int16_t laterals[]={-600,-513,-512,-511,-40,-21,-20,-19,-1,0,1,19,20,21,40,511,512,513,600};
    static const struct { int32_t wander; unsigned random; uint8_t type; } variants[]={
        {300,0,1},{-7,1,1},{INT32_MIN,0,0},{INT32_MAX,5,1}};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned v=0;v<4;++v)
        for(unsigned self=0;self<19;++self) for(unsigned rival=0;rival<19;++rival) {
            geometry_setup(0,9,pattern);
            avoidance_state(variants[v].random,pattern); wander[0]=variants[v].wander;
            racers[0].control_type=variants[v].type;
            const int16_t lateral[2]={laterals[self],laterals[rival]};
            for(unsigned i=0;i<2;++i) {
                const Section *section=&sections[(i+3)%32];
                ships[i].pos.vx=(int32_t)((uint32_t)section->pos[0]-8u*(uint32_t)(int32_t)lateral[i]);
                ships[i].pos.vy=section->pos[1]; ships[i].pos.vz=section->pos[2];
            }
            memset(params,pattern?0xa7:0x5b,16*sizeof *params);
            avoidance_call(0,1,variants[v].random);
            int32_t clamped[2];
            for(unsigned i=0;i<2;++i) clamped[i]=lateral[i]>512?512:lateral[i]<-512?-512:lateral[i];
            int32_t difference=clamped[1]-clamped[0];
            ++avoidance_paths[(difference<0?-difference:difference)>=20?0:params[0]<0?1:2];
        }
    assert(avoidance_paths[0] && avoidance_paths[1] && avoidance_paths[2] && wander_updates);
}
static void neighbor_order_cases(void)
{
    for(unsigned pattern=0;pattern<2;++pattern) for(int16_t count=-1;count<=20;++count)
        for(unsigned style=0;style<8;++style) for(unsigned flags=0;flags<9;++flags) {
            reset(pattern); memset(ships,pattern?0xa7:0x5b,20*sizeof *ships);
            ShipListEntry native_order[20]; ShipListEntry *order=native_order;
            const int16_t span=count>0?count:1;
            int32_t self=style<4?(int32_t)(style%span):(int32_t)span;
            for(unsigned i=0;i<20;++i) {
                order[i]=(ShipListEntry){(int16_t)(0x7ff0u+i),(int16_t)(i%span)};
                ships[i].flags_ec=0xa5000011u;
                const unsigned start=(unsigned)(self<span?self:span);
                if(flags==1 || (flags==2 && i!=0) ||
                   (flags==3 && i!=(unsigned)((span-15%span)%span)) ||
                   (flags==4 && i!=(unsigned)((span-16%span)%span)) ||
                   (flags==7 && i!=(start+15)%span) || (flags==8 && i!=(start+16)%span))
                    ships[i].flags_ec|=0x8000;
                if((flags==5 && i!=(unsigned)((span-15%span)%span)) || (flags==6 && i%2))
                    ships[i].flags_ec|=0x10000;
                if(flags==6 && i%3==0) ships[i].flags_ec|=0x8000;
            }
            if(style&1) self=(int32_t)((uint32_t)self+0x12340000u);
            if(style==7) self=-65537;
            Ship before[20]; ShipListEntry order_before[20];
            memcpy(before,ships,sizeof before); memcpy(order_before,order,sizeof order_before);
            for(unsigned entry=0;entry<2;++entry) {
                if(entry && count<1) continue;
                int32_t result;
                result=entry?ship_neighbor_active(ships,order,count,self):ship_neighbor_forward(ships,order,count,self);
                word((uint32_t)result); ++neighbor_found[result>=0];
                assert(!memcmp(before,ships,sizeof before) && !memcmp(order_before,order,sizeof order_before));
                capture_gte(); ++*(entry?&active_neighbor_calls:&forward_neighbor_calls);
            }
        }
    /* Missing self at count 32767: the signed16 position wraps negative and
     * stays below count, so the row cursor continues past count. */
    enum { WRAP_ROWS=32783 };
    reset(0); memset(ships,0x5b,20*sizeof *ships);
    static ShipListEntry order[WRAP_ROWS];
    for(unsigned i=0;i<WRAP_ROWS;++i) order[i]=(ShipListEntry){(int16_t)i,(int16_t)(i%20)};
    for(unsigned excluded=0;excluded<2;++excluded) {
        for(unsigned i=0;i<20;++i) ships[i].flags_ec=i==2 && !excluded?0:0x8000;
        int32_t result;
        result=ship_neighbor_forward(ships,order,32767,-2);
        assert(result==(excluded?-1:2)); word((uint32_t)result); capture_gte(); ++forward_neighbor_calls;
    }
    assert(neighbor_found[0] && neighbor_found[1]);
}
static void boost_cases(void)
{
    static const int16_t charges[]={INT16_MIN,-1,0,1,100,3640,3641,INT16_MAX};
    static const uint16_t caps[]={0,1,3,4,100,0x7fff,0x8000,0xffff};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned i=0;i<3;++i)
        for(unsigned c=0;c<8;++c) for(unsigned k=0;k<8;++k) {
            geometry_setup(i,9,pattern);
            ships[i].update_displacement=charges[c]; ships[i].speed_cap=caps[k];
            ships[i].speed=0x5a5a; ships[i].boost=-3; ships[i].yaw_bias=77;
            ship_boost_speed(ships,(int32_t)i);
            geometry_capture_ships(); ++boost_calls;
        }
}

static unsigned random_next_calls, pickup_calls, pickup_reservations, airbrake_calls, countdown_calls;
static unsigned vector_zero_calls, ai_setup_calls, hover_calls, hover_installs, light_calls;
static void hover_next(void) {}
/* Every scalar ship byte; section/last_section as indices into sections. */
static void control_capture_ship(const Ship *ship)
{
    raw(ship,offsetof(Ship,handler));
    const uintptr_t base=(uintptr_t)sections;
    const uintptr_t links[2]={(uintptr_t)ship->section,(uintptr_t)ship->last_section};
    for(unsigned i=0;i<2;++i) {
        assert(links[i]>=base && links[i]<base+32*sizeof *sections && !((links[i]-base)%sizeof *sections));
        word((uint32_t)((links[i]-base)/sizeof *sections));
    }
    raw(&ship->flags,sizeof *ship-offsetof(Ship,flags));
}
static const int32_t control_words[]={0,1,-1,2,-2,0x14b,0x14c,0x14d,0x26,-0x26,0x1000,0x2001,INT32_MAX,INT32_MIN,INT32_MIN+1,0x55555555,(int32_t)0xaaaaaaaau,-300000};
static void control_reset(unsigned pattern)
{
    reset(pattern);
    for(unsigned i=0;i<3;++i)
        ships[i].last_section=&sections[7+i*5];
}
static void control_cases(void)
{
    enum { WORDS=sizeof control_words/sizeof *control_words };
    control_reset(0);
    for(unsigned i=0;i<WORDS;++i) for(unsigned k=0;k<16;++k) {
        int32_t state=(int32_t)((uint32_t)control_words[i]^(k*0x9e3779b9u));
        if(!k) state=control_words[i];
        int32_t result;
        result=ship_random_next(&state);
        word((uint32_t)result); word((uint32_t)state); capture_gte(); ++random_next_calls;
    }
    static const uint8_t previous[]={0,1,2,4,5,7,8,11,13,99};
    static const uint8_t reservations[]={0,1,255};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned p=0;p<10;++p) for(unsigned r=0;r<3;++r)
        for(unsigned flags=0;flags<4;++flags) for(unsigned seed=0;seed<WORDS;++seed) {
            int32_t state=control_words[seed];
            /* Zero is a fixed point: retail never leaves 5 when it equals the
             * previous pickup, so only terminating zero-state inputs run. */
            if(!state && !(r==0 && !(flags&2) && (previous[p]==4 || previous[p]==0))) continue;
            control_reset(pattern); const unsigned index=(p+seed)%3;
            ships[index].last_rolled_pickup=previous[p];
            uint8_t reserved=reservations[r]; const uint8_t before=reserved;
            const ShipPickupDraw draw={&state,&reserved,(uint8_t)(flags&1),(flags&2)?0x10000:0};
            ship_pickup_draw(ships,(int32_t)index,&draw);
            pickup_reservations+=reserved!=before;
            word((uint32_t)state); word(reserved);
            for(unsigned i=0;i<3;++i) control_capture_ship(&ships[i]);
            capture_gte(); ++pickup_calls;
        }
    assert(pickup_reservations);
    static const int16_t brakes[]={INT16_MIN,-0x7fda,-0x26,-1,0,1,0x25,0x26,0xda,0xdb,0x100,0x101,INT16_MAX};
    static const uint32_t buttons[]={0,0x400,0x800,0xc00,0xffffffffu,0xfffff3ffu};
    for(unsigned a=0;a<13;++a) for(unsigned b=0;b<13;++b) for(unsigned k=0;k<6;++k) {
        control_reset((a+b+k)&1); const unsigned index=(a+k)%3;
        ships[index].left_airbrake=brakes[a]; ships[index].right_airbrake=brakes[b]; params[0]=(int32_t)buttons[k];
        ship_airbrakes(&ships[index],(const volatile uint32_t *)params);
        for(unsigned i=0;i<3;++i) control_capture_ship(&ships[i]);
        raw(params,16*sizeof *params); capture_gte(); ++airbrake_calls;
    }
    static const int32_t timers[]={0x14c,0x14b,0x14d,2,1,0,-1,INT32_MIN,INT32_MAX};
    static const int32_t speeds[]={0,1,2,-1,INT32_MIN,INT32_MAX};
    static const int32_t countdowns[]={0,5,0x14c,INT32_MIN};
    for(unsigned t=0;t<9;++t) for(unsigned s=0;s<6;++s) for(unsigned mode=0;mode<4;++mode) for(unsigned c=0;c<4;++c) {
        control_reset((t+s+mode+c)&1); const unsigned index=(t+c)%3;
        ships[index].timer=timers[t];
        racers[index].control_type=(uint8_t)(mode&1); racers[index].participant_enabled=(uint8_t)(mode>>1);
        int32_t countdown=countdowns[c];
        Racer racers_before[3]; memcpy(racers_before,racers,sizeof racers_before);
        ship_start_countdown(&ships[index],racers,speeds[s],&countdown);
        assert(!memcmp(racers_before,racers,sizeof racers_before));
        word((uint32_t)countdown);
        for(unsigned i=0;i<3;++i) control_capture_ship(&ships[i]);
        capture_gte(); ++countdown_calls;
    }
    for(unsigned pattern=0;pattern<2;++pattern) {
        control_reset(pattern);
        ship_vector_zero(params+1);
        raw(params,16*sizeof *params); capture_gte(); ++vector_zero_calls;
        Ship before[3]; memcpy(before,ships,sizeof before);
        ship_ai_setup();
        assert(!memcmp(before,ships,sizeof before));
        raw(params,16*sizeof *params); capture_gte(); ++ai_setup_calls;
    }
    static const int32_t hover_timers[]={0x14c,0x14d,0x14b,2,1,0,-1,-2,INT32_MIN,INT32_MAX,0x1000,0x2001,-0x2001};
    static const int32_t hover_speeds[]={1,2,0,-1,INT32_MIN,0x14c};
    static const int32_t heights[]={0,-300000,INT32_MAX,INT32_MIN};
    for(unsigned t=0;t<13;++t) for(unsigned s=0;s<6;++s) for(unsigned h=0;h<4;++h) for(unsigned slot=0;slot<4;++slot) {
        control_reset((t+s+h)&1); const unsigned index=slot<3?slot:19;
        if(index==19) memcpy(&ships[19],&ships[slot%3],sizeof *ships);
        ships[index].timer=hover_timers[t]; ships[index].pos.vy=heights[h]; ships[index].phase0=heights[(h+1)%4];
        int32_t native_wander[20]; int32_t *wander=native_wander;
        ships[index].handler=ship_ai_setup;
        for(unsigned i=0;i<20;++i) wander[i]=control_words[(i+t+h)%WORDS];
        ship_ai_hover(ships,(int32_t)index,wander,hover_speeds[s],hover_next);
        assert(ships[index].handler==ship_ai_setup || ships[index].handler==hover_next);
        const unsigned installed=ships[index].handler==hover_next;
        word(installed); hover_installs+=installed;
        for(unsigned i=0;i<20;++i) word((uint32_t)wander[i]);
        control_capture_ship(&ships[index]); capture_gte(); ++hover_calls;
    }
    assert(hover_installs && hover_installs<hover_calls);
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned entry=0;entry<3;++entry) {
        control_reset(pattern);
        (entry==0?ship_light_back_color:entry==1?ship_light_color_identity:ship_light_matrix_identity)();
        capture_gte(); ++light_calls;
    }
}

enum { CIRCUIT_POINTS=40, CIRCUIT_FACES=40 };
static unsigned next_calls, mirror_point_calls, mirror_face_calls, clear_calls, alternate_calls;
static unsigned class_calls, track_calls, primary_calls, secondary_calls, configure_calls, configure_changes;
static Circuit *circuit;
static TrackPoint *circuit_points;
static TrackFace *circuit_faces;
static void circuit_reset(unsigned pattern,int32_t points,int32_t faces,int32_t count)
{
    control_reset(pattern);
    if(!circuit) {
        circuit=malloc(sizeof *circuit); circuit_points=malloc(CIRCUIT_POINTS*sizeof *circuit_points);
        circuit_faces=malloc(CIRCUIT_FACES*sizeof *circuit_faces); assert(circuit && circuit_points && circuit_faces);
    }
    memset(circuit,pattern?0xa7:0x5b,sizeof *circuit);
    circuit->points=circuit_points; circuit->faces=circuit_faces; circuit->sections=sections;
    circuit->point_count=points; circuit->face_count=faces; circuit->section_count=count;
    for(unsigned i=0;i<CIRCUIT_POINTS;++i)
        circuit_points[i]=(TrackPoint){control_words[(i+pattern)%18],(int32_t)(0x7fffff00u-i*977u),(int32_t)(i*0x10101u)};
    for(unsigned i=0;i<CIRCUIT_FACES;++i) {
        memset(&circuit_faces[i],pattern?0xa7:0x5b,sizeof *circuit_faces);
        for(unsigned k=0;k<4;++k) circuit_faces[i].point[k]=(int16_t)(i*4+k-(pattern?80:0));
        static const int16_t normals[]={0,1,-1,INT16_MIN,INT16_MAX,4096};
        circuit_faces[i].normal.vx=normals[i%6]; circuit_faces[i].normal.vy=(int16_t)(i*37); circuit_faces[i].normal.vz=(int16_t)-i;
    }
    for(unsigned i=0;i<32;++i) sections[i].wave_mark=(int8_t)(i*9+1);
}
static void capture_circuit(void)
{
    assert(circuit->points==circuit_points && circuit->faces==circuit_faces && circuit->sections==sections);
    word((uint32_t)circuit->point_count); word((uint32_t)circuit->face_count); word((uint32_t)circuit->section_count);
    for(unsigned i=0;i<CIRCUIT_POINTS;++i) { word((uint32_t)circuit_points[i].vx); word((uint32_t)circuit_points[i].vy); word((uint32_t)circuit_points[i].vz); }
    raw(circuit_faces,CIRCUIT_FACES*sizeof *circuit_faces);
    for(unsigned i=0;i<32;++i) raw(&sections[i].wave_mark,1);
    capture_gte();
}
static void selection_cases(void)
{
    static const int32_t counts[]={INT32_MIN,-1,0,1,2,16,31,32,33,40};
    /* Retail compares 32-bit guest addresses: |count| above 2^24 wraps them. */
    static const int32_t next_counts[]={-(1<<24),-1,0,1,2,16,31,32,33,1<<24};
    for(unsigned c=0;c<10;++c) for(unsigned s=0;s<32;++s) {
        circuit_reset((c+s)&1,0,0,next_counts[c]);
        uintptr_t next;
        next=(uintptr_t)ship_section_next(circuit,&sections[s])-(uintptr_t)sections;
        assert(!(next%sizeof *sections) && next<=32*sizeof *sections);
        word((uint32_t)(next/sizeof *sections)); capture_circuit(); ++next_calls;
    }
    for(unsigned c=0;c<10;++c) for(unsigned pattern=0;pattern<2;++pattern) {
        circuit_reset(pattern,counts[c],counts[(c+3)%10],counts[(c+5)%10]);
        ship_circuit_mirror_points(circuit);
        capture_circuit(); ++mirror_point_calls;
        circuit_reset(pattern,counts[(c+3)%10],counts[c],counts[(c+5)%10]);
        ship_circuit_mirror_faces(circuit);
        capture_circuit(); ++mirror_face_calls;
        circuit_reset(pattern,counts[(c+5)%10],counts[(c+3)%10],c==8||c==9?32:counts[c]);
        Section before[32]; memcpy(before,sections,sizeof before);
        ship_circuit_clear_marks(circuit);
        for(unsigned i=0;i<32;++i) before[i].wave_mark=sections[i].wave_mark;
        assert(!memcmp(before,sections,sizeof before));
        capture_circuit(); ++clear_calls;
    }
    control_reset(0);
    for(int32_t id=-40;id<=40;++id) for(unsigned wide=0;wide<2;++wide) {
        const int32_t value=wide?(id<0?INT32_MIN-id-1:INT32_MAX-id):id;
        uint32_t result;
        result=ship_track_alternate(value);
        word(result); capture_gte(); ++alternate_calls;
        params[0]=0x13579bdf;
        result=(uint32_t)ship_challenge_class(value,params);
        word(result); word((uint32_t)params[0]); capture_gte(); ++class_calls;
    }
    static const int32_t classes[]={INT32_MIN,-1,0,1,2,3,INT32_MAX};
    static const int32_t wide_indices[]={INT32_MIN,-9,-1,8,100,INT32_MAX};
    for(unsigned k=0;k<7;++k) for(unsigned i=0;i<14;++i) {
        /* Class 1 reads retail's local eight-byte copy: only 0..7 are backed. */
        if(classes[k]==1 && i>=8) continue;
        const int32_t index=i<8?(int32_t)i:wide_indices[i-8];
        uint32_t result;
        result=(uint32_t)ship_challenge_track(index,classes[k]);
        word(result); capture_gte(); ++track_calls;
    }
    static const uint8_t modes[]={0,1,2,3,255};
    static const int16_t flags[]={0,1,-1,INT16_MIN,INT16_MAX};
    static const int32_t gates[]={0,1,-1,INT32_MIN};
    for(unsigned m=0;m<5;++m) for(unsigned f=0;f<5;++f) for(unsigned g=0;g<4;++g) {
        uint32_t primary,secondary;
        primary=(uint32_t)ship_racer_primary(modes[m],flags[f]);
        secondary=(uint32_t)ship_racer_secondary(gates[g],flags[f],modes[m]);
        word(primary); ++primary_calls; word(secondary); ++secondary_calls; capture_gte();
    }
    static const int32_t keys[]={0,1,-1,2,INT32_MIN,INT32_MAX};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned k=0;k<6;++k) for(unsigned e=0;e<6;++e) for(unsigned index=0;index<3;++index) {
        control_reset(pattern);
        ShipRacerFeedback *feedback=&racers[index].feedback;
        *feedback=(ShipRacerFeedback){keys[e],control_words[k],control_words[k+1],control_words[k+2],control_words[k+3],control_words[k+4]};
        const ShipRacerFeedback before=*feedback;
        Racer others[3]; memcpy(others,racers,sizeof others);
        ship_racer_feedback_configure(feedback,keys[k]);
        configure_changes+=memcmp(&before,feedback,sizeof before)!=0;
        others[index].feedback=*feedback; assert(!memcmp(others,racers,sizeof others));
        word((uint32_t)feedback->enabled); word((uint32_t)feedback->request_value); word((uint32_t)feedback->request_priority);
        word((uint32_t)feedback->effect_value); word((uint32_t)feedback->effect_priority); word((uint32_t)feedback->effect_payload);
        capture_gte(); ++configure_calls;
    }
    assert(configure_changes && configure_changes<configure_calls);
}

static unsigned scalar_raise_calls, scalar_lower_calls, scalar_edge_calls, scalar_mark_calls, scalar_idle_calls, scalar_idle_hits, scalar_clear_pressed_calls;
static unsigned scalar_signed_calls, scalar_bird_calls, scalar_wide_calls, scalar_symbol_calls, scalar_number_calls, scalar_location_calls;
static unsigned scalar_size_calls, scalar_swap_calls, scalar_reverse4_calls, scalar_copy_calls, scalar_translation_calls, scalar_code_calls;
static _Alignas(8) uint8_t scratch_bytes[0x1000];
static uint8_t *scratch(uint32_t offset,size_t size) { assert(offset+size<=sizeof scratch_bytes); return scratch_bytes+offset; }
static void section_shape(unsigned pattern)
{
    circuit_reset(pattern,CIRCUIT_POINTS,CIRCUIT_FACES,32);
    for(unsigned i=0;i<CIRCUIT_FACES;++i) {
        /* Flagged faces 2,7,..,37: every search start 0..37 ends at most at 37,
         * so face[1] stays backed. */
        circuit_faces[i].flags=(uint8_t)(i%5==2?(pattern?0xff:1):(pattern?0xfe:0));
        for(unsigned k=0;k<4;++k) circuit_faces[i].point[k]=(int16_t)((i*7+k*13+pattern)%CIRCUIT_POINTS);
    }
    for(unsigned s=0;s<32;++s) { sections[s].face=(int16_t)((s*5+pattern)%38); sections[s].wave_mark=(int8_t)(s%12)-2; }
}
/* Retail racer rows 27+ overlap DAT_801973cc and later globals. */
enum { SCALAR_RACERS=24 };
static void racer_scalars_reset(unsigned pattern)
{
    control_reset(pattern);
    for(unsigned i=0;i<SCALAR_RACERS;++i) {
        Racer *r=&racers[i];
        r->local_view_slot=(uint8_t)(i%3?i:0); r->visibility_override=0x77777777u^i;
        r->flags_0c=(uint32_t)control_words[(i+pattern)%18]; r->pressed_control_flags=0x13572468u+i;
        r->previous_control_flags=(uint32_t)control_words[(i*5+3)%18]; r->recording_suppressed_actions=(uint32_t)control_words[(i*7+pattern)%18]^0x5a5a5a5au;
        r->held_pad_buttons=(uint16_t)(i*0x1111u^(pattern?0xffffu:0)); r->previous_pad_buttons=(uint16_t)(i*0x0f0fu+pattern*0x8001u);
        r->pressed_pad_buttons=(uint16_t)(0xbeefu+i);
    }
    for(unsigned i=0;i<20;++i) ships[i].flags_ec=(uint32_t)control_words[(i*3+pattern)%18]^(i%2?0x8000u:0);
}
static Racer racer_before[SCALAR_RACERS];
static void capture_racer_scalars(void)
{
    for(unsigned i=0;i<SCALAR_RACERS;++i) {
        Racer *r=&racers[i], *b=&racer_before[i];
        word(r->visibility_override); word(r->flags_0c); word(r->pressed_control_flags); word(r->previous_control_flags); word(r->recording_suppressed_actions);
        word(r->held_pad_buttons); word(r->previous_pad_buttons); word(r->pressed_pad_buttons);
        b->visibility_override=r->visibility_override; b->pressed_control_flags=r->pressed_control_flags; b->recording_suppressed_actions=r->recording_suppressed_actions; b->pressed_pad_buttons=r->pressed_pad_buttons;
    }
    assert(!memcmp(racer_before,racers,sizeof racer_before));
    capture_gte();
}
static void capture_svectors(const SVECTOR *v)
{
    for(unsigned i=0;i<8;++i) { word((uint16_t)v[i].vx); word((uint16_t)v[i].vy); word((uint16_t)v[i].vz); word((uint16_t)v[i].pad); }
}
static void scalar_cases(void)
{
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned lower=0;lower<2;++lower) for(unsigned s=0;s<=32;++s) {
        section_shape(pattern);
        if(lower) ship_section_lower(circuit,s<32?&sections[s]:NULL);
        else ship_section_raise(circuit,s<32?&sections[s]:NULL);
        capture_circuit(); ++*(lower?&scalar_lower_calls:&scalar_raise_calls);
    }
    static const uint16_t counts[]={0,1,3,8,20};
    static const uint8_t pendings[]={0,1,0xff};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned c=0;c<5;++c) for(unsigned p=0;p<3;++p) {
        racer_scalars_reset(pattern); memcpy(racer_before,racers,sizeof racer_before);
        uint8_t pending=pendings[p]; int8_t latched=0x5a;
        ship_racer_input_edges(racers,counts[c],&pending,&latched);
        word(pending); word((uint32_t)latched); capture_racer_scalars(); ++scalar_edge_calls;
    }
    static const int32_t modes[]={0,2,3,-2};
    static const int32_t forces[]={0,1,2,-1};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned c=0;c<5;++c) for(unsigned m=0;m<4;++m) for(unsigned f=0;f<4;++f) {
        racer_scalars_reset(pattern); memcpy(racer_before,racers,sizeof racer_before);
        ship_racer_mark_active(racers,ships,counts[c],modes[m],forces[f]);
        capture_racer_scalars(); ++scalar_mark_calls;
    }
    static const uint16_t speeds[]={0,1,0x7fff,0xffff};
    static const uint16_t timers[]={0,0x7ff0,0xfff0,0x8000};
    static const int32_t limits[]={-1,0,100,0x7fff,INT32_MIN};
    for(unsigned gate=0;gate<2;++gate) for(unsigned pair=0;pair<2;++pair) for(unsigned held=0;held<4;++held)
    for(unsigned sp=0;sp<4;++sp) for(unsigned t=0;t<4;++t) for(unsigned l=0;l<5;++l) {
        racer_scalars_reset(pair); memcpy(racer_before,racers,sizeof racer_before);
        const unsigned primary=pair?2:0, secondary=pair?1:2;
        racers[primary].held_pad_buttons=(uint16_t)(held&1?0x8000u>>pair:0); racers[secondary].held_pad_buttons=(uint16_t)(held&2?1u<<pair:0);
        racer_before[primary].held_pad_buttons=racers[primary].held_pad_buttons; racer_before[secondary].held_pad_buttons=racers[secondary].held_pad_buttons;
        uint16_t timer=timers[t]; uint32_t result;
        result=ship_racer_idle_elapsed(&racers[primary],gate?&racers[secondary]:NULL,speeds[sp],&timer,limits[l]);
        word(result); word(timer); scalar_idle_hits+=result!=0; capture_racer_scalars(); ++scalar_idle_calls;
    }
    static const uint16_t clear_counts[]={0,1,3,8,20,24};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned c=0;c<6;++c) {
        racer_scalars_reset(pattern); memcpy(racer_before,racers,sizeof racer_before);
        ship_racer_clear_pressed(racers,clear_counts[c]);
        capture_racer_scalars(); ++scalar_clear_pressed_calls;
    }
    control_reset(0);
    static const uint32_t seeds[]={0,1,0xffffffffu,0x12345678u,0x80000000u,0x7fffu,0xdeadbeefu,0x00010000u};
    for(unsigned s=0;s<8;++s) {
        uint32_t state=seeds[s];
        for(unsigned k=0;k<24;++k) {
            uint32_t result;
            result=(uint32_t)ship_random_signed(&state);
            word(result); word(state); capture_gte(); ++scalar_signed_calls;
        }
        for(unsigned k=0;k<8;++k) {
            const int32_t value=(int32_t)(seeds[(s+k)%8]^k*0x01010101u);
            /* Retail stores the value word; natively it is the model, so
             * each value stands for its own model object. */
            ShipBirdRecord record; ObjectHeader model; memset(&record,(int)(0xa5u^k),sizeof record);
            if(k&1) ship_bird_record_reset_disabled(&record,&model,&state); else ship_bird_record_reset(&record,&model,&state);
            assert(record.model==&model); word((uint32_t)value); word(record.mode); word((uint8_t)record.untouched);
            word((uint16_t)record.seed); word((uint16_t)record.a); word((uint16_t)record.b); word((uint16_t)record.c);
            word(record.tail);
            word(state); capture_gte(); ++scalar_bird_calls;
        }
    }
    static const int32_t part_a[]={0,1,-1,INT32_MIN,INT32_MAX,0x55555555,(int32_t)0xaaaaaaaau,-3841};
    for(unsigned i=0;i<32;++i) for(unsigned a=0;a<8;++a) {
        const int32_t b=(int32_t)(i*0x24924925u+((uint32_t)i<<16));
        word((uint32_t)ship_random_wide_peek(part_a[a],b)); word((uint32_t)part_a[a]); word((uint32_t)b);
        capture_gte(); ++scalar_wide_calls;
    }
    static const char *texts[]={"<>~#abc","","no symbols","<<##~~>>","#<\x01>~","\x80\xff<\x7f#","x>y~z<w#v"};
    for(unsigned i=0;i<7;++i) {
        uint8_t *text=scratch(0,64); memset(text,0xee,64); memcpy(text,texts[i],strlen(texts[i])+1);
        ship_text_map_symbols(text);
        raw(scratch(0,64),64); capture_gte(); ++scalar_symbol_calls;
    }
    static const char *numbers[]={"123","abc00042x","0000000","x9","1234567","  -56","007","0","99999","100000",
                                  "\xff\x80/:5","00000","000001","42","##0x1f"};
    for(unsigned i=0;i<15;++i) {
        uint8_t *text=scratch(0,64); memset(text,0xee,64); memcpy(text,numbers[i],strlen(numbers[i])+1);
        uint32_t result;
        result=(uint32_t)ship_text_parse_number(text);
        word(result); raw(scratch(0,64),64); capture_gte(); ++scalar_number_calls;
    }
    static const uint32_t frames[]={0,1,74,75,749,750,4499,4500,44999,45000,449999,450000,123456,0x7fffffffu,0xffffffffu};
    static const int32_t frame_times[]={0,150,-150,INT32_MAX};
    for(unsigned f=0;f<15;++f) for(unsigned t=0;t<4;++t) {
        CdlLOC location; memset(&location,0xcc,sizeof location);
        ship_cd_frame_location(frames[f],frame_times[t],&location);
        const uint8_t bytes[4]={location.minute,location.second,location.sector,location.track}; raw(bytes,4);
        capture_gte(); ++scalar_location_calls;
    }
    for(uint32_t tag=0;tag<300;++tag) {
        const uint32_t value=tag<260?tag:0xffffff00u+tag*0x01010101u;
        word(ship_record_size(value));
        capture_gte(); ++scalar_size_calls;
    }
    for(unsigned i=0;i<64;++i) {
        const uint32_t value=(uint32_t)control_words[i%18]*0x9e3779b9u+i;
        word(ship_byte_swap32(value));
        capture_gte(); ++scalar_swap_calls;
    }
    for(unsigned offset=0;offset<4;++offset) for(unsigned pattern=0;pattern<3;++pattern) {
        uint8_t *bytes=scratch(0,8); for(unsigned i=0;i<8;++i) bytes[i]=(uint8_t)(0x11*i+pattern*0x55);
        ship_byte_reverse4(bytes+offset);
        raw(scratch(0,8),8); capture_gte(); ++scalar_reverse4_calls;
    }
    /* Destination/source slots: disjoint, identical, a forward chain where
     * later sources are earlier destinations, repeated destination and
     * repeated source. */
    static const uint8_t slots[5][8]={{0,1,2,3,4,5,6,7},{0,1,2,3,0,1,2,3},{1,2,3,4,0,1,2,3},{0,0,0,0,4,5,6,7},{4,5,6,7,0,0,0,0}};
    for(unsigned xyz=0;xyz<2;++xyz) for(unsigned c=0;c<5;++c) for(unsigned pattern=0;pattern<2;++pattern) {
        SVECTOR *v=(SVECTOR *)scratch(0x100,8*sizeof(SVECTOR));
        for(unsigned i=0;i<8;++i) v[i]=(SVECTOR){(int16_t)(i*0x1111+pattern),(int16_t)-(int16_t)(i*0x0707),(int16_t)(0x8000u>>i),(int16_t)(0xa5a5u^i)};
        const uint8_t *k=slots[c];
        if(xyz) ship_effect_copy_xyz4(&v[k[0]],&v[k[1]],&v[k[2]],&v[k[3]],&v[k[4]],&v[k[5]],&v[k[6]],&v[k[7]]);
        else ship_effect_copy_xy4(&v[k[0]],&v[k[1]],&v[k[2]],&v[k[3]],&v[k[4]],&v[k[5]],&v[k[6]],&v[k[7]]);
        capture_svectors(v); capture_gte(); ++scalar_copy_calls;
    }
    for(unsigned i=0;i<18;++i) {
        MATRIX *m=(MATRIX *)scratch(0x180,sizeof(MATRIX)); memset(m,(int)(0x3cu+i),sizeof *m);
        const int32_t x=control_words[i], y=control_words[(i+5)%18], z=control_words[(i+11)%18];
        ship_matrix_set_translation(m,x,y,z);
        for(unsigned r=0;r<3;++r) for(unsigned c=0;c<3;++c) word((uint16_t)m->m[r][c]);
        uint16_t pad; memcpy(&pad,(const uint8_t *)m+18,2); word(pad);
        for(unsigned t=0;t<3;++t) word((uint32_t)m->t[t]);
        capture_gte(); ++scalar_translation_calls;
    }
    for(unsigned pattern=0;pattern<3;++pattern) {
        CodeState *state;
        static CodeState local; state=&local;
        memset(state,(int)(0xc3u*pattern),sizeof *state);
        ship_code_flags_set(state);
        raw(state,sizeof *state); capture_gte(); ++scalar_code_calls;
    }
}

static unsigned helper_shuffle_calls, helper_recolour_calls, helper_matrix_calls;
static unsigned helper_rotation_calls, helper_position_calls, helper_scalar_calls, helper_backdrop_calls;
static void helper_cases(void)
{
    control_reset(0);
    static const int32_t backdrop_modes[]={0,1,2,13,14,-1};
    for(unsigned pattern=0;pattern<3;++pattern) for(unsigned mode=0;mode<6;++mode) {
        uint8_t *data=scratch(0,1536),*vertices;
        uint32_t (*table)[8]; SpeedClass *speed;
        vertices=(uint8_t *)scene_sky_vertices; table=scene_sky_colors; speed=&race_speed_class;
        memset(speed,0,sizeof *speed);
        speed->sky_center_y=(int16_t)control_words[pattern*5];
        speed->sky_edge_drop=(int16_t)control_words[pattern*5+1];
        speed->sky_row_spacing=(int16_t)control_words[pattern*5+2];
        for(unsigned i=0;i<26*10*sizeof(SVECTOR);++i) vertices[i]=(uint8_t)(i*13+pattern*83);
        for(unsigned i=0;i<1536;++i) data[i]=(uint8_t)(i*17+pattern*7);
        scene_clear_red=0x12; scene_clear_blue=0x34; scene_clear_green=0x56;
        ship_backdrop_setup(data,backdrop_modes[mode]);
        word(scene_clear_red); word(scene_clear_blue); word(scene_clear_green);
        raw(data,1536); raw(vertices,26*10*sizeof(SVECTOR)); raw(table,64*8*4);
        capture_gte(); ++helper_backdrop_calls;
    }
    static const uint32_t shuffles[]={0x80112048,0x80112064,0x80112088,0x80111c0c,0x80112124,0x801121a8};
    for(unsigned operation=0;operation<6;++operation) for(unsigned type=0;type<10;++type) for(unsigned pattern=0;pattern<3;++pattern) {
        uint8_t *record=scratch(0,64);
        for(unsigned i=0;i<64;++i) record[i]=(uint8_t)(i*17+pattern*73);
        record[0]=(uint8_t)type;
        (void)shuffles;
        switch(operation) {
        case 0: ship_winding_swap3(record); break;
        case 1: ship_winding_swap4(record); break;
        case 2: ship_winding_swap_uv3(record); break;
        case 3: ship_winding_swap_uv4(record); break;
        case 4: ship_winding_swap_colours4(record); break;
        case 5: ship_winding_swap_colours3(record); break;
        }
        raw(record,64); capture_gte(); ++helper_shuffle_calls;
    }
    static const int16_t counts[]={-1,0,1,4,8};
    static const uint8_t colours[][3]={{0,0,0},{1,3,5},{255,254,253},{128,63,17}};
    for(unsigned inject_invalid_type=0;inject_invalid_type<2;++inject_invalid_type) for(unsigned c=0;c<5;++c) for(unsigned colour=0;colour<4;++colour) {
        uint8_t *records=scratch(0,0x140);
        memset(records,0xa5,0x140);
        unsigned offset=0;
        for(unsigned type=1;type<=8;++type) {
            records[offset]=(uint8_t)(inject_invalid_type&&type==3?255:type);
            static const unsigned sizes[]={0,12,24,12,24,20,28,24,36};
            offset+=sizes[type];
        }
        memcpy(scratch(0x180,3),colours[colour],3);
        VariableRecordList list={0}; list.count=counts[c]; list.records=(VariableRecord *)records;
        ship_object_recolour(&list,scratch(0x180,3));
        raw(records,0x140); raw(scratch(0x180,3),3); capture_gte(); ++helper_recolour_calls;
    }
    /* Overlap must retain the column/row traversal, not snapshot semantics. */
    static const unsigned destinations[]={0,4,16,32,64};
    for(unsigned pattern=0;pattern<3;++pattern) for(unsigned d=0;d<5;++d) {
        uint8_t *bytes=scratch(0,128);
        for(unsigned i=0;i<128;++i) bytes[i]=(uint8_t)(i*31+pattern*97);
        ship_matrix_copy((MATRIX *)bytes,(MATRIX *)(bytes+destinations[d]));
        raw(bytes,128); capture_gte(); ++helper_matrix_calls;
    }
    for(unsigned kind=0;kind<2;++kind) for(unsigned a=0;a<15;++a) for(unsigned b=0;b<15;++b) for(unsigned c=0;c<3;++c) {
        TransformObject *transform=(TransformObject *)scratch(0,sizeof(TransformObject));
        memset(transform,0x5a,sizeof *transform);
        int16_t z=angles[(a+b+c*7)%15];
        if(kind) ship_transform_camera_rotation(transform,angles[a],angles[b],z);
        else ship_transform_rotation(transform,angles[a],angles[b],z);
        raw(transform,0x44); capture_gte(); ++helper_rotation_calls;
    }
    for(unsigned i=0;i<18;++i) {
        ViewObject *view=(ViewObject *)scratch(0,sizeof(ViewObject)); memset(view,0xa5,sizeof *view);
        int32_t x=control_words[i],y=control_words[(i+5)%18],z=control_words[(i+11)%18];
        ship_view_position(view,x,y,z);
        raw(view,0x44); capture_gte(); ++helper_position_calls;
    }
    for(unsigned offset=0;offset<4;++offset) for(unsigned pattern=0;pattern<3;++pattern) {
        uint8_t *bytes=scratch(0,8); for(unsigned i=0;i<8;++i) bytes[i]=(uint8_t)(i*17+pattern*83);
        ship_byte_swap16(bytes+offset);
        raw(bytes,8); capture_gte(); ++helper_scalar_calls;
    }
    for(unsigned i=0;i<18;++i) {
        uint32_t values[6]; for(unsigned k=0;k<6;++k) values[k]=(uint32_t)control_words[(i+k)%18];
        memset(scratch(0,32),0xcc,32);
        ship_words6_set((uint32_t *)scratch(0,24),values[0],values[1],values[2],values[3],values[4],values[5]);
        raw(scratch(0,32),32); capture_gte(); ++helper_scalar_calls;
    }
    racer_scalars_reset(0);
    for(int32_t index=-1;index<SCALAR_RACERS;++index) for(unsigned b=0;b<18;++b) {
        int32_t buttons=control_words[b];
        word(ship_racer_button_held(buttons,index<0?NULL:&racers[index]));
        capture_gte(); ++helper_scalar_calls;
    }
    for(int32_t mode=-2;mode<18;++mode) {
        uint8_t flag=0xcc; ship_mode_alternate_set(&flag,mode); word(flag);
        capture_gte(); ++helper_scalar_calls;
    }
    static const uint32_t values[]={0,1,0x7a11e,0x7a11f,0x7a120,0x80000000,0xffffffff};
    for(unsigned i=0;i<7;++i) {
        uint32_t state=0xcccccccc; word(ship_menu_value_set(&state,values[i])); word(state);
        capture_gte(); ++helper_scalar_calls;
    }
    for(int32_t slot=-9;slot<10;++slot) for(unsigned i=0;i<18;++i) {
        uint8_t *pairs;
        pairs=scratch(0,16);
        memset(pairs,0xa5,16);
        int32_t on=control_words[i],level=control_words[(i+5)%18];
        ship_sound_pair_set(pairs,slot,on,level);
        raw(pairs,16); capture_gte(); ++helper_scalar_calls;
    }
}

/* Racer recording streams: 0x1810 words cover a final 35-bit frame at the
 * last live cursor. */
enum { RECORDING_WORDS=0x1810 };
static unsigned recording_apply_calls, recording_encode_calls, recording_read_calls, recording_write_calls;
static unsigned recording_frames, recording_frame_paths[3];
static uint16_t *recording_bits;
static int32_t recording_speed;
static void recording_setup(unsigned pattern,int32_t speed)
{
    reset(pattern);
    uint32_t seed=0x9e3779b9u*(pattern+1);
    for(unsigned i=0;i<RECORDING_WORDS;++i) {
        seed=seed*1103515245u+12345u; recording_bits[i]=pattern?(uint16_t)(seed>>13):0;
    }
    for(unsigned i=0;i<3;++i)
        racers[i].recording.bits=recording_bits;
    recording_speed=speed;
}
static void recording_capture(uint32_t result,int32_t position)
{
    word(result);
    for(unsigned i=0;i<3;++i) {
        const Racer *r=&racers[i];
        word(r->flags_0c); raw(&r->control_kind,4); word(r->recording_suppressed_actions);
        word((uint32_t)r->recording.cursor); word((uint32_t)r->recording.last_cursor); word((uint16_t)r->recording.stopped); word(r->recording.previous_button_word);
        raw(&r->recording.previous_pitch_axis,4); word((uint32_t)r->recording.clock); raw(r->recording.modes,sizeof r->recording.modes);
        for(unsigned j=0;j<0x20;++j) word((uint32_t)r->recording.offsets[j]);
        word(r->recording.extra); word(r->remote.previous_button_word); raw(&r->remote.previous_pitch_axis,3);
    }
    unsigned first=((uint32_t)position>>4)&0xffff;
    for(unsigned k=0;k<5;++k) word(recording_bits[first+k]);
    uint32_t hash=2166136261u;
    for(unsigned i=0;i<RECORDING_WORDS;++i) hash=(hash^recording_bits[i])*16777619u;
    word(hash);
    word((uint32_t)recording_speed);
}
/* Playback 801044cc/8010427c and setup 80102c44 over gates, cursor/end
 * boundaries, matching and missed mode slots up to 31, every mode, extra
 * and stopped value, handler kinds and both recording views. */
static unsigned playback_calls[2], playback_paths[3], begin_calls;
static uint32_t playback_rng=0x2545f491u;
static uint32_t playback_random(void){playback_rng^=playback_rng<<13;playback_rng^=playback_rng>>17;playback_rng^=playback_rng<<5;return playback_rng;}
static void playback_player(void){}
static void playback_ai(void){}
static void playback_other(void){}
static void playback_handler(unsigned index,unsigned kind)
{
    static void (*const handlers[3])()={playback_player,playback_ai,playback_other};
    ships[index].handler=handlers[kind];
}
static unsigned playback_handler_kind(unsigned index)
{
    void (*const h)()=ships[index].handler;
    return h==playback_player?0:h==playback_ai?1:h==playback_other?2:3;
}
static void playback_streams(void)
{
    for(unsigned i=0;i<3;++i)
        racers[i].remote.bits=recording_bits;
}
static void playback_capture(int32_t position)
{
    recording_capture(0,position);
    for(unsigned i=0;i<3;++i) {
        const Recording *local=&racers[i].recording,*remote=&racers[i].remote;
        word(local->rng_seed); word(local->pickup_rng_state); word(local->mode);
        raw((const uint8_t *)local+offsetof(Recording,track_id),offsetof(Recording,clock)-offsetof(Recording,track_id));
        raw(local->classes,sizeof local->classes); raw(local->ships,sizeof local->ships);
        raw(local->stream_ptr_pad,sizeof local->stream_ptr_pad);
        word(remote->rng_seed); word(remote->pickup_rng_state); word((uint32_t)remote->cursor);
        word((uint32_t)remote->last_cursor); word(remote->mode);
        raw(&remote->stopped,sizeof remote->stopped); word(remote->mode_slot);
        raw((const uint8_t *)remote+offsetof(Recording,track_id),offsetof(Recording,modes)-offsetof(Recording,track_id));
        raw(remote->modes,sizeof remote->modes);
        for(unsigned j=0;j<0x20;++j) word((uint32_t)remote->offsets[j]);
        word(remote->extra); raw(remote->stream_ptr_pad,sizeof remote->stream_ptr_pad);
        word(playback_handler_kind(i)); word((uint16_t)ships[i].speed); word((uint16_t)ships[i].boost); word((uint32_t)ships[i].yaw_bias);
    }
}
static void playback_scramble(Racer *r)
{
    Recording *local=&r->recording,*remote=&r->remote;
    uint8_t *local_bytes=(uint8_t *)local,*remote_bytes=(uint8_t *)remote;
    local->rng_seed=playback_random(); local->pickup_rng_state=playback_random(); local->previous_button_word=(uint16_t)playback_random();
    local->previous_pitch_axis=(uint8_t)playback_random(); local->previous_steer_axis=(uint8_t)playback_random(); local->previous_action_5_axis=(uint8_t)playback_random();
    for(size_t j=offsetof(Recording,track_id);j<offsetof(Recording,clock);++j) local_bytes[j]=(uint8_t)playback_random();
    local->clock=(int32_t)playback_random();
    for(unsigned j=0;j<sizeof local->classes;++j) local->classes[j]=(uint8_t)playback_random();
    for(unsigned j=0;j<sizeof local->ships;++j) local->ships[j]=(uint8_t)playback_random();
    for(size_t j=offsetof(Recording,track_id);j<offsetof(Recording,modes);++j) remote_bytes[j]=(uint8_t)playback_random();
    remote->rng_seed=playback_random(); remote->pickup_rng_state=playback_random();
    for(size_t j=offsetof(Recording,stopped);j<offsetof(Recording,previous_button_word);++j) remote_bytes[j]=(uint8_t)playback_random();
    remote->previous_button_word=(uint16_t)playback_random();
    remote->previous_pitch_axis=(uint8_t)playback_random(); remote->previous_steer_axis=(uint8_t)playback_random(); remote->previous_action_5_axis=(uint8_t)playback_random();
    static const uint8_t modes[]={0,1,2,3,7};
    for(unsigned j=0;j<0x22;++j) { local->modes[j]=modes[playback_random()%5]; remote->modes[j]=modes[playback_random()%5]; }
    for(unsigned j=0;j<0x20;++j) { local->offsets[j]=(int32_t)(playback_random()%0x18000); remote->offsets[j]=(int32_t)(playback_random()%0x18000); }
    local->extra=(uint8_t)(playback_random()%3); remote->extra=(uint8_t)(playback_random()%3);
    r->flags_0c=playback_random(); r->recording_suppressed_actions=playback_random()&0x4010u;
    r->target_19=(uint8_t)playback_random(); r->target_1a=(uint8_t)playback_random(); r->pitch_axis=(uint8_t)playback_random();
}
static void playback_cases(void)
{
    static const int32_t cursors[]={0,1,16,40,0x17fe0};
    static const uint16_t modes[]={0,1,2,3,0x102};
    for(unsigned n=0;n<3072;++n) {
        const unsigned remote=n&1,index=playback_random()%3,target=playback_random()%3;
        recording_setup((n>>1)&1,(int32_t)(playback_random()&0x3ff)); playback_streams();
        for(unsigned i=0;i<3;++i) {
            playback_scramble(&racers[i]); playback_handler(i,playback_random()%3);
            ships[i].update_displacement=(int16_t)playback_random(); ships[i].speed_cap=(int16_t)playback_random();
            ships[i].speed=(int16_t)playback_random(); ships[i].boost=(int16_t)playback_random(); ships[i].yaw_bias=(int16_t)playback_random();
        }
        Racer *r=&racers[index];
        const int32_t cursor=cursors[playback_random()%5];
        const unsigned e=playback_random()%4; const int32_t end=e==3?0x18000:cursor-1+(int32_t)e;
        const uint8_t slot=(uint8_t)(playback_random()%4==0?31:playback_random()%31);
        const unsigned match=playback_random()%3!=0;
        const int16_t stopped=(int16_t)(!remote&&playback_random()%4==0);
        if(remote) {
            r->remote.cursor=cursor; r->remote.last_cursor=end; r->remote.mode_slot=slot; r->remote.mode=modes[playback_random()%5];
            r->remote.offsets[slot]=cursor+(int32_t)!match;
        } else {
            r->recording.cursor=cursor; r->recording.last_cursor=end; r->recording.mode_slot=slot; r->recording.mode=modes[playback_random()%5];
            r->recording.stopped=stopped; r->recording.offsets[slot]=cursor+(int32_t)!match;
        }
        const unsigned gate=playback_random()%4;
        const uint8_t running=gate&1?(uint8_t)(1+playback_random()%200):0, override=gate&2?(uint8_t)(1+playback_random()%200):0;
        CountdownState countdown={0}; countdown.halt=running; countdown.run_on=override;
        const ShipRecordingPlayback playback={&countdown,&recording_speed,playback_player,playback_ai,.retail_remote=true};
        if(remote) ship_recording_play_remote(&playback,racers,ships,(int32_t)index,(int32_t)target);
        else ship_recording_play(&playback,racers,ships,(int32_t)index);
        playback_capture(cursor);
        ++playback_calls[remote];
        ++playback_paths[running&&!override?0:cursor<end&&!stopped?1:2];
    }
}

/* Compare the two input policies without adding native-only bytes to the
 * capture that is checked against the retail EXE. */
static void replay_stick_cases(void)
{
    static const struct {
        uint16_t buttons;
        uint8_t steer, pitch;
        uint32_t native_flags, retail_flags;
    } cases[] = {
        {0,      128, 128, 0,     0x104},
        {0,       32, 224, 0x104, 0x104},
        {1 << 1,  32, 224, 0x120, 0x124}, /* D-pad steering, analog pitch */
        {1 << 2,  32, 224, 0x044, 0x144}, /* analog steering, D-pad pitch */
        {0x06,    32, 224, 0x060, 0x164}, /* both D-pad directions */
    };
    /* Three zero bits reuse the previous buttons, steering and pitch. */
    uint16_t bits[1] = {0};
    CountdownState countdown = {0};
    int32_t speed = 0;
    const ShipRecordingPlayback playback = {.countdown = &countdown, .speed_scale = &speed};
    Racer local;
    int32_t timeout = 0;
    uint8_t pending = 0;
    int8_t latched = 0;
    ShipControlFrame frame = {
        .racers = &local, .ships = ships, .count = 1, .countdown = &countdown,
        .playback = &playback, .mode = 2, .link_status = 2, .link_timeout = &timeout,
        .edge_pending = &pending, .edge_latched = &latched,
    };
    for (size_t i = 0; i < sizeof cases / sizeof *cases; ++i) {
        Racer pair[2] = {{.remote = {
            .bits = bits, .last_cursor = 3, .mode = 3,
            .previous_button_word = cases[i].buttons,
            .previous_steer_axis = cases[i].steer, .previous_pitch_axis = cases[i].pitch,
        }}};
        ship_recording_play_remote(&playback, pair, ships, 0, 1);
        assert(pair[1].flags_0c == cases[i].native_flags);

        for (unsigned native = 0; native < 2; ++native) {
            local = (Racer){
                .participant_enabled = 1,
                .pad_sample = {0, 0x73, 0xff, 0xff, 128, 128, 128, 128},
                .recording = {
                    .bits = bits, .last_cursor = 3, .mode = 3,
                    .previous_button_word = cases[i].buttons,
                    .previous_steer_axis = cases[i].steer, .previous_pitch_axis = cases[i].pitch,
                },
            };
            frame.native_sticks = native != 0;
            ship_control_frame(&frame, 0);
            const uint32_t expected = native ? cases[i].native_flags : cases[i].retail_flags;
            assert(local.flags_0c == expected);
            assert(local.pressed_control_flags == expected);
        }
    }
}

static void begin_cases(void)
{
    static const uint16_t rows[]={0x8fef,0x8ff0,0,0xffff,0x8ff2};
    static const int32_t viewed[]={0,1,2,-1};
    for(unsigned n=0;n<512;++n) {
        recording_setup(1,0); playback_streams();
        for(unsigned i=0;i<3;++i) { playback_scramble(&racers[i]); racers[i].recording.cursor=(int32_t)playback_random(); racers[i].remote.cursor=(int32_t)playback_random(); }
        const unsigned index=playback_random()%3,remote=n&1;
        racers[index].control_kind=(uint8_t)playback_random();
        const uint32_t seed=playback_random(),random=playback_random(); const int32_t phase=(int32_t)playback_random();
        const int32_t view=viewed[playback_random()%4]; uint16_t row[2]; uint8_t classes[15],slots[15];
        RosterEntry roster={0};
        for(unsigned p=0;p<2;++p) row[p]=rows[playback_random()%5];
        /* Retain the retail fixture's random stream for the following slot inputs. */
        for(unsigned i=0;i<0x100;++i) {
            const uint8_t value=(uint8_t)playback_random();
            switch(i) {
            case 5: roster.track_id=value; break;
            case 8: roster.speed_class=value; break;
            case 0x85: roster.entrant_count=value; break;
            }
        }
        for(unsigned i=0;i<15;++i) { classes[i]=(uint8_t)playback_random(); slots[i]=(uint8_t)playback_random(); }
        static ShipControlMap map; map.action[5][0][1]=row[0]; map.action[5][1][1]=row[1];
        const ShipRecordingSetup setup={seed,random,phase,&roster,classes,slots,&map,view};
        Racer *r=&racers[index];
        ship_recording_begin(remote?&r->remote:&r->recording,r,(int32_t)index,&setup);
        playback_capture(0); ++begin_calls;
    }
}
/* Control driver 801344f8 over modes 0..2, phases, viewed racer, force
 * values, countdown gates, racer kinds, pad types, wreck counters and every
 * installed/saved camera handler, single-console link status. */
static unsigned frame_calls[3], frame_restores, frame_reversals;
static void frame_reverse(ViewCamera *c,Racer *r) { (void)c; (void)r; abort(); }
static void frame_chase(ViewCamera *c,Racer *r) { (void)c; (void)r; abort(); }
static void frame_alternate(ViewCamera *c,Racer *r) { (void)c; (void)r; abort(); }
static void frame_attached(ViewCamera *c,Racer *r) { (void)c; (void)r; abort(); }
static void frame_excluded(ViewCamera *c,Racer *r) { (void)c; (void)r; abort(); }
static void frame_other(ViewCamera *c,Racer *r) { (void)c; (void)r; abort(); }
static void (*const frame_handlers[6])(ViewCamera *,Racer *)={frame_reverse,frame_chase,frame_alternate,frame_attached,frame_excluded,frame_other};
static void frame_set(Racer *r,unsigned current,unsigned saved)
{
    r->f39c=frame_handlers[current]; r->saved_f39c=frame_handlers[saved];
}
static void frame_kinds(const Racer *r,unsigned kinds[2])
{
    void (*const values[2])(ViewCamera *,Racer *)={r->f39c,r->saved_f39c};
    for(unsigned k=0;k<2;++k) { kinds[k]=0; while(kinds[k]<6 && frame_handlers[kinds[k]]!=values[k]) ++kinds[k]; }
    assert(kinds[0]<6 && kinds[1]<6);
}
static void frame_cases(void)
{
    static const int32_t cursors[]={0,16,40,0x17fe0};
    static const uint16_t types[]={0x4100,0x2300,0x7300,0x0000,0x1234,0xffff};
    static const int32_t wrecks_values[]={-1,-1,0,3};
    static ShipControlMap map;
    for(unsigned n=0;n<2400;++n) {
        recording_setup(n&1,(int32_t)(playback_random()&0x3ff)); playback_streams();
        const uint16_t count=(uint16_t)(1+playback_random()%3);
        int32_t wrecks[3]; unsigned before[3][2];
        for(unsigned i=0;i<3;++i) {
            Racer *r=&racers[i]; playback_scramble(r);
            r->control_type=(uint8_t)(playback_random()%4==0); r->participant_enabled=(uint8_t)(playback_random()%4!=0);
            r->visibility_override=playback_random(); r->flags_0c=playback_random()%2?playback_random()|0x10000u:playback_random()&~0x10000u;
            r->pressed_control_flags=playback_random(); r->previous_control_flags=playback_random(); r->control_kind=(uint8_t)(playback_random()%4);
            const uint16_t type=types[playback_random()%6]; r->pad_sample[0]=(uint8_t)type; r->pad_sample[1]=(uint8_t)(type>>8);
            for(unsigned j=2;j<10;++j) r->pad_sample[j]=(uint8_t)playback_random();
            r->held_pad_buttons=(uint16_t)playback_random(); r->previous_pad_buttons=(uint16_t)playback_random(); r->pressed_pad_buttons=(uint16_t)playback_random();
            r->held_pad_kind=(uint16_t)(playback_random()%3); r->missing_pad_timer=(int16_t)playback_random();
            const int32_t cursor=cursors[playback_random()%4];
            r->recording.cursor=cursor; r->recording.last_cursor=playback_random()%4==3?0x18000:cursor-1+(int32_t)(playback_random()%3);
            r->recording.stopped=(int16_t)(playback_random()%4==0); r->recording.mode_slot=(uint8_t)(playback_random()%24); r->recording.mode=(uint16_t)(playback_random()%4);
            r->remote.cursor=cursor; r->remote.last_cursor=r->recording.last_cursor; r->remote.mode_slot=(uint8_t)(playback_random()%24); r->remote.mode=(uint16_t)(playback_random()%4);
            frame_set(r,playback_random()%6,playback_random()%6); frame_kinds(r,before[i]);
            wrecks[i]=wrecks_values[playback_random()%4];
            playback_handler(i,playback_random()%3); ships[i].lap_number=(uint8_t)playback_random();
            ships[i].update_displacement=(int16_t)playback_random(); ships[i].speed_cap=(int16_t)playback_random();
        }
        const int32_t mode=(int32_t)(playback_random()%3),phase=(int32_t)(playback_random()%3),viewed=(int32_t)(playback_random()%4)-1;
        const int32_t force=(int32_t)(playback_random()%3),target=(int32_t)(playback_random()%3),clock=(int32_t)playback_random();
        const uint8_t gate_limit=(uint8_t)playback_random(); uint8_t countdown_bytes[8];
        for(unsigned i=0;i<8;++i) countdown_bytes[i]=(uint8_t)playback_random();
        const unsigned gate=playback_random()%4; countdown_bytes[2]=gate&1?(uint8_t)(1+playback_random()%200):0; countdown_bytes[5]=gate&2?(uint8_t)(1+playback_random()%200):0;
        uint8_t edges[2]={(uint8_t)playback_random(),(uint8_t)playback_random()}; int32_t timeout=(int32_t)playback_random();
        if(n%4==0) {
            ship_control_map_defaults(&map);
        } else for(unsigned a=0;a<8;++a) for(unsigned p=0;p<2;++p) for(unsigned m=0;m<3;++m) {
            const unsigned pick=playback_random()%4;
            const uint16_t value=pick==0?(uint16_t)(1u<<(playback_random()%16)):pick==1?(uint16_t)(0x8ff0+playback_random()%16):(uint16_t)playback_random();
            map.action[a][p][m]=value;
        }
        CountdownState countdown={0}; memcpy(&countdown,countdown_bytes,8);
        const ShipRecordingPlayback playback={&countdown,&recording_speed,playback_player,playback_ai,.retail_remote=true};
        const ShipControlFrame frame={racers,ships,count,&map,&countdown,&playback,mode,phase,viewed,target,gate_limit,clock,2,&timeout,
                                      &edges[0],(int8_t *)&edges[1],wrecks,frame_reverse,frame_chase,frame_alternate,frame_attached,frame_excluded,false,0,false};
        ship_control_frame(&frame,force);
        memcpy(countdown_bytes,&countdown,8);
        playback_capture(0);
        for(unsigned i=0;i<3;++i) {
            const Racer *r=&racers[i]; unsigned after[2]; frame_kinds(r,after);
            word(r->visibility_override); word(r->flags_0c); word(r->pressed_control_flags); word(r->previous_control_flags);
            word(r->control_kind|(uint32_t)r->target_19<<8|(uint32_t)r->target_1a<<16|(uint32_t)r->pitch_axis<<24); word(r->recording_suppressed_actions);
            raw(r->pad_sample,10); word(r->held_pad_buttons|(uint32_t)r->previous_pad_buttons<<16); word(r->pressed_pad_buttons|(uint32_t)r->held_pad_kind<<16);
            word(after[0]|after[1]<<8);
            frame_restores+=before[i][0]==0 && after[0]!=0; frame_reversals+=before[i][0]!=0 && after[0]==0;
        }
        raw(countdown_bytes,8); raw(edges,2); word((uint32_t)timeout);
        word((uint32_t)recording_speed);
        ++frame_calls[mode];
    }
}
static void recording_cases(bool write_only)
{
    recording_bits=malloc(RECORDING_WORDS*2); assert(recording_bits);
    static const int32_t buttons[]={0,1,0x3ff,0x155,0x2aa,0x7c00,0x7fff,0xffff,0x10000,(int32_t)0x8000fc00u,-1};
    for(unsigned b=0;b<sizeof buttons/sizeof *buttons;++b) {
        recording_setup(b&1,0x1234);
        uint32_t result;
        result=ship_recording_buttons_apply(&racers[1],buttons[b]);
        recording_capture(result,0); ++recording_apply_calls;
    }
    static const uint32_t flags[]={0,0xffffffffu,0x5555aaaau,0xaaaa5555u,0x0000ff70u};
    static const uint32_t masks[]={0,0xffffffffu,0x00004010u,0xffff0fffu};
    static const int32_t speeds[]={0,0x1f,0x3e5,0xffff,(int32_t)0x8001fffeu};
    for(unsigned f=0;f<5;++f) for(unsigned m=0;m<4;++m) for(unsigned s=0;s<5;++s) {
        recording_setup(f&1,speeds[s]); racers[2].flags_0c=flags[f]; racers[2].recording_suppressed_actions=masks[m];
        uint32_t result;
        result=(uint32_t)ship_recording_buttons(&racers[2],(uint16_t)recording_speed);
        recording_capture(result,0); ++recording_encode_calls;
    }
    static const int32_t positions[]={0,1,7,14,15,16,17,31,0x7ff9,0x17ff0,0x17ff4,0x17fff};
    for(unsigned p=0;p<sizeof positions/sizeof *positions;++p) for(unsigned pattern=0;pattern<2;++pattern)
    for(unsigned marker=0;marker<2;++marker) for(unsigned which=0;which<8;++which) for(unsigned remote=0;remote<3;++remote) {
        if(which<4 && remote) continue;
        int32_t position=positions[p];
        recording_setup(pattern,0x5a5a);
        recording_bits[position>>4]=(uint16_t)((recording_bits[position>>4]&~(1u<<(position&15)))|(marker<<(position&15)));
        racers[0].recording.previous_button_word=0x8421; racers[0].remote.previous_button_word=0x1248;
        racers[0].recording.previous_pitch_axis=0x11; racers[0].recording.previous_steer_axis=0x22; racers[0].recording.previous_action_5_axis=0x33;
        racers[0].remote.previous_pitch_axis=0x44; racers[0].remote.previous_steer_axis=0x55; racers[0].remote.previous_action_5_axis=0x66;
        uint32_t result;
        Racer *source=&racers[0],*target=&racers[remote];
        switch(which) {
        case 0: result=(uint32_t)ship_recording_read_buttons(source,position,recording_bits,&recording_speed); break;
        case 1: result=(uint32_t)ship_recording_read_1b(source,position,recording_bits); break;
        case 2: result=(uint32_t)ship_recording_read_1a(source,position,recording_bits); break;
        case 3: result=(uint32_t)ship_recording_read_19(source,position,recording_bits); break;
        case 4: result=(uint32_t)ship_recording_read_remote_buttons(source,target,position,recording_bits,&recording_speed); break;
        case 5: result=(uint32_t)ship_recording_read_remote_1b(source,target,position,recording_bits); break;
        case 6: result=(uint32_t)ship_recording_read_remote_1a(source,target,position,recording_bits); break;
        default: result=(uint32_t)ship_recording_read_remote_19(source,target,position,recording_bits); break;
        }
        recording_capture(result,position); ++recording_read_calls;
    }
    static const uint8_t values[]={0,0xff,0xa5};
    for(unsigned p=0;p<sizeof positions/sizeof *positions;++p) for(unsigned pattern=0;pattern<2;++pattern)
    for(unsigned v=0;v<3;++v) for(unsigned same=0;same<2;++same) for(unsigned which=0;which<3;++which) {
        int32_t position=positions[p];
        recording_setup(pattern,0);
        Racer *r=&racers[1];
        r->pitch_axis=r->target_1a=r->target_19=values[v];
        r->recording.previous_pitch_axis=r->recording.previous_steer_axis=r->recording.previous_action_5_axis=same?values[v]:(uint8_t)(values[v]^0x3c);
        uint32_t result;
        result=(uint32_t)(which==0?ship_recording_write_1b(r,position,recording_bits)
                         :which==1?ship_recording_write_1a(r,position,recording_bits)
                         :ship_recording_write_19(r,position,recording_bits));
        recording_capture(result,position); ++recording_write_calls;
    }
    static const uint8_t modes[]={0,1,2,3,7};
    static const uint8_t slots[]={0,0,28,29,30};
    static const int32_t cursors[]={0,15,0x17ff3,0x17ff4,0x17ff5,0x17fff,0x18000};
    static const int8_t levels[]={0,5,-3,-128,127,127};
    static const uint8_t limits[]={0,4,0,0xff,0x7f,0x80};
    unsigned n=0;
    for(unsigned m=0;m<5;++m) for(unsigned extra=0;extra<3;++extra) for(unsigned s=0;s<5;++s)
    for(unsigned c=0;c<7;++c) for(unsigned g=0;g<6;++g) {
        unsigned rotate=n++, index=rotate%3, pattern=(rotate/3)&1;
        int32_t speed=(rotate%5)?0x13:0;
        recording_setup(pattern,speed);
        Racer *r=&racers[index];
        r->control_kind=modes[m]; r->recording.extra=(uint8_t)extra; r->recording.mode_slot=slots[s];
        for(unsigned j=0;j<sizeof r->recording.modes;++j) r->recording.modes[j]=(uint8_t)((j*7+rotate)&3);
        r->recording.modes[slots[s]]=s==0?modes[m]:(uint8_t)(modes[m]^1);
        r->recording.cursor=cursors[c]; r->recording.stopped=(int16_t)((rotate%11)==0);
        r->flags_0c=(rotate&4)?0x5555aaaau:0; r->recording_suppressed_actions=(rotate&8)?0x00004010u:0;
        r->recording.previous_button_word=(rotate%4)?0x1234:0;
        r->target_19=(uint8_t)rotate; r->target_1a=(uint8_t)(rotate>>1); r->pitch_axis=(uint8_t)(rotate*3);
        r->recording.previous_pitch_axis=(rotate&1)?r->pitch_axis:0x99; r->recording.previous_steer_axis=(rotate&2)?r->target_1a:0x98; r->recording.previous_action_5_axis=0x97;
        ships[index].lap_number=levels[g];
        int32_t clock=(int32_t)(0x12340000u+rotate);
        ship_recording_write(r,&ships[index],limits[g],(uint16_t)recording_speed,clock);
        recording_capture(0,cursors[c]); ++recording_frames;
        ++recording_frame_paths[r->recording.stopped?2:r->recording.cursor!=cursors[c]];
    }
    if (!write_only) {
        replay_stick_cases();
        playback_cases();
        begin_cases();
        frame_cases();
    }
    /* Repeated input type changes fill the ghost's mode table. Later input
     * (including the fire button) must not touch the finalized recording. */
    recording_setup(0, 1);
    Racer *r = &racers[0];
    r->recording = (Recording){.modes = {1}, .bits = recording_bits};
    ships[0].lap_number = 0;
    for (unsigned frame = 0; frame < 31; ++frame) {
        r->control_kind = frame & 1 ? 1 : 3;
        ship_recording_write(r, &ships[0], 127, 1, frame);
    }
    assert(r->recording.stopped && r->recording.mode_slot == 31 && r->recording.offsets[31] == 0);
    const int32_t end = r->recording.cursor;
    for (unsigned frame = 31; frame < 100; ++frame) {
        r->control_kind = frame & 1 ? 1 : 3;
        r->flags_0c = 0x2000;
        ship_recording_write(r, &ships[0], 127, 1, frame);
    }
    assert(r->recording.mode_slot == 31 && r->recording.cursor == end && r->recording.last_cursor == end && r->recording.clock == 99);
    free(recording_bits);
}


/* 801044cc/8010427c: original instructions versus two native replay callers.
 * This intentionally avoids 800e5480: its production restore/controller
 * closure is not yet included. Stop-without-player still exercises the actual
 * cursor/stop path, while other cases exercise complete button/byte decodes. */
static unsigned playback_calls[2], playback_skipped, playback_finished;
static void playback_player_identity(void) {}
static void playback_ai_identity(void) {}
static void recording_playback_cases(void)
{
    static const uint8_t modes[] = {0, 1, 2, 3, 7};
    static const int32_t cursors[] = {0, 1, 15, 16, 0x17ff2};
    recording_bits=malloc(RECORDING_WORDS*2); assert(recording_bits);
    for (unsigned m=0;m<5;++m) for(unsigned pattern=0;pattern<2;++pattern)
    for (unsigned gate=0;gate<4;++gate) for(unsigned end=0;end<3;++end)
    for (unsigned remote=0;remote<2;++remote) for(unsigned extra=0;extra<2;++extra)
    for (unsigned selected=0;selected<3;++selected) {
        const int32_t cursor=cursors[(m+pattern+end+selected)%5];
        const uint8_t phase1=(uint8_t)(gate==1||gate==2);
        const uint8_t phase4=(uint8_t)(gate==2);
        const int32_t disabled=(int32_t)(gate==3);
        recording_setup(pattern,0x4321);
        for(unsigned i=0;i<3;++i) ships[i].handler=NULL;
        Racer *r=&racers[1];
        r->remote.bits=recording_bits;
        r->recording.bits=(
            u16 *)recording_bits;
        r->recording.cursor=cursor;
        r->recording.last_cursor=cursor+(end==1?0:64);
        r->recording.stopped=(int16_t)(end==2);
        r->remote.cursor=cursor;
        r->remote.last_cursor=cursor+(end==1?0:64);
        r->recording.mode=r->remote.mode=modes[m];
        r->recording.extra=r->remote.extra=(uint8_t)extra;
        r->recording.mode_slot=r->remote.mode_slot=2;
        r->recording.offsets[2]=cursor+(int32_t)pattern;
        r->remote.offsets[2]=cursor+(int32_t)pattern;
        r->recording.modes[2]=r->remote.modes[2]=modes[(m+1)%5];
        r->recording.previous_button_word=0x8421;
        r->remote.previous_button_word=0x1248;
        r->recording.previous_pitch_axis=0x11; r->recording.previous_steer_axis=0x22; r->recording.previous_action_5_axis=0x33;
        r->remote.previous_pitch_axis=0x44; r->remote.previous_steer_axis=0x55; r->remote.previous_action_5_axis=0x66;
        unsigned word_index=(unsigned)cursor>>4, bit=(unsigned)cursor&15;
        uint16_t mask=(uint16_t)(1u<<bit);
        recording_bits[word_index]=(uint16_t)((recording_bits[word_index]&~mask)
                                           | (((m+selected+extra)&1u)?mask:0u));
        const ShipRecordingPreviewPlayback in={phase1,phase4,disabled,&recording_speed,
                                        playback_player_identity,playback_ai_identity,NULL};
        if(remote) ship_recording_playback_remote(r,&racers[selected],ships,(int32_t)selected,&in);
        else ship_recording_playback(r,ships,1,&in);
        recording_capture(0,cursor);
        for(unsigned i=0;i<3;++i) {
            word((uint32_t)racers[i].remote.cursor);
            word((uint32_t)racers[i].remote.last_cursor);
            word(racers[i].remote.mode);
            word(racers[i].remote.mode_slot);
            word((uint16_t)ships[i].boost);
        }
        ++playback_calls[remote];
        playback_skipped+=(unsigned)(gate==1||gate==3);
        playback_finished+=(unsigned)(end==1&&gate!=1&&gate!=3);
    }
    free(recording_bits);
}

/* Pickup rolls 80154484/80154660/801548dc: profile selection, running sums,
 * weighted rolls over every kind/control/flag combination and non-player
 * rolls across speed classes, on shipped profiles and random weights. */
static unsigned weight_calls, weight_profiles, roll_calls, roll_skips, ai_roll_calls;
extern const uint8_t challenge_pickup_weight_profiles[29][2][8];
static uint32_t pickup_rng=0x6d2b79f5u;
static uint32_t pickup_random(void){pickup_rng^=pickup_rng<<13;pickup_rng^=pickup_rng>>17;pickup_rng^=pickup_rng<<5;return pickup_rng;}
static uint8_t roll_pickup(int32_t kind,unsigned slot,uint8_t four_first,uint8_t type8)
{
    static const uint8_t weapons[8]={1,2,3,4,5,11,12,0}, specials[8]={6,7,8,9,10,13,3,4};
    uint8_t pickup=kind?(slot==0&&four_first?4:weapons[slot]):specials[slot];
    return pickup==8&&type8?13:pickup;
}
/* Retail loops until a draw differs from the previous pickup: run only
 * inputs where at least a quarter of the draw range is accepted. */
static bool roll_terminates(const int16_t thresholds[8],const uint8_t enabled[8],int32_t kind,
                            uint8_t four_first,uint8_t type8,uint8_t reserved,uint8_t previous)
{
    int32_t range=thresholds[7]<0?-thresholds[7]:thresholds[7],accepted=0;
    if(!range) return false;
    for(int32_t value=0;value<range;++value){
        uint8_t pickup=0;
        for(unsigned slot=0;slot<8&&!pickup;++slot)
            if(enabled[slot]&&value<thresholds[slot]) pickup=roll_pickup(kind,slot,four_first,type8);
        if(pickup==4&&reserved) pickup=0;
        accepted+=pickup&&pickup!=previous;
    }
    return accepted*4>=range;
}
static void pickup_roll_cases(void)
{
    static const int32_t phases[]={7,8,0,6,-1,9};
    static const uint8_t slots[]={0,1,7,8,16,24,236,244,252,255};
    uint8_t enabled[2][4][8]; ChallengeResult challenge_storage,*challenge=&challenge_storage;
    for(unsigned p=0;p<6;++p) for(unsigned control=0;control<30;++control) for(unsigned kind=0;kind<5;++kind)
        for(unsigned s=0;s<10;++s) {
            if(phases[p]!=8&&(kind||s)) continue;
            uint8_t selected=0;
            if(phases[p]==7) selected=(uint8_t)control;
            else if(phases[p]==8&&kind!=2&&kind<4) selected=(uint8_t)(slots[s]+(kind==0?4:kind==1?12:20));
            if(selected>=29||(!selected&&control>3)) continue;
            for(unsigned i=0;i<64;++i) ((uint8_t *)enabled)[i]=(uint8_t)pickup_random();
            memset(challenge,0x5a,sizeof *challenge); challenge->kind=(uint8_t)kind; challenge->slot=slots[s];
            int16_t thresholds[2][8]; uint8_t profile;
            memset(thresholds,0xc3,32); profile=0x77;
            ship_pickup_weights(thresholds,&profile,phases[p],(uint8_t)control,challenge,
                                challenge_pickup_weight_profiles,(const uint8_t (*)[4][8])enabled);
            for(unsigned i=0;i<16;++i) word((uint32_t)(int32_t)thresholds[i/8][i%8]);
            word(profile); ++weight_calls; weight_profiles+=profile!=0;
        }
    assert(weight_profiles);
    static const uint8_t previous[]={0,1,4,8,13,3,6,99};
    static const uint8_t reservations[]={0,1,255};
    for(unsigned n=0;n<4096;++n) {
        const int32_t kind=(int32_t)(n&1); const unsigned control=n/2%4,flags=n/8%4,r=n/32%3,pv=n/96%8;
        control_reset(n&1); const unsigned index=n%3;
        ships[index].last_rolled_pickup=previous[pv];
        ships[index].pickup=(uint8_t)(n%17==0?1+n/17%13:0);
        for(unsigned i=0;i<64;++i){uint8_t byte=(uint8_t)pickup_random();((uint8_t *)enabled)[i]=byte%3?byte:0;}
        int16_t thresholds[2][8];
        for(unsigned row=0;row<2;++row){
            int16_t sum=0;
            for(unsigned j=0;j<8;++j){
                uint32_t bits=pickup_random();
                thresholds[row][j]=n%5==4?(int16_t)bits:(sum=(int16_t)(sum+(int16_t)(bits%120)));
            }
        }
        int32_t state=(int32_t)(pickup_random()|1u); uint8_t reserved=reservations[r];
        const uint8_t four_first=(uint8_t)(flags&1),type8=(uint8_t)(flags>>1);
        if(!ships[index].pickup&&!roll_terminates(thresholds[kind],enabled[kind][control],kind,four_first,type8,reserved,previous[pv])){
            ++roll_skips; continue;
        }
        const ShipPickupRoll roll={&state,&reserved,type8,four_first,(int8_t)control,(const int16_t (*)[8])thresholds,(const uint8_t (*)[4][8])enabled};
        ship_pickup_roll(ships,(int32_t)index,kind,&roll);
        word((uint32_t)state); word(reserved);
        for(unsigned i=0;i<3;++i) control_capture_ship(&ships[i]);
        ++roll_calls;
    }
    static const uint16_t classes[]={0,1,2,3,4,5,6,7,8,9,11,12,0xffff,0xfffe,0xfff6,0x8000};
    static const uint8_t ai_previous[]={0,13,6,7,11,5,99};
    for(unsigned c=0;c<16;++c) for(unsigned pv=0;pv<7;++pv) for(unsigned k=0;k<8;++k) {
        const int32_t range=(int16_t)(uint16_t)(10u-classes[c]),span=range<0?-range:range;
        bool ends=false;
        for(int32_t draw=0;draw<span&&!ends;++draw){
            static const uint8_t pickups[7]={13,6,7,11,5,13,7};
            ends=draw>=7||pickups[draw]!=ai_previous[pv];
        }
        if(!ends) continue;
        control_reset((c+k)&1); const unsigned index=(c+pv+k)%3;
        ships[index].last_rolled_pickup=ai_previous[pv]; ships[index].pickup=(uint8_t)(k*37);
        int32_t state=(int32_t)(pickup_random()|1u);
        ship_pickup_roll_ai(ships,(int32_t)index,&state,classes[c]);
        word((uint32_t)state);
        for(unsigned i=0;i<3;++i) control_capture_ship(&ships[i]);
        ++ai_roll_calls;
    }
}
/* Section flatten 8014f920 over every section start, signed marks including
 * -128/127 and wrapped heights; race weapon reset 8015b88c over random
 * weapons, slots, reservation and targeted flags with untouched sentinels. */
static unsigned flatten_calls, weapon_reset_calls;
static void flatten_reset_cases(void)
{
    static const int8_t marks[]={-128,-1,0,1,2,7,8,20,127};
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned m=0;m<9;++m) for(unsigned s=0;s<=32;++s) {
        section_shape(pattern);
        for(unsigned i=0;i<32;++i) sections[i].wave_mark=marks[(i+m)%9];
        for(unsigned i=0;i<CIRCUIT_POINTS;i+=3) circuit_points[i].vy=(int32_t)(0x7fffff00u+i*29u);
        ship_section_flatten(circuit,s<32?&sections[s]:NULL);
        capture_circuit(); ++flatten_calls;
    }
    static Weapon weapons[31]; static SceneNodeEntry entries[93]; static ObjectHeader scene_nodes[93]; uint8_t targeted[16];
    for(unsigned n=0;n<16;++n) {
        for(unsigned i=0;i<31;++i) {
            Weapon *w=&weapons[i];
            w->life=(int16_t)pickup_random(); w->height=(int16_t)pickup_random(); w->flags=(uint8_t)pickup_random();
            w->unknown_05=(uint8_t)pickup_random(); w->slot=(int16_t)pickup_random();
            w->section=&sections[i%32];
            for(unsigned k=0;k<3;++k){w->dir[k]=(int32_t)pickup_random();w->vel[k]=(int32_t)pickup_random();}
            for(unsigned k=0;k<4;++k){w->dir_pad[k]=(uint8_t)pickup_random();w->velocity_pad[k]=(uint8_t)pickup_random();}
            w->pos.vx=(int32_t)pickup_random(); w->pos.vy=(int32_t)pickup_random(); w->pos.vz=(int32_t)pickup_random(); w->pos.pad=(int32_t)pickup_random();
            for(unsigned k=0;k<16;++k) w->launch_heading_bytes[k]=(uint8_t)pickup_random();
            w->angle_x=(int16_t)pickup_random(); w->angle_y=(int16_t)pickup_random();
            w->angle_z_bytes[0]=(uint8_t)pickup_random(); w->angle_z_bytes[1]=(uint8_t)pickup_random();
            w->target=(int8_t)pickup_random(); w->owner=(uint8_t)pickup_random(); w->type=(uint8_t)(n?pickup_random():0);
            for(unsigned k=0;k<11;++k) w->retail_hook_bytes[k]=(uint8_t)pickup_random();
        }
        for(unsigned i=0;i<93;++i){
            entries[i].node=&scene_nodes[i];
            entries[i].reserved=(uint16_t)pickup_random();entries[i].unknown_06=(int16_t)pickup_random();
        }
        for(unsigned i=0;i<16;++i) targeted[i]=(uint8_t)(n==1?0:pickup_random());
        uint8_t reserved=(uint8_t)(n==1?0:pickup_random()|1u);
        CallbackRecord records[31];weapon_records_store(records,weapons,31);
        ship_weapons_reset(records,entries,&reserved,targeted);
        weapon_records_load(weapons,records,31);
        word(reserved);
        for(unsigned i=0;i<16;++i) word(targeted[i]);
        for(unsigned i=0;i<93;++i){
            assert(entries[i].node==&scene_nodes[i]);
            word(entries[i].reserved);word((uint16_t)entries[i].unknown_06);
        }
        for(unsigned i=0;i<31;++i) {
            const Weapon *w=&weapons[i];
            assert(w->section==&sections[i%32]);
            word((uint16_t)w->life); word((uint16_t)w->height); word(w->flags); word(w->unknown_05); word((uint16_t)w->slot);
            for(unsigned k=0;k<3;++k){word((uint32_t)w->dir[k]);word((uint32_t)w->vel[k]);}
            raw(w->dir_pad,4); raw(w->velocity_pad,4);
            word((uint32_t)w->pos.vx); word((uint32_t)w->pos.vy); word((uint32_t)w->pos.vz); word((uint32_t)w->pos.pad);
            raw(w->launch_heading_bytes,16); word((uint16_t)w->angle_x); word((uint16_t)w->angle_y); raw(w->angle_z_bytes,2);
            word((uint8_t)w->target); word(w->owner); word(w->type); raw(w->retail_hook_bytes,11);
        }
        ++weapon_reset_calls;
    }
}
/* Kill credit 80104750: random racer types, destroyed bytes and wreck
 * counters around 5/15/100, counts 0..15, every victim/scorer pair and
 * phases 6/7/0/8, with every credited array captured whole. */
static unsigned kill_credit_calls, kill_credits;
static void kill_credit_cases(void)
{
    static const int32_t wreck_values[]={-1,0,4,5,14,15,16,99,100,101,INT32_MIN,INT32_MAX};
    static const int32_t phases[]={6,7,0,8};
    int32_t wrecks[15]; uint32_t scores[15]; uint8_t tallies[0x24], league[0xac];
    for(unsigned n=0;n<4500;++n) {
        reset(n&1); memset(racers,(n&1)?0xa7:0x5b,15*sizeof *racers);
        const uint16_t count=(uint16_t)(n%11==0?0:1+pickup_random()%15);
        for(unsigned i=0;i<15;++i) {
            const uint32_t bits=pickup_random();
            racers[i].control_type=(uint8_t)(bits%3==2?255:bits%3); racers[i].destroyed=(uint8_t)(bits>>4&1);
            wrecks[i]=wreck_values[(bits>>8)%12];
        }
        const int32_t victim=(int32_t)(n%15), scorer=(int32_t)(n/15%15), phase=phases[n/225%4];
        if(n%3) wrecks[victim]=racers[victim].control_type==0?100:15;
        for(unsigned i=0;i<15;++i) scores[i]=pickup_random()|(i==7?0xffffffffu:0);
        for(unsigned i=0;i<0x24;++i) tallies[i]=(uint8_t)pickup_random();
        for(unsigned i=0;i<0xac;++i) league[i]=(uint8_t)(i%5==0?255:pickup_random());
        const uint32_t before=scores[scorer];
        ship_kill_credit(count?racers:NULL,wrecks,count,victim,scorer,phase,scores,tallies,league);
        kill_credits+=scores[scorer]!=before;
        for(unsigned i=0;i<15;++i) { word(scores[i]); word((uint32_t)wrecks[i]); }
        raw(tallies,0x24); raw(league,0xac);
        ++kill_credit_calls;
    }
    assert(kill_credits);
}
/* Homing steer 8014c704, appended after the kill credits: steady and
 * jittered turns, every speed mode with and without the triple flag, random
 * query inputs, speed scales and physics shifts (including five-bit shift
 * wrap), unfolded starting angles, wrapping positions/drift and seeded GTE
 * state. Untouched body fields keep their pattern. */
static unsigned homing_calls, homing_jittered;
static void homing_cases(void)
{
    static const int32_t shifts[]={0,1,2,-6,26,-1,25,31};
    for(unsigned n=0;n<3000;++n) {
        reset(n&1);
        const uint8_t byte=(n&1)?0xa7:0x5b;
        CallbackRecord body_store, *body=&body_store; VECTOR target_store, *target=&target_store; uint8_t settings[0x88];
        memset(body,byte,sizeof *body); memset(settings,byte,0x88);
        const uint32_t magnitude=pickup_random()%4;
        int32_t *fields[]={&body->dir[0],&body->dir[1],&body->dir[2],&body->vel_x,&body->vel_y,&body->vel_z,
                           &body->x,&body->y,&body->z};
        for(unsigned i=0;i<9;++i) *fields[i]=magnitude==3?(int32_t)pickup_random():(int32_t)(pickup_random()%200001)-100000;
        target->vx=magnitude==2?(int32_t)pickup_random():body->x+(int32_t)(pickup_random()%40001)-20000;
        target->vy=body->y+(int32_t)(pickup_random()%8001)-4000;
        target->vz=magnitude==1?body->z:body->z+(int32_t)(pickup_random()%40001)-20000;
        target->pad=(int32_t)pickup_random();
        body->angle_x=(int16_t)(n%5==0?pickup_random():pickup_random()%4096-2048); body->angle_y=(int16_t)(n%7==0?pickup_random():pickup_random()%4096-2048);
        if(n%17==0) {
            /* Steady turn errors of exactly +-0x800: due-ahead target, half-turn angles. */
            target->vx=body->x; target->vy=body->y; target->vz=body->z+(int32_t)(pickup_random()%10000)+8;
            body->angle_x=(n/17&1)?-2048:2048; body->angle_y=(n/34&1)?-2048:2048;
        }
        const int32_t steady=n%3==0?0:n%3==1?1:(int32_t)(pickup_random()|1);
        ShipHomingInputs in={(int32_t)pickup_random(),(int32_t)pickup_random(),(int8_t)(n/3%4),(uint8_t)(n%11<4?0:pickup_random()|1),
                             (int32_t)(n%13==0?pickup_random():pickup_random()%8+1),shifts[pickup_random()%8]};
        settings[8]=(uint8_t)in.speed_mode;
        ship_homing_steer(body,target,steady,&in,gte,(ShipMotionStep){0});
        for(unsigned i=0;i<9;++i) word((uint32_t)*fields[i]);
        word((uint16_t)body->angle_x|(uint32_t)(uint16_t)body->angle_y<<16);
        int32_t drift_pad; memcpy(&drift_pad,body->velocity_pad,sizeof drift_pad);
        const int32_t pads[]={body->dir[3],drift_pad,body->pos_pad};
        for(unsigned i=0;i<3;++i) assert((uint32_t)pads[i]==byte*0x01010101u);
        assert(body->active==(int16_t)(byte*0x0101) && body->kind_data[0]==byte);
        for(unsigned i=0;i<sizeof body->launch_heading;++i) assert(((const uint8_t *)body->launch_heading)[i]==byte);
        for(unsigned i=offsetof(CallbackRecord,angle_z); i<=offsetof(CallbackRecord,kind); ++i) assert(((const uint8_t *)body)[i]==byte);
        capture_gte();
        ++homing_calls; homing_jittered+=!steady;
    }
}
static unsigned homing_update_calls, homing_settles, homing_puffs[2];
static void homing_settle(CallbackRecord *record,const ShipWeapons *weapons) { (void)record; (void)weapons; }
static void homing_update_cases(void)
{
    static const int16_t lives[]={1,2,3,8,40,0,-1,INT16_MIN,INT16_MAX,-300};
    static const int16_t spawn_lives[]={-1,0,1,5};
    for(unsigned n=0;n<2400;++n) {
        const unsigned pattern=n&1, style=n%24; const uint8_t byte=pattern?0xa7:0x5b;
        geometry_setup(n%3,style,pattern);
        /* Distinct points per face, so every face step is visible, and
         * extra flag bits around bit 0. Section 31's first face keeps bit 0
         * so the flag-2 step stays inside the 96 faces. */
        for(unsigned f=0;f<96;++f) {
            for(unsigned k=0;k<4;++k) geometry_faces[f].point[k]=(int16_t)((f*5+k*7+n)%128);
            geometry_faces[f].flags=(uint8_t)((pickup_random()&0xfe)|(f%3==2||f==93||pickup_random()%3?1:0));
        }
        static CallbackRecord body_store; static VariableRecordList list_store; static uint8_t records[48];
        static ShipSpawnEffects spawn; static TrackPoint settle_store; uint8_t settings[0x88];
        CallbackRecord *body=&body_store; VariableRecordList *list=&list_store; SpawnRecord *spawns=spawn.records;
        TrackPoint *settle=&settle_store;
        memset(body,byte,sizeof *body); memset(settings,byte,0x88); memset(list,byte,sizeof *list); memset(settle,byte,sizeof *settle);
        void (*const update_pattern)(CallbackRecord *,const ShipWeapons *)=body->callback;
        for(unsigned i=0;i<48;++i) records[i]=(uint8_t)pickup_random();
        records[0]=7; records[24]=1; list->count=2;
        for(unsigned i=0;i<4*sizeof *spawns;++i) ((uint8_t *)spawns)[i]=(uint8_t)pickup_random();
        for(unsigned i=0;i<4;++i) spawns[i].life=n%7==0?(int16_t)(1+i):spawn_lives[pickup_random()%4];
        const unsigned index=pickup_random()%32;
        body->section=&sections[index]; list->records=(VariableRecord *)records;
        int32_t *fields[]={&body->dir[0],&body->dir[1],&body->dir[2],&body->vel_x,&body->vel_y,&body->vel_z,
                           &body->x,&body->y,&body->z};
        for(unsigned i=0;i<6;++i) *fields[i]=(int32_t)(pickup_random()%20001)-10000;
        for(unsigned axis=0;axis<3;++axis)
            *fields[6+axis]=n%11==0?(int32_t)pickup_random():(int32_t)((uint32_t)sections[(index+pickup_random()%3)%32].pos[axis]+pickup_random()%8001u-4000u);
        body->angle_x=(int16_t)(pickup_random()%4096-2048); body->angle_y=(int16_t)(pickup_random()%4096-2048);
        body->kind_data[0]=(uint8_t)pickup_random();
        const int32_t speed_scale=n%13==0?(int32_t)pickup_random():(int32_t)(pickup_random()%8+1);
        body->active=n%4==0?(int16_t)pickup_random():lives[pickup_random()%10];
        ShipHomingInputs steer={(int32_t)pickup_random(),(int32_t)pickup_random(),(int8_t)(n/3%4),(uint8_t)(n%5<2?0:pickup_random()|1),
                                speed_scale,(int32_t)(pickup_random()%8)};
        settings[8]=(uint8_t)steer.speed_mode;
        uint32_t random_state=(uint32_t)pickup_random()|(n%17==0?0:1u);
        const int32_t settle_life=n%9==0?(int32_t)pickup_random():(int32_t)(pickup_random()%200);
        const int16_t life_before=body->active; const uint8_t flags_before=body->kind_data[0];
        ShipHomingUpdate in={geometry_circuit,section_mode,list,steer,&spawn,&random_state,settle_life,homing_settle,settle,gte};
        ship_homing_update(body,&(const ShipWeapons){.homing=&in});
        const uint32_t update_code=body->callback==homing_settle?1:body->callback==update_pattern?0:2;
        word(update_code); word(body->notify==NULL?1:memcmp(&body->notify,&update_pattern,sizeof update_pattern)?2:0);
        word((uint16_t)body->active|(uint32_t)body->kind_data[0]<<16); word(geometry_section_id(body->section));
        for(unsigned i=0;i<9;++i) word((uint32_t)*fields[i]);
        word((uint16_t)body->angle_x|(uint32_t)(uint16_t)body->angle_y<<16);
        int32_t drift_pad; memcpy(&drift_pad,body->velocity_pad,sizeof drift_pad);
        const int32_t pads[]={body->dir[3],drift_pad,body->pos_pad};
        for(unsigned i=0;i<3;++i) assert((uint32_t)pads[i]==byte*0x01010101u);
        for(unsigned i=0;i<sizeof body->launch_heading;++i) assert(((const uint8_t *)body->launch_heading)[i]==byte);
        for(unsigned i=offsetof(CallbackRecord,angle_z); i<=offsetof(CallbackRecord,kind); ++i) assert(((const uint8_t *)body)[i]==byte);
        raw(records,48); raw(spawns,4*sizeof *spawns); word(random_state);
        word((uint32_t)settle->vx); word((uint32_t)settle->vy); word((uint32_t)settle->vz);
        capture_gte();
        assert((update_code==1)==((int16_t)(uint16_t)((uint32_t)(uint16_t)life_before-(uint32_t)(uint16_t)speed_scale)<=0));
        ++homing_update_calls; homing_settles+=update_code==1; ++homing_puffs[(flags_before>>2)&1];
    }
    assert(homing_settles && homing_puffs[0] && homing_puffs[1]);
}
/* 8014cfb8: random faces (normals with both halfword extremes, point
 * indices across the circuit), points near 0 or near the 32-bit wrap, and
 * scales at 0, +-1, odd, 4096 and both 32-bit extremes. Every Position byte
 * is captured, including the grid_spill halfword before target. */
static unsigned gate_grid_calls;
static void gate_grid_cases(void)
{
    static const int32_t scales[]={0,1,-1,3,4096,-4097,INT32_MAX,INT32_MIN,0x12345};
    static const int16_t normals[]={0,1,-1,4096,-4096,INT16_MAX,INT16_MIN};
    for(unsigned n=0;n<1800;++n) {
        const unsigned pattern=n&1;
        geometry_setup(n%3,n%24,pattern);
        static Position position_store; Position *position=&position_store;
        for(unsigned i=0;i<sizeof *position;++i) ((uint8_t *)position)[i]=(uint8_t)pickup_random();
        position->scale=n%3==0?(int32_t)pickup_random():scales[pickup_random()%9];
        for(unsigned i=0;i<128;++i) {
            int32_t *axes[]={&geometry_points[i].vx,&geometry_points[i].vy,&geometry_points[i].vz};
            for(unsigned axis=0;axis<3;++axis)
                *axes[axis]=n%5==0?(int32_t)(0x7fffc000u+pickup_random()%0x8000u):n%5==1?(int32_t)pickup_random():(int32_t)(pickup_random()%200001)-100000;
        }
        const unsigned index=pickup_random()%96;
        TrackFace *face=&geometry_faces[index];
        face->point[1]=(int16_t)(pickup_random()%128); face->point[2]=(int16_t)(pickup_random()%128);
        int16_t *components[]={&face->normal.vx,&face->normal.vy,&face->normal.vz};
        for(unsigned axis=0;axis<3;++axis) *components[axis]=n%4==0?normals[pickup_random()%7]:(int16_t)pickup_random();
        ship_gate_grid(position,geometry_circuit,face);
        _Static_assert(offsetof(Position,grid_spill)==0x4fa && offsetof(Position,target)==0x4fc,"retail layout");
        raw(position,sizeof *position);
        ++gate_grid_calls;
    }
}
/* 8014fa4c (with 8011ff10): every section and NULL, both edge directions,
 * random flagged-face layouts and point indices, points from realistic
 * coordinates to full 32-bit words (wrapping differences, products and
 * truncating divides), ring indices near and through the 255 wrap, and
 * random-state values including 0. The eight written records are captured
 * except the colour word's top byte, which retail leaves as uninitialised
 * stack; every other ring record must stay untouched. */
static unsigned wave_spray_calls, wave_spray_null, wave_spray_ahead, wave_spray_wraps;
static void wave_spray_cases(void)
{
    for(unsigned n=0;n<2400;++n) {
        const unsigned pattern=n&1, s=n%33;
        section_shape(pattern);
        for(unsigned i=0;i<CIRCUIT_FACES;++i) for(unsigned k=0;k<4;++k) circuit_faces[i].point[k]=(int16_t)(pickup_random()%CIRCUIT_POINTS);
        for(unsigned i=0;i<CIRCUIT_POINTS;++i) {
            int32_t *axes[]={&circuit_points[i].vx,&circuit_points[i].vy,&circuit_points[i].vz};
            for(unsigned a=0;a<3;++a) *axes[a]=n%6==0?(int32_t)pickup_random():(int32_t)(pickup_random()%400001)-200000;
        }
        const size_t retail_ring=offsetof(ShipEventStorage,records[256]);
        static ShipEventStorage ring_store; static uint8_t wave_store[0x60];
        ShipEventStorage *ring=&ring_store; uint8_t *wave=wave_store;
        ring_store.mask=255;
        for(unsigned i=0;i<retail_ring;++i) ((uint8_t *)ring)[i]=(uint8_t)pickup_random();
        for(unsigned i=0;i<0x60;++i) wave[i]=(uint8_t)pickup_random();
        const uint32_t index=n%23==0?(uint32_t)pickup_random():n%9==0?248+pickup_random()%8:pickup_random()%256;
        ring->index=index;
        uint32_t random_state=n%17==0?0:(uint32_t)pickup_random();
        static ShipEventStorage before; memcpy(&before,ring,retail_ring);
        const bool ahead=(wave[4]&0x40)!=0;
        ship_wave_spray(ring,&random_state,circuit,s<32?&sections[s]:NULL,ahead);
        word(ring->index); word(random_state);
        bool written[256]={false};
        if(s<32) for(unsigned k=1;k<=8;++k) written[(index+k)&255]=true;
        for(unsigned i=0;i<256;++i) {
            if(!written[i]) { assert(!memcmp(&ring->records[i],&before.records[i],sizeof ring->records[i])); continue; }
            uint8_t bytes[sizeof(EventRec48)]; memcpy(bytes,&ring->records[i],sizeof bytes);
            bytes[offsetof(EventRec48,src_word)+3]=0; raw(bytes,sizeof bytes);
        }
        capture_circuit();
        ++wave_spray_calls; wave_spray_null+=s==32; wave_spray_ahead+=s<32&&ahead; wave_spray_wraps+=s<32&&(index&255)>247;
    }
    assert(wave_spray_null && wave_spray_ahead && wave_spray_wraps);
}
/* View button 8011bbec over every flags state, pressed word, racer
 * type/mode, blend mode, DAT_8018ae94 state and installed camera handler;
 * racers name ships out of order and ships name other racers. */
static unsigned view_calls, view_installs[3];
static void view_reverse(ViewCamera *c,Racer *r) { (void)c; (void)r; abort(); }
static void view_chase(ViewCamera *c,Racer *r) { (void)c; (void)r; abort(); }
static void view_attached(ViewCamera *c,Racer *r) { (void)c; (void)r; abort(); }
static void view_alternate(ViewCamera *c,Racer *r) { (void)c; (void)r; abort(); }
static void view_other(ViewCamera *c,Racer *r) { (void)c; (void)r; abort(); }
static void view_toggle_cases(void)
{
    static const uint32_t addresses[]={0x800e9510,0x800e8e14,0x800ea760,0x800e913c,0x80001234};
    void (*const handlers[])(ViewCamera *,Racer *)={view_reverse,view_chase,view_attached,view_alternate,view_other};
    static const uint32_t states[]={0,4,0x10000,0x10004};
    static const uint32_t pressed_words[]={0xffffefffu,0x1000,0xffffffffu};
    static const uint8_t kinds[][2]={{0,0},{0,1},{1,0}};
    unsigned n=0;
    for(unsigned index=0;index<3;++index) for(unsigned st=0;st<4;++st) for(unsigned p=0;p<3;++p)
    for(unsigned k=0;k<3;++k) for(unsigned blend=0;blend<2;++blend) for(unsigned blocked=0;blocked<2;++blocked)
    for(unsigned h=0;h<5;++h) {
        control_reset(n&1);
        const unsigned target=(index+n)%3;
        racers[index].ship_index=(uint8_t)target;
        for(unsigned i=0;i<3;++i) {
            ships[i].ship_index=(uint8_t)((i+n/3)%3);
            racers[i].control_type=kinds[(k+i)%3][0]; racers[i].participant_enabled=kinds[(k+i)%3][1];
            const unsigned handler=i==index?h:(h+i)%5;
            racers[i].f39c=handlers[handler];
        }
        racers[ships[target].ship_index].control_type=kinds[k][0]; racers[ships[target].ship_index].participant_enabled=kinds[k][1];
        ships[target].flags=(ships[target].flags&~0x10004u)|states[st];
        params[0]=(int32_t)0x5a5a5a5a; params[1]=(int32_t)pressed_words[p];
        const int32_t blend_mode=blend?1:0, alternate_blocked=blocked?0x10000:0;
        Racer racers_before[3]; memcpy(racers_before,racers,sizeof racers_before);
        const ShipViewToggle in={racers,ships,blend_mode,alternate_blocked,view_reverse,view_chase,view_attached,view_alternate};
        const ControlState control={(uint32_t)params[0],(uint32_t)params[1],0,0,0,0,0};
        ship_view_toggle((int32_t)index,&control,&in);
        uint32_t installed[3];
        for(unsigned i=0;i<3;++i) {
            unsigned m=0; while(m<5 && racers[i].f39c!=handlers[m]) ++m;
            assert(m<5); installed[i]=addresses[m];
        }
        for(unsigned i=0;i<3;++i) {
            word(installed[i]);
            Racer a=racers[i]; a.f39c=racers_before[i].f39c;
            assert(!memcmp(&a,&racers_before[i],sizeof a));
            control_capture_ship(&ships[i]);
        }
        raw(params,16*sizeof *params); capture_gte();
        for(unsigned m=1;m<4;++m) view_installs[m-1]+=installed[index]==addresses[m] && racers_before[index].f39c!=racers[index].f39c;
        ++view_calls; ++n;
    }
    assert(view_installs[0] && view_installs[1] && view_installs[2]);
}
/* Off-track rescue handler 800ef810: thrust limits and both button paths,
 * timers at and around 500, section rings with no, sparse and dense flag-2
 * sections, targets near and far, every racer kind and viewed racer, and
 * wrapping positions, angles, speed scales and physics shifts. */
static unsigned rescue_calls, rescue_placements, rescue_steers, rescue_arrivals, rescue_clears, rescue_fallbacks;
static void rescue_player(void) { abort(); }
static void track_return_cases(void)
{
    static const int16_t thrusts[]={0,1,18,19,20,37,38,100,0x7fff,-1,-19,INT16_MIN};
    static const int16_t limits[]={0,19,100,200,0x7fff,-1,-200,INT16_MIN};
    static const uint8_t amounts[]={0,1,100,199,200,255};
    static const uint32_t buttons[]={0,2,0x4000,0x4002,0xffffbffdu,0xffffffffu};
    static const int32_t timers[]={500,500,500,499,501,0,-500,INT32_MAX};
    static const int32_t speed_scales[]={1,2,3,0,-1,INT32_MAX,INT32_MIN};
    static const int32_t shifts[]={0,1,2,3,31,32,-1,INT32_MAX};
    static const uint8_t kinds[][2]={{0,1},{0,0},{1,1},{0,2}};
    _Static_assert(sizeof(RacerResetBlock)==508,"pointer-free reset block");
    for(unsigned n=0;n<2400;++n) {
        const unsigned pattern=n&1, index=n%3, density=n/3%3;
        control_reset(pattern);
        static RacerResetBlock native_blocks[9]; RacerResetBlock *blocks=native_blocks;
#define SECTION_AT(k) (&sections[k])
        memset(blocks,pattern?0xa7:0x5b,9*sizeof *blocks);
        const bool wide=n%7==3;
        for(unsigned k=0;k<32;++k) {
            sections[k].prev=SECTION_AT((k+31)%32); sections[k].next=SECTION_AT((k+1)%32);
            sections[k].flags=(uint8_t)(pickup_random()&~2u);
            if(density==1 && pickup_random()%6==0) sections[k].flags|=2;
            if(density==2 && pickup_random()%2) sections[k].flags|=2;
            for(unsigned a=0;a<3;++a)
                sections[k].pos[a]=wide?(int32_t)pickup_random():(int32_t)(k*1500u+(uint32_t)(pickup_random()%4001)-2000u);
        }
        for(unsigned i=0;i<3;++i) {
            racers[i].engine_trail_bank=&blocks[3*i]; racers[i].wingtip_trail_0=&blocks[3*i+1]; racers[i].wingtip_trail_1=&blocks[3*i+2];
            const uint8_t *kind=kinds[pickup_random()%4];
            racers[i].control_type=kind[0]; racers[i].participant_enabled=kind[1];
            const unsigned k=pickup_random()%32;
            racers[i].target_section=SECTION_AT(k);
            for(unsigned a=0;a<3;++a) racers[i].target[a]=(int32_t)((uint32_t)sections[k].pos[a]+(uint32_t)(pickup_random()%2001)-1000u);
            Ship *ship=&ships[i];
            ship->handler=NULL;
            ship->section=SECTION_AT(pickup_random()%32);
            ship->flags=(uint32_t)pickup_random()&~0x11u;
            if(n%4!=1) ship->flags|=1;
            if(pickup_random()%2) ship->flags|=0x10;
            ship->timer=n%9==8?(int32_t)pickup_random():timers[pickup_random()%8];
            ship->thrust_scalar=n%11==0?(int16_t)pickup_random():thrusts[pickup_random()%12];
            ship->base_max_thrust=n%13==0?(int16_t)pickup_random():limits[pickup_random()%8];
            for(unsigned a=0;a<3;++a) { ship->angle[a]=(int16_t)pickup_random(); ship->rate[a]=(int16_t)pickup_random(); }
            ship->speed=(uint16_t)pickup_random();
            const unsigned near=pickup_random()%3;
            int32_t *axes[]={&ship->pos.vx,&ship->pos.vy,&ship->pos.vz}, *velocity[]={&ship->vel.vx,&ship->vel.vy,&ship->vel.vz};
            for(unsigned a=0;a<3;++a) {
                const int32_t base=ship->timer==500?sections[(geometry_section_id(ship->section)+pickup_random()%3)%32].pos[a]-(a==1?500:0):racers[i].target[a];
                *axes[a]=near==0?(int32_t)((uint32_t)base+(uint32_t)(pickup_random()%1201)-600u):
                         near==1?(int32_t)((uint32_t)base+(uint32_t)(pickup_random()%40001)-20000u):(int32_t)pickup_random();
                *velocity[a]=n%5==0?(int32_t)pickup_random():(int32_t)(pickup_random()%200001)-100000;
            }
        }
#undef SECTION_AT
        /* Forced edges for the called ship, past the timer-500 placement: a
         * next section straight along +z (ratan2 0) with angle[0] at the
         * rate wrap 2048 +-1, or an x-only offset (1064, 1067, 1070) whose
         * normalised step leaves a magnitude below 799, of 799 or of 801;
         * SquareRoot0 never returns 800. */
        if(n%8==2 || n%8==6) {
            Ship *ship=&ships[index]; Racer *racer=&racers[index];
            ship->timer=1000; ship->flags|=1;
            const unsigned k=geometry_section_id(racer->target_section);
            if(n%8==2) {
                static const int16_t edges[]={-2048,-2047,-2049,2048,2047,2049};
                sections[(k+1)%32].pos[0]=sections[k].pos[0];
                sections[(k+1)%32].pos[2]=(int32_t)((uint32_t)sections[k].pos[2]+3000u);
                ship->angle[0]=edges[n/8%6];
            } else {
                ship->pos=(VECTOR){(int32_t)((uint32_t)racer->target[0]+(uint32_t)(1064+3*(n/8%3))),racer->target[1],racer->target[2],ship->pos.pad};
            }
        }
        const uint32_t button=n%10==9?(uint32_t)pickup_random():buttons[pickup_random()%6];
        const uint8_t amount=n%12==11?(uint8_t)pickup_random():amounts[pickup_random()%6];
        const int32_t speed_scale=n%17==0?(int32_t)pickup_random():speed_scales[pickup_random()%7];
        const int32_t physics_shift=n%19==0?(int32_t)pickup_random():shifts[pickup_random()%8];
        const int32_t viewed=(int32_t)(pickup_random()%3);
        params[0]=(int32_t)button; params[1]=(int32_t)pickup_random(); params[2]=(int32_t)pickup_random();
        params[3]=(int32_t)pickup_random(); ((uint8_t *)params)[13]=amount;
        int32_t params_before[16]; memcpy(params_before,params,sizeof params_before);
        Racer racers_before[3]; memcpy(racers_before,racers,sizeof racers_before);
        Ship ship_before=ships[index];
        const ShipTrackReturn in={racers,gte,speed_scale,physics_shift,viewed,rescue_player};
        ControlState control; _Static_assert(sizeof control==16,"control words"); memcpy(&control,params,sizeof control);
        ship_track_return(ships,(int32_t)index,&control,&in);
        uint32_t handlers[3];
        for(unsigned i=0;i<3;++i) {
            assert(ships[i].handler==NULL || ships[i].handler==rescue_player);
            handlers[i]=ships[i].handler!=NULL; ships[i].handler=NULL;
        }
        assert(!memcmp(params,params_before,sizeof params_before));
        for(unsigned i=0;i<3;++i) {
            word(handlers[i]); control_capture_ship(&ships[i]);
            const Racer *r=&racers[i];
            word((uint32_t)r->target[0]); word((uint32_t)r->target[1]); word((uint32_t)r->target[2]);
            word(geometry_section_id(r->target_section));
            Racer a=*r; memcpy(a.target,racers_before[i].target,sizeof a.target); a.target_section=racers_before[i].target_section;
            assert(!memcmp(&a,&racers_before[i],sizeof a));
        }
        raw(blocks,9*sizeof *blocks); capture_gte();
        ++rescue_calls;
        if(ship_before.timer==500) {
            ++rescue_placements;
            unsigned k=(geometry_section_id(ship_before.section)+29)%32, tested=0;
            while(!(sections[k].flags&2) && tested<9) { k=(k+1)%32; ++tested; }
            rescue_fallbacks+=!(sections[k].flags&2);
        }
        rescue_steers+=(ship_before.flags&1)!=0; rescue_arrivals+=handlers[index];
        rescue_clears+=racers[index].control_type==0 && racers[index].participant_enabled==1;
    }
    assert(rescue_placements && rescue_steers && rescue_arrivals && rescue_clears && rescue_fallbacks);
}
/* 800f2ff4 closes the established capture prefix. The retail machine
 * still has no native/HAL registrations: its nested blend, SDK and section
 * searches execute the EXE. Only real previous-handler identities are decoded.
 * Invalid route/view indices and undefined route position modes are not inputs;
 * all divisions have nonzero, nontrapping divisors and both route outputs exist. */
static unsigned update_calls, update_attached, update_global, update_walk[2], update_branch;
static ShipCameraBlend update_blend;
static ShipCameraUpdate update_state;
static ShipCircuitResources update_resources;
static ShipSoundGeometry update_sound;
#define update_tracking update_sound.tracking
static const int32_t update_clocks[][2]={
    {195,0},{196,0},{0,-1},{INT32_MIN,0},{INT32_MIN,INT32_MAX},
    {INT32_MAX,INT32_MIN},{INT32_MIN+195,INT32_MIN},{INT32_MIN+196,INT32_MIN},
    {0,INT32_MIN},{-1,0}
};
static void update_setup(unsigned variant)
{
    unsigned pattern=variant&1,style=12+(variant%4);
    geometry_setup(variant%3,style,pattern);
    for(unsigned i=0;i<32;++i) {
        sections[i].pos[0]=(int32_t)i*1000-15000;
        sections[i].pos[1]=(int32_t)i*50-700;
        sections[i].pos[2]=(int32_t)i*700-10000;
        sections[i].route=(int16_t)(i%3); sections[i].flags=i==1?16:0;
        sections[i].objects=NULL;
        for(unsigned j=0;j<3;++j) sections[i].visibility_lists[j]=NULL;
    }
    sections[19].flags=sections[23].flags=(uint8_t)((style&1?4:0)|(style&2?8:0));
    for(unsigned i=0;i<3;++i) {
        unsigned at=3+i;
        ships[i].pos=(VECTOR){sections[at].pos[0]+37,sections[at].pos[1]-55,sections[at].pos[2]+71,0x63637373};
        ships[i].ship_index=(uint8_t)((i+1)%3); ships[i].timer=(int32_t)(variant%4)*150-1;
        ships[i].dir[0]=4096; ships[i].dir[1]=0; ships[i].dir[2]=0;
        ships[i].lateral_x=0; ships[i].lateral_y=0; ships[i].lateral_z=4096;
        ships[i].up_axis[0]=0; ships[i].up_axis[1]=4096; ships[i].up_axis[2]=0;
        for(unsigned a=0;a<3;++a) ships[i].angle[a]=angles[(variant+i*3+a*5)%15];
        ships[i].last_section=&sections[30-i];
        Racer *r=&racers[i];
        r->ship_index=(uint8_t)((i+variant)%3);
        r->engine_trail_bank=NULL; r->wingtip_trail_0=NULL; r->wingtip_trail_1=NULL; r->drawenv_page_0=NULL;
        r->drawenv_page_1=NULL; r->saved_f39c=NULL;
        r->recording.bits=NULL; r->remote.bits=NULL; r->droid.section=NULL; r->droid.handler=NULL; r->droid_model=NULL;
        r->f39c=NULL;
        r->target_section=&sections[27-i];
        r->camera_left=513+(int16_t)i; r->camera_right=257+(int16_t)i;
    }
    /* Terminating chains, defined positions and positive duration keep every
     * route output initialized, including the retained fixed-second route. */
    for(unsigned i=0;i<8;++i) {
        CircuitEntry *e=&entries[i];
        e->position_mode=(int16_t)((int)(variant%3)-1);
        e->position_x=sections[19+i%5].pos[0]; e->position_y=sections[19+i%5].pos[1]; e->position_z=sections[19+i%5].pos[2];
        e->duration=64; e->next_index=i%4==3?-1:(int32_t)i+1;
        e->blend=(int16_t)(64+i*9); e->pull=variant%4==3?(int16_t)(i*7):0;
        e->distance=(int16_t)(variant%15==0?INT16_MAX:variant%15==1?INT16_MIN:(int)i*113-300);
        e->forward_offset=(int32_t)i*11; e->lateral_offset=(int32_t)i*7-21; e->vertical_offset=(int32_t)i*13-17;
        e->viewport_width.word=i&1?513:512; e->viewport_height.word=i&1?257:256;
    }
    config->route_camera_gate=1; config->entry_b_mode=variant&1?2:0;
    for(unsigned i=0;i<3;++i) config->route_mode[i]=(int16_t)((int)i-1);
    for(unsigned v=0;v<CIRCUIT_VIEW_COUNT;++v) {
        CircuitView *cv=&config->view[v]; cv->mode=(int32_t)((variant+v)%2);
        cv->section=&sections[(variant+v)%3];
        cv->entry_a=(int32_t)(v%2)*4; cv->entry_b=(int32_t)(v%2)*4+1;
        cv->param_a=3; cv->param_b=5; cv->route_duration=37; cv->limit=0;
    }
    route.entries=entries; route.entry=&entries[2]; route.entry_index=&config->view[0].entry_b;
    route.views=config->view; route.racers=racers; route.entry_b_mode=config->entry_b_mode;
    route.class_width=512; route.class_height=256;
    memset(&route.trace,pattern?0xa7:0x5b,sizeof route.trace);
    config->entry_index=(int32_t *)route.entry_index; config->entry=(CircuitEntry *)route.entry;
    update_sound.racers=racers; update_sound.ships=ships;
    for(unsigned column=0;column<2;++column) {
        unsigned handler=(variant+column)%3;
        update_tracking[column].changed=column?-1:2; update_tracking[column].camera_mode=(int16_t)(column-1);
        update_tracking[column].previous_handler=handler==0?NULL:handler==1?replay_moving:replay_select;
        update_tracking[column].previous_position[0]=(int32_t)(0x80060017u+variant*17u+column);
        update_tracking[column].previous_position[1]=(int32_t)(0xfedcba98u-variant*31u-column);
        update_tracking[column].previous_position[2]=(int32_t)(0x12345678u+variant*7u+column);
        update_tracking[column].previous_position_tail=0x89abcdefu^variant*0x10903u^column;
    }
    update_blend=(ShipCameraBlend){.route=&route,.ships=ships,.selected=(int32_t)((variant/3)%3),
        .clock=195,.blend_mode=(int32_t)(variant%3),.replay=(uint8_t)((variant/3)%3),
        .held={4321,-501,3456},.blend_flag=pattern?7:-1};
    memset(&update_resources,0,sizeof update_resources); update_resources.circuit=*geometry_circuit;
    update_state=(ShipCameraUpdate){.blend=&update_blend,.circuit=&update_resources,
        .tracking=update_tracking,
        .route_modes=config->route_mode,.route_count=3,.enabled=1,
        .section_mode=(int32_t[]){0,1,-1,2}[(variant/3)%4]};
    camera->section=&sections[update_state.section_mode==1?9:3];
}
/* Full retail scalar layout, with native-width pointer slots represented by
 * their actual owner identities. No padding or host address bits enter output. */
static void update_capture_racer(const Racer *r)
{
    raw(r,5); fill(3); raw((const uint8_t *)r+8,0x4c-8);
    assert(!r->engine_trail_bank && !r->wingtip_trail_0 && !r->wingtip_trail_1);
    word(0); word(0); word(0); raw(&r->destroyed,2); fill(0x8a);
    assert(!r->drawenv_page_0); word(0);
    assert(!r->drawenv_page_1);
    word(0); raw(&r->geom_offset_x,8); fill(4); raw(&r->rival_arrow_frame,12); fill(4);
    raw(&r->route_icon_running,16); raw(&r->recording.rng_seed,0x200-0x118);
    assert(!r->recording.bits); word(0);
    raw(&r->remote.rng_seed,0x2ec-0x204); assert(!r->remote.bits); word(0);
    assert(!r->droid.section); word(0);
    fill(4);
    raw(&r->droid.pos,offsetof(ShipDroid,turn)+sizeof r->droid.turn - offsetof(ShipDroid,pos));
    fill(4); raw(&r->droid.timer,2); fill(2);
    assert(!r->droid.handler); word(0);
    raw(&r->droid.state,1); fill(1); raw(&r->droid.height,2); assert(!r->droid_model); word(0);
    raw(&r->checkpoint_time_remaining,0x366-0x344); fill(2);
    assert(r->camera==camera && r->camera_transform==object);
    word(0); word(0); raw(&r->camera_left,4); fill(12); raw(&r->lap_banner_timer,2); fill(2);
    raw(r->target,0x394-0x384); word(geometry_section_id(r->target_section));
    word((uint32_t)r->pickup_blink_timer); assert(!r->f39c); word(0);
    assert(!r->saved_f39c);
    word(0);
}
static void update_capture_backing(void)
{
    raw(config,0x50);
    assert(config->entry_index==&config->view[0].entry_b && config->entry==entries+2);
    assert(route.entry_index==&config->view[0].entry_b && route.entry==entries+2);
    word(1); word(2); raw(config->unknown_58,sizeof config->unknown_58);
    for(unsigned v=0;v<CIRCUIT_VIEW_COUNT;++v) {
        raw(config->route_number_bytes[v],sizeof config->route_number_bytes[v]);
        const CircuitView *cv=&config->view[v]; word((uint32_t)cv->mode); word(geometry_section_id(cv->section));
        raw(cv->retail_second_section,sizeof cv->retail_second_section); raw(&cv->entry_a,24); raw(cv->unknown_24,sizeof cv->unknown_24);
    }
    raw(config->unknown_660,sizeof config->unknown_660);
    raw(config->retail_start_section,sizeof config->retail_start_section);
    raw(config->retail_start_section_alias,sizeof config->retail_start_section_alias);
    raw(&config->start_route,sizeof config->start_route); raw(config->route_mode,sizeof config->route_mode);
    raw(entries,8*sizeof *entries); raw(params,16*sizeof *params);
    for(unsigned i=0;i<32;++i) {
        const Section *s=&sections[i]; word(s->visibility_stamp);
        word(s->branch?geometry_section_id(s->branch):UINT32_MAX);
        word(geometry_section_id(s->prev)); word(geometry_section_id(s->next)); raw(s->pos,sizeof s->pos);
        assert(!s->objects); word(0);
        for(unsigned j=0;j<3;++j) { assert(!s->visibility_lists[j]); word(0); }
        raw(s->visibility_counts,20);
    }
    raw(geometry_faces,96*sizeof *geometry_faces); raw(geometry_points,128*sizeof *geometry_points);
    word((uint32_t)geometry_circuit->point_count); word((uint32_t)geometry_circuit->face_count); word((uint32_t)geometry_circuit->section_count);
    assert(geometry_circuit->points==geometry_points && geometry_circuit->faces==geometry_faces && geometry_circuit->sections==sections);
    word(0); word(0); word(0); raw(&geometry_circuit->retail_triangle_groups,16);
    for(unsigned column=0;column<2;++column) {
        word((uint32_t)(int32_t)update_tracking[column].changed); word((uint32_t)(int32_t)update_tracking[column].camera_mode);
        void (*handler)(ViewCamera *,Racer *)=update_tracking[column].previous_handler;
        assert(handler==NULL || handler==replay_moving || handler==replay_select);
        word(handler==NULL?0:handler==replay_moving?1:2);
        for(unsigned a=0;a<3;++a) word((uint32_t)update_tracking[column].previous_position[a]);
        word(update_tracking[column].previous_position_tail);
    }
    for(unsigned i=0;i<3;++i) word((uint32_t)update_blend.held[i]);
    word((uint32_t)update_blend.blend_flag);
    word((uint32_t)update_state.enabled); word((uint32_t)update_state.section_mode);
    word((uint32_t)update_blend.selected); word((uint32_t)update_blend.clock);
    word((uint32_t)update_blend.blend_mode); word(update_blend.replay);
    raw(&route.trace,sizeof route.trace);
}
static void update_capture(void)
{
    capture_camera();
    for(unsigned i=0;i<3;++i) { update_capture_racer(&racers[i]); assert(!ships[i].handler); word(0); control_capture_ship(&ships[i]); }
    update_capture_backing();
}
static void update_call(unsigned row)
{
    const unsigned source=racers[row].ship_index,column=source!=(unsigned)update_blend.selected;
    int32_t difference=(int32_t)((uint32_t)update_blend.clock-(uint32_t)config->view[0].limit);
    int32_t mode=!update_state.enabled?-1:!racers[row].destroyed &&
        (config->view[0].limit==-1 || difference<196) && config->view[0].mode==1?0:
        config->route_mode[sections[geometry_section_id(ships[source].section)].route];
    int16_t previous=update_tracking[column].camera_mode,changed=update_tracking[column].changed;
    Ship ships_before[3]; Racer racers_before[3]; Section sections_before[32]; CircuitEntry entries_before[8];
    TrackFace faces_before[96]; TrackPoint points_before[128]; CircuitConfig config_before; Circuit circuit_before=*geometry_circuit;
    ShipCameraUpdate state_before=update_state; ShipCameraBlend blend_before=update_blend; ShipCameraRoute route_before=route;
    ShipCircuitResources resources_before=update_resources;
    int32_t params_before[16]; memcpy(params_before,params,sizeof params_before);
    ShipSoundTracking history_before[2];
    memcpy(history_before,update_tracking,sizeof history_before); memcpy(ships_before,ships,sizeof ships_before);
    memcpy(racers_before,racers,sizeof racers_before); memcpy(sections_before,sections,sizeof sections_before);
    memcpy(entries_before,entries,sizeof entries_before); memcpy(faces_before,geometry_faces,sizeof faces_before);
    memcpy(points_before,geometry_points,sizeof points_before); memcpy(&config_before,config,sizeof config_before);
    config->route_camera_gate=update_state.enabled; config_before.route_camera_gate=config->route_camera_gate;
    ship_camera_update(&update_state,camera,&racers[row],gte);
    assert(update_tracking[column].camera_mode==mode && update_tracking[column].changed==(previous==mode?changed:1));
    history_before[column].changed=update_tracking[column].changed; history_before[column].camera_mode=update_tracking[column].camera_mode;
    assert(!memcmp(history_before,update_tracking,sizeof history_before));
    assert(!memcmp(ships_before,ships,sizeof ships_before) && !memcmp(sections_before,sections,sizeof sections_before));
    assert(!memcmp(entries_before,entries,sizeof entries_before) && !memcmp(faces_before,geometry_faces,sizeof faces_before));
    assert(!memcmp(points_before,geometry_points,sizeof points_before) && !memcmp(&circuit_before,geometry_circuit,sizeof circuit_before));
    assert(!memcmp(params_before,params,sizeof params_before));
    assert(!memcmp(&state_before,&update_state,sizeof state_before) && !memcmp(&resources_before,&update_resources,sizeof resources_before));
    for(unsigned v=0;v<CIRCUIT_VIEW_COUNT;++v) config_before.view[v].limit=config->view[v].limit;
    assert(!memcmp(&config_before,config,sizeof config_before));
    for(unsigned i=0;i<3;++i) {
        if(mode!=-1 && i==ships[source].ship_index) {
            racers_before[i].camera_left=racers[i].camera_left; racers_before[i].camera_right=racers[i].camera_right;
        }
        assert(!memcmp(&racers_before[i],&racers[i],sizeof racers[i]));
    }
    memcpy(blend_before.held,update_blend.held,sizeof blend_before.held); blend_before.blend_flag=update_blend.blend_flag;
    assert(!memcmp(&blend_before,&update_blend,sizeof blend_before));
    route_before.trace=route.trace; assert(!memcmp(&route_before,&route,sizeof route_before));
    if(mode==-1) { assert(camera->section==ships[source].section); ++update_attached; }
    else if(update_tracking[column].changed) ++update_global;
    else { ++update_walk[update_state.section_mode==1]; update_branch+=geometry_section_id(camera->section)>=19; }
    update_capture(); ++update_calls;
}
static void update_cases(void)
{
    static const int32_t enabled[]={0,1,-3};
    static const uint8_t destroyed[]={0,1,255};
    static const int16_t retained[]={0,1,-1,2};
    unsigned variant=0;
    for(unsigned e=0;e<3;++e) for(unsigned d=0;d<3;++d) for(unsigned t=0;t<10;++t)
    for(unsigned v=0;v<2;++v) for(unsigned m=0;m<3;++m) for(unsigned c=0;c<4;++c) for(unsigned equal=0;equal<2;++equal) {
        update_setup(variant);
        unsigned row=(variant/9)%3,source=(variant/2)%3;
        racers[row].ship_index=(uint8_t)source; racers[row].destroyed=destroyed[d];
        update_blend.selected=(int32_t)((variant/6)%3); update_state.enabled=enabled[e];
        update_blend.clock=update_clocks[t][0]; config->view[0].limit=update_clocks[t][1]; config->view[0].mode=(int32_t)v;
        config->route_mode[geometry_section_id(ships[source].section)%3]=(int16_t)((int)m-1);
        int32_t mode=!enabled[e]?-1:!destroyed[d] && (update_clocks[t][1]==-1 ||
            (int32_t)((uint32_t)update_clocks[t][0]-(uint32_t)update_clocks[t][1])<196) && v==1?0:(int32_t)m-1;
        unsigned column=source!=(unsigned)update_blend.selected;
        update_tracking[column].changed=retained[c]; update_tracking[column].camera_mode=(int16_t)(equal?mode:mode==1?0:1);
        update_call(row); ++variant;
    }
    /* Shipped route modes select all 32 views, not just the two sound columns.
     * Exercise upper views with both route/range modes and retained tracking;
     * update_call also checks exact entry selection and section identities. */
    static const unsigned upper_views[]={2,CIRCUIT_VIEW_COUNT-1};
    for(unsigned v=0;v<sizeof upper_views/sizeof *upper_views;++v)
    for(unsigned mode=0;mode<2;++mode) for(unsigned blend=0;blend<3;++blend)
    for(unsigned changed=0;changed<2;++changed) {
        update_setup(variant++);
        unsigned row=variant%3,source=racers[row].ship_index,view=upper_views[v];
        unsigned column=source!=(unsigned)update_blend.selected;
        update_state.enabled=1; racers[row].destroyed=255;
        for(unsigned unused=0;unused<CIRCUIT_VIEW_COUNT;++unused)
            if(unused!=view)config->view[unused].entry_a=config->view[unused].entry_b=-1;
        config->view[0].mode=0;
        config->route_mode[sections[geometry_section_id(ships[source].section)].route]=(int16_t)view;
        config->view[view].mode=(int32_t)mode; config->view[view].limit=-1;
        update_blend.blend_mode=(int32_t)blend;
        update_tracking[column].camera_mode=(int16_t)view;
        update_tracking[column].changed=(int16_t)changed;
        update_call(row);
    }
    /* Reuse every owner across calls: attached -> timed -> route 1 ->
     * continuing search -> disabled -> route -1 -> routed -> selected switch.
     * No reset of camera, tracking, held position, viewport, limit or GTE. */
    for(unsigned sequence=0;sequence<48;++sequence) {
        update_setup(sequence); unsigned row=sequence%3,source=racers[row].ship_index;
        for(unsigned step=0;step<8;++step) {
            update_state.enabled=step==0 || step==4?0:step&1?-7:1;
            racers[row].destroyed=(uint8_t)(step==2?255:0);
            config->view[0].mode=step==1?1:0;
            if(step==1) config->view[0].limit=-1;
            update_blend.clock=step>=2?391+(int32_t)step-2:195;
            config->route_mode[sections[geometry_section_id(ships[source].section)].route]=(int16_t)(step==5?-1:step==2?1:(int)(step%2));
            if(step==3) update_tracking[source!=(unsigned)update_blend.selected].changed=0;
            if(step==7) update_blend.selected=(int32_t)((source+1)%3);
            update_call(row);
        }
    }
    /* Wrapped full-word coordinates with small relative deltas, and large
     * but nontrapping x/z deltas. Avoid INT_MIN SDK abs/div and negative sqrt. */
    for(unsigned extreme=0;extreme<24;++extreme) {
        update_setup(extreme); unsigned row=extreme%3,source=racers[row].ship_index;
        update_state.enabled=1; racers[row].destroyed=255; config->view[0].mode=0;
        config->route_mode[sections[geometry_section_id(ships[source].section)].route]=0;
        config->view[0].section=ships[source].section;
        update_blend.blend_mode=0; update_blend.replay=1; config->view[0].limit=0;
        for(unsigned i=0;i<8;++i) { entries[i].position_mode=1; entries[i].pull=0; entries[i].forward_offset=0; entries[i].lateral_offset=0; entries[i].vertical_offset=0; }
        if(extreme<12) {
            for(unsigned i=0;i<32;++i) for(unsigned a=0;a<3;++a) sections[i].pos[a]=(int32_t)((uint32_t)sections[i].pos[a]+0x7fffff00u);
            ships[source].pos=(VECTOR){sections[3+source].pos[0],sections[3+source].pos[1],sections[3+source].pos[2],0x63637373};
            for(unsigned i=0;i<8;++i) {
                entries[i].position_x=(int32_t)((uint32_t)entries[i].position_x+0x7fffff00u);
                entries[i].position_y=(int32_t)((uint32_t)entries[i].position_y+0x7fffff00u);
                entries[i].position_z=(int32_t)((uint32_t)entries[i].position_z+0x7fffff00u);
            }
            update_blend.held[0]=INT32_MAX-1023; update_blend.held[1]=INT32_MIN+1025; update_blend.held[2]=INT32_MAX-2047;
        } else {
            update_blend.held[0]=(extreme&1)?100003:-100003;
            update_blend.held[1]=(extreme&2)?2001:-2001; update_blend.held[2]=(extreme&4)?100007:-100007;
        }
        update_tracking[source!=(unsigned)update_blend.selected].changed=retained[extreme%4];
        update_tracking[source!=(unsigned)update_blend.selected].camera_mode=0;
        update_call(row);
    }
    assert(update_attached && update_global && update_walk[0] && update_walk[1] && update_branch);
}
/* These two source-camera oracles append to the entire existing stream. The
 * retail EXE runs both entry points and every nested callee without bindings.
 * In particular no projection result, SDK register or alternate body is faked. */
static unsigned player_calls, player_walk[2], player_branch, player_history_wraps;
static unsigned countdown_camera_calls, countdown_global, countdown_walk[2], countdown_installs[3], countdown_retained;
static ShipCameraStart player_start;
static uint8_t *player_settings;
static void player_bound(ViewCamera *c,Racer *r)
{
    ship_camera_player(c,r,ships,player_start.section_mode,gte);
}
static void player_attached(ViewCamera *c,Racer *r)
{
    ship_camera_attached(c,r,ships);
}
static void countdown_bound(ViewCamera *c,Racer *r)
{
    ship_camera_countdown(&player_start,c,r,gte);
}
static void (*const player_handlers[])(ViewCamera *,Racer *)={NULL,replay_moving,player_bound,player_attached,frame_alternate,countdown_bound};
static const uint32_t player_addresses[]={0,0x800e9cb4,0x800e8e14,0x800ea760,0x800e913c,0x800e98cc};
static uint32_t player_handler_id(void (*handler)(ViewCamera *,Racer *))
{
    for(unsigned i=0;i<6;++i) {
        if(handler==player_handlers[i]) return player_addresses[i];
    }
    abort();
}
static void player_set_handlers(Racer *r,unsigned current,unsigned saved)
{
    r->f39c=player_handlers[current]; r->saved_f39c=player_handlers[saved];
}
static void player_capture(void)
{
    capture_camera();
    for(unsigned i=0;i<3;++i) {
        /* Reuse the complete scalar owner codec, not a native struct dump.
         * Only this local copy has its callback slots cleared; their original
         * semantic identities are serialized separately, including saved. */
        Racer copy=racers[i]; copy.f39c=NULL; copy.saved_f39c=NULL;
        update_capture_racer(&copy);
        word(player_handler_id(racers[i].f39c)); word(player_handler_id(racers[i].saved_f39c));
        assert(!ships[i].handler); word(0); control_capture_ship(&ships[i]);
    }
    update_capture_backing();
    raw(player_settings,0x100);
    word((uint32_t)player_start.mode); word((uint32_t)player_start.section_mode);
    word((uint32_t)player_start.alternate_blocked); word(player_start.view);
}
static void player_setup(unsigned variant,unsigned style,int32_t walk)
{
    update_setup(variant);
    static const uint32_t bases[]={0,0x7ffff000u,0x80000080u};
    uint32_t base=bases[(variant/3)%3];
    for(unsigned i=0;i<32;++i) {
        sections[i].pos[0]=(int32_t)(base+i*997u-15000u);
        sections[i].pos[1]=(int32_t)(base+i*53u-700u);
        sections[i].pos[2]=(int32_t)(base+i*701u-10000u);
        sections[i].flags=0;
        sections[i].branch=NULL;
    }
    style%=8;
    if(style!=0 && style!=6) {
        sections[2].branch=&sections[23]; sections[5].branch=&sections[19];
        sections[19].flags=(style==2 || style==4?4:0)|(style>=3 && style<=5?8:0);
        sections[1].flags=style>=5?16:0;
    }
    static const int32_t directions[][3]={{4097,-1001,2027},{-4097,3071,-2051},{17,-33,63},{-1,7,-9}};
    static const int32_t histories[]={INT32_MAX,INT32_MIN,-1,0,1,INT32_MAX-1,INT32_MIN+1};
    for(unsigned i=0;i<3;++i) {
        unsigned at=style==0?3+i:style==6?19+i:style==2 || style==4?17+i:20+i;
        ships[i].pos=(VECTOR){(int32_t)((uint32_t)sections[at].pos[0]+37u+i*11u),
            (int32_t)((uint32_t)sections[at].pos[1]-555u-i*13u),
            (int32_t)((uint32_t)sections[at].pos[2]+71u+i*17u),0x63637373};
        for(unsigned a=0;a<3;++a) {
            ships[i].dir[a]=directions[(variant+i)%4][a];
            ships[i].angle[a]=angles[(variant+i*3+a*5)%15];
        }
        racers[i].camera_sink=histories[(variant+i)%7];
        player_set_handlers(&racers[i],(variant+i)%6,(variant+i+3)%6);
    }
    static const int16_t lags[]={INT16_MIN,INT16_MAX,-32767,32766,-7,-1,0,1,7,8,-8,12345};
    for(unsigned a=0;a<3;++a) camera->lag[a]=lags[(variant+a*4)%12];
    camera->rot[2]=(int16_t)(variant&1?32767:-30001);
    camera->section=&sections[walk==1?9:3];
    static uint8_t settings[0x100]; player_settings=settings;
    for(unsigned i=0;i<0x100;++i) player_settings[i]=(uint8_t)(variant*13u+i*29u);
    player_start=(ShipCameraStart){.ships=ships,.circuit=&update_resources,.mode=1,.section_mode=walk,
        .alternate_blocked=0,.view=player_settings[0x2a]
        /* Existing alternate identity aborts if invoked: 800e98cc only
         * installs it, and this oracle does not claim an alternate body. */
        ,.attached=player_attached,.player=player_bound,.alternate=frame_alternate
    };
}
static void player_call(unsigned row,unsigned countdown)
{
    unsigned source=racers[row].ship_index;
    Racer racer_before[3]; Ship ship_before[3]; Section section_before[32];
    TrackFace face_before[96]; TrackPoint point_before[128]; CircuitEntry entry_before[8];
    CircuitConfig config_before=*config; Circuit circuit_before=*geometry_circuit;
    ShipCircuitResources resources_before=update_resources; ShipCameraStart state_before=player_start;
    ShipCameraUpdate update_before=update_state; ShipCameraBlend blend_before=update_blend; ShipCameraRoute route_before=route;
    uint8_t settings_before[0x100]; int32_t params_before[16];
    ViewCamera camera_before=*camera;
    memcpy(racer_before,racers,sizeof racer_before); memcpy(ship_before,ships,sizeof ship_before);
    memcpy(section_before,sections,sizeof section_before); memcpy(face_before,geometry_faces,sizeof face_before);
    memcpy(point_before,geometry_points,sizeof point_before); memcpy(entry_before,entries,sizeof entry_before);
    memcpy(settings_before,player_settings,sizeof settings_before); memcpy(params_before,params,sizeof params_before);
    if(countdown) ship_camera_countdown(&player_start,camera,&racers[row],gte);
    else ship_camera_player(camera,&racers[row],ships,player_start.section_mode,gte);
    for(unsigned i=0;i<3;++i) {
        if(countdown && i==row) racer_before[i].f39c=racers[i].f39c;
        if(!countdown && i==row) racer_before[i].camera_sink=racers[i].camera_sink;
        if(countdown && i==source) ship_before[i].flags=ships[i].flags;
    }
    assert(!memcmp(racer_before,racers,sizeof racer_before) && !memcmp(ship_before,ships,sizeof ship_before));
    assert(!memcmp(section_before,sections,sizeof section_before) && !memcmp(face_before,geometry_faces,sizeof face_before));
    assert(!memcmp(point_before,geometry_points,sizeof point_before) && !memcmp(entry_before,entries,sizeof entry_before));
    assert(!memcmp(&config_before,config,sizeof config_before) && !memcmp(&circuit_before,geometry_circuit,sizeof circuit_before));
    assert(!memcmp(&resources_before,&update_resources,sizeof resources_before) && !memcmp(&state_before,&player_start,sizeof state_before));
    assert(!memcmp(&update_before,&update_state,sizeof update_before) && !memcmp(&blend_before,&update_blend,sizeof blend_before));
    assert(!memcmp(&route_before,&route,sizeof route_before) && !memcmp(params_before,params,sizeof params_before));
    assert(!memcmp(settings_before,player_settings,sizeof settings_before));
    if(countdown) {
        assert(!memcmp(camera_before.lag,camera->lag,sizeof camera->lag));
        assert(camera_before.rot[2]==camera->rot[2]);
        if(camera_before.flag_1c) { assert(!camera->flag_1c); ++countdown_global; }
        else ++countdown_walk[player_start.section_mode==1];
        if((ships[source].timer>>1)-100<4) {
            uint32_t handler=player_handler_id(racers[row].f39c);
            assert(handler==0x800ea760 || handler==0x800e8e14 || handler==0x800e913c);
            ++countdown_installs[handler==0x800ea760?0:handler==0x800e8e14?1:2];
        } else ++countdown_retained;
        ++countdown_camera_calls;
    } else {
        assert(camera->flag_1c==camera_before.flag_1c && camera->rot[2]==0);
        ++player_walk[player_start.section_mode==1];
        player_branch+=geometry_section_id(camera->section)>=15;
        ++player_calls;
    }
    word(row); word(source); word(countdown);
    player_capture();
}
static void player_cases(void)
{
    static const int32_t walks[]={0,1,-7,2};
    unsigned variant=0;
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned source=0;source<3;++source)
    for(unsigned row=0;row<3;++row) for(unsigned walk=0;walk<4;++walk) for(unsigned style=0;style<12;++style) {
        player_setup(variant*2+pattern,style,walks[walk]); racers[row].ship_index=(uint8_t)source;
        camera->flag_1c=(uint8_t[]){0,1,255}[variant%3];
        for(unsigned step=0;step<4;++step) {
            if(step==2) racers[row].ship_index=(uint8_t)((source+1)%3);
            Ship *ship=&ships[racers[row].ship_index];
            int32_t history=racers[row].camera_sink;
            player_call(row,0);
            player_history_wraps+=history>0 && racers[row].camera_sink<0;
            ship->pos.vx=(int32_t)((uint32_t)ship->pos.vx+17u);
            ship->pos.vy=(int32_t)((uint32_t)ship->pos.vy-3u);
            ship->pos.vz=(int32_t)((uint32_t)ship->pos.vz+11u);
            ship->angle[0]=(int16_t)((uint16_t)ship->angle[0]+337u);
            ship->angle[1]=(int16_t)((uint16_t)ship->angle[1]-513u);
        }
        ++variant;
    }
    assert(player_calls==3456 && player_walk[0] && player_walk[1] && player_branch && player_history_wraps);
}
static void countdown_cases(void)
{
    static const int32_t modes[]={1,0,-7};
    static const int32_t walks[]={0,1,-7,2};
    static const int32_t timers[]={INT32_MIN,INT32_MIN+1,-1001,-2,-1,0,198,199,200,201,206,207,208,209,INT32_MAX-1,INT32_MAX,399,400,401};
    static const uint8_t views[]={0,1,2,253};
    static const int32_t blocked[]={0,1,-7};
    unsigned variant=0;
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned source=0;source<3;++source)
    for(unsigned mode=0;mode<3;++mode) for(unsigned view=0;view<4;++view)
    for(unsigned block=0;block<3;++block) for(unsigned t=0;t<19;++t) {
        unsigned row=(source+t+block)%3;
        player_setup(variant*2+pattern,variant%8,walks[(t+view+block)%4]);
        racers[row].ship_index=(uint8_t)source;
        camera->flag_1c=(uint8_t[]){0,1,255}[(t+view+pattern)%3];
        player_start.mode=modes[mode]; player_start.view=views[view]; player_settings[0x2a]=views[view];
        player_start.alternate_blocked=blocked[block]; ships[source].timer=timers[t];
        /* Initial and continuing calls reuse every owner. The exact 208 gate
         * retains the previously selected identity; 206 then changes source,
         * view and four/ten-link mode without resetting camera history. */
        player_call(row,1);
        ships[source].timer=208; player_call(row,1);
        unsigned next=(source+1)%3; racers[row].ship_index=(uint8_t)next;
        ships[next].timer=206; player_start.mode=modes[mode]==1?-7:1;
        player_start.view=views[(view+1)%4]; player_settings[0x2a]=player_start.view;
        player_start.alternate_blocked=block==0?-7:0;
        player_start.section_mode=walks[(t+view+block+1)%4];
        player_call(row,1);
        ++variant;
    }
    assert(countdown_camera_calls==12312 && countdown_global && countdown_walk[0] && countdown_walk[1]);
    assert(countdown_installs[0] && countdown_installs[1] && countdown_installs[2] && countdown_retained);
}
/* Finish points run strictly after the complete player/countdown prefix.
 * The byte owner includes the real shared league offsets, not separate score
 * arrays: round 0..255 can overwrite retained league metadata and prior rounds.
 * The EXE and every nested placement/classification/GTE helper remain original. */
enum { POINTS_LEAGUE_BYTES=416, POINTS_GUARD=16, POINTS_OWNER_BYTES=448 };
static unsigned points_calls, points_transitions;
static uint8_t *points_owner, *points_settings;
static int16_t *points_order;
static ShipRacePoints points_state;
static void points_setup(unsigned variant,unsigned style,uint8_t count,int32_t mode,uint8_t round)
{
    update_setup(variant);
    static uint8_t owner[POINTS_OWNER_BYTES],settings[0x100]; static int16_t order[255];
    points_owner=owner; points_settings=settings; points_order=order;
    for(unsigned i=0;i<POINTS_OWNER_BYTES;++i) points_owner[i]=(uint8_t)(variant*37u+i*19u);
    for(unsigned i=0;i<0x100;++i) points_settings[i]=(uint8_t)(variant*13u+i*29u);
    points_settings[0x85]=count;
    for(unsigned i=3;i<20;++i) ships[i]=ships[i%3];
    for(unsigned i=3;i<15;++i) racers[i]=racers[i%3];
    static const uint8_t destroyed[]={0,1,5,255};
    static const uint8_t kinds[]={0,1,2,255};
    static const uint8_t places[]={0,1,2,3,4,5,6,7,127,128,254,255};
    static const int32_t progress[]={INT32_MIN,INT32_MAX,-1,0,1,17};
    static const int8_t laps[]={INT8_MIN,-1,0,1,2,3,INT8_MAX};
    static const uint32_t flags[]={0,0x8000,0xffffffffu,0x10000,0x8001,0x40000000};
    for(unsigned i=0;i<20;++i) {
        unsigned at=(i+3)%32;
        ships[i].ship_index=(uint8_t)((i+7)%15);
        ships[i].flags=0xa5a50040u^(i*0x010103u)^variant;
        ships[i].flags_ec=flags[(i+style)%6];
        ships[i].race_progress=style>=16?17:progress[(i+style)%6];
        ships[i].lap_number=style>=20?0:laps[(i+style)%7];
        ships[i].pos=(VECTOR){(int32_t)((uint32_t)sections[at].pos[0]+(style>=20?37u:i*101u+37u)),
            (int32_t)((uint32_t)sections[at].pos[1]-(style>=20?55u:i*13u+55u)),
            (int32_t)((uint32_t)sections[at].pos[2]+(style>=20?71u:i*71u+71u)),0x63637373};
        ships[i].section=&sections[at]; ships[i].last_section=&sections[31-i];
        if(style>=16) ships[i].flags_ec=style&1?0:flags[(i+style)%6];
    }
    for(unsigned i=0;i<15;++i) {
        racers[i].ship_index=(uint8_t)((i*7+style)%15);
        racers[i].control_type=kinds[(i+style)%4];
        /* A skipped type-zero entrant must not reach its award-only ship. */
        if(mode!=6 && racers[i].control_type==0) racers[i].ship_index=255;
        racers[i].destroyed=style>=16?0:destroyed[(i+style)%4];
        racers[i].place=places[(i+style)%12];
        player_set_handlers(&racers[i],(i+variant)%6,(i+variant+3)%6);
    }
    for(unsigned i=0;i<255;++i) points_order[i]=(int16_t)(style%4==0?i%15:
        style%4==1?(i*7+style)%15:style%4==2?i%3:14-i%15);
    points_state=(ShipRacePoints){ships,racers,points_order,count,points_owner+POINTS_GUARD,
        POINTS_LEAGUE_BYTES,round,mode};
    if(!count) {
        points_state.ships=NULL; points_state.racers=NULL; points_state.order=NULL;
        points_state.league=NULL; points_state.league_bytes=0;
    } else if(count==1 && mode!=6 && racers[points_order[0]].control_type==0) {
        points_state.league=NULL; points_state.league_bytes=0;
    }
}
static void points_capture(unsigned scenario,unsigned step)
{
    word(scenario); word(step); word(points_state.count); word((uint32_t)points_state.mode);
    word(points_state.round); word(points_calls);
    for(unsigned i=0;i<15;++i) {
        Racer copy=racers[i]; copy.f39c=NULL; copy.saved_f39c=NULL;
        update_capture_racer(&copy);
        word(player_handler_id(racers[i].f39c)); word(player_handler_id(racers[i].saved_f39c));
    }
    for(unsigned i=0;i<20;++i) { assert(!ships[i].handler); word(0); control_capture_ship(&ships[i]); }
    for(unsigned i=0;i<32;++i) {
        const Section *s=&sections[i]; word(s->visibility_stamp);
        word(s->branch?geometry_section_id(s->branch):UINT32_MAX);
        word(geometry_section_id(s->prev)); word(geometry_section_id(s->next)); raw(s->pos,sizeof s->pos);
        assert(!s->objects); word(0);
        for(unsigned j=0;j<3;++j) { assert(!s->visibility_lists[j]); word(0); }
        raw(s->visibility_counts,20);
    }
    raw(points_owner,POINTS_OWNER_BYTES); raw(points_settings,0x100);
    raw(points_order,255*sizeof *points_order); capture_gte();
}
static void points_call(unsigned scenario,unsigned step)
{
    Ship ship_before[20]; Racer racer_before[15]; Section section_before[32];
    uint8_t owner_before[POINTS_OWNER_BYTES],settings_before[0x100]; int16_t order_before[255];
    memcpy(ship_before,ships,sizeof ship_before); memcpy(racer_before,racers,sizeof racer_before);
    memcpy(section_before,sections,sizeof section_before); memcpy(owner_before,points_owner,sizeof owner_before);
    memcpy(settings_before,points_settings,sizeof settings_before); memcpy(order_before,points_order,sizeof order_before);
    ship_race_points(&points_state,gte);
    for(unsigned row=0;row<points_state.count;++row) {
        unsigned index=(unsigned)points_order[row];
        ship_before[index].flags&=~UINT32_C(0x40);
        if(racer_before[index].destroyed==0) racer_before[index].place=racers[index].place;
    }
    assert(!memcmp(ship_before,ships,sizeof ship_before) && !memcmp(racer_before,racers,sizeof racer_before));
    assert(!memcmp(section_before,sections,sizeof section_before));
    assert(!memcmp(settings_before,points_settings,sizeof settings_before) && !memcmp(order_before,points_order,sizeof order_before));
    assert(!memcmp(owner_before,points_owner,POINTS_GUARD));
    assert(!memcmp(owner_before+POINTS_GUARD+POINTS_LEAGUE_BYTES,
        points_owner+POINTS_GUARD+POINTS_LEAGUE_BYTES,POINTS_GUARD));
    if(!points_state.count) assert(!memcmp(owner_before,points_owner,sizeof owner_before));
    points_capture(scenario,step); ++points_calls;
}
static void points_cases(void)
{
    static const uint8_t counts[]={0,1,2,15,255};
    static const int32_t modes[]={6,0,1,-1,7,INT32_MIN,INT32_MAX};
    unsigned variant=0;
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned c=0;c<5;++c)
    for(unsigned style=0;style<24;++style) for(unsigned m=0;m<7;++m) {
        points_setup(variant*2+pattern,style,counts[c],modes[m],(uint8_t)(variant*17u));
        points_call(0,0); ++variant;
    }
    /* Every unsigned round reaches every ship's actual shared byte offset. */
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned round=0;round<256;++round) {
        points_setup(round*2+pattern,round%24,pattern?255:15,round&1?6:-7,(uint8_t)round);
        for(unsigned i=0;i<255;++i) points_order[i]=(int16_t)((i+round)%15);
        points_call(1,0);
    }
    /* Every place byte, including its negative signed interpretation, survives
     * pass one for dead 1/5/255 racers. Nonboolean classification and flags
     * still use their actual predicate/bit test, and totals deliberately wrap. */
    for(unsigned pattern=0;pattern<2;++pattern) for(unsigned place=0;place<256;++place) {
        points_setup(place*2+pattern,place%24,15,6,(uint8_t)place);
        for(unsigned i=0;i<15;++i) {
            points_order[i]=(int16_t)i; racers[i].destroyed=(uint8_t[]){1,5,255}[i%3];
            racers[i].place=(uint8_t)(place+i); points_state.league[i]=(uint8_t)(250+i%6);
        }
        points_call(2,0);
    }
    /* Reuse the actual owners across rounds. The +8 round change aliases the
     * preceding round's next racer slot; repeated entries award sequentially,
     * rather than once per racer, and flags/place/classification can change. */
    for(unsigned pair=0;pair<64;++pair) {
        points_setup(pair,pair%24,255,pair&1?6:0,(uint8_t)(pair*4u));
        points_call(3,0);
        points_state.round=(uint8_t)(points_state.round+8u); points_state.mode=points_state.mode==6?-7:6;
        for(unsigned i=0;i<15;++i) {
            racers[i].destroyed=(uint8_t[]){0,1,5,255}[(i+pair+1)%4];
            racers[i].control_type=(uint8_t[]){0,1,2,255}[(i+pair+2)%4];
            racers[i].ship_index=(uint8_t)((i*11+pair)%15);
            ships[i].flags|=0x40; ships[i].flags_ec^=0x8000;
            ships[i].race_progress=(int32_t)((uint32_t)ships[i].race_progress+0x80000001u);
            ships[i].pos.vx=(int32_t)((uint32_t)ships[i].pos.vx+113u);
        }
        for(unsigned i=0;i<255;++i) points_order[i]=(int16_t)((254-i+pair)%15);
        points_call(3,1); ++points_transitions;
    }
    assert(points_calls==2832 && points_transitions==64);
}
/* The lag cutoff squares a wrapped CPU square through signed IR inputs,
 * not the displacement itself. Keep one history axis active so the original
 * trapping MAC sum is defined, including full-word velocity/accumulator wrap. */
static unsigned alternate_camera_calls;
static void alternate_camera_cases(void)
{
    static const int32_t offsets[] = {
        INT32_MIN, INT32_MAX, -65537, -257, -23, -13, -1, 0,
        1, 11, 12, 13, 23, 24, 256, 65537};
    static const uint16_t flags[] = {0, 0x10, 0x2000, 0x2010};
    static const int32_t velocities[] = {0, INT32_MAX, INT32_MIN, 65537};
    static const int32_t previous[] = {0, INT32_MIN, INT32_MAX, -65537};
    static const int32_t accelerations[] = {0, INT32_MAX, INT32_MIN, 127};
    for (unsigned pattern = 0; pattern < 2; ++pattern)
    for (unsigned source = 0; source < 3; ++source)
    for (unsigned f = 0; f < 4; ++f)
    for (unsigned v = 0; v < 16; ++v)
    for (unsigned h = 0; h < 4; ++h) {
        reset(pattern);
        racers[2].ship_index = source;
        CameraTracking storage, *history = &storage;
        memset(history, pattern ? 0xa7 : 0x5b, sizeof *history);
        for (unsigned axis = 0; axis < 3; ++axis) {
            history->velocity_accumulator[axis] = history->lag_offset[axis] = history->previous_velocity[axis] = 0;
            ships[source].dir[axis] = axis & 1 ? INT32_MIN : INT32_MAX;
            ships[source].up_axis[axis] = axis & 1 ? INT32_MAX : INT32_MIN;
            ships[source].angle[axis] = angles[(v + axis * 3) % 15];
        }
        unsigned axis = (source + v) % 3;
        history->velocity_accumulator[axis] = accelerations[h];
        history->lag_offset[axis] = offsets[v];
        history->previous_velocity[axis] = previous[h];
        ships[source].flags_ec = flags[f];
        for (unsigned step = 0; step < 3; ++step) {
            int32_t velocity = (int32_t)((uint32_t)velocities[h] + step * 0x80000001u);
            ships[source].vel = (VECTOR){axis == 0 ? velocity : 0,
                axis == 1 ? velocity : 0, axis == 2 ? velocity : 0, 0x17171717};
            Ship ships_before[3]; Racer racers_before[3];
            memcpy(ships_before, ships, sizeof ships_before);
            memcpy(racers_before, racers, sizeof racers_before);
            ship_camera_alternate(camera, &racers[2], ships, history, gte);
            assert(!memcmp(ships_before, ships, sizeof ships_before));
            assert(!memcmp(racers_before, racers, sizeof racers_before));
            raw(history, offsetof(CameraTracking, previous_velocity));
            /* This fixture seeds the retired retail words without resetting. */
            const uint32_t fill = pattern ? 0xa7a7a7a7u : 0x5b5b5b5bu;
            raw((const uint32_t[]){fill, fill, fill}, 12);
            raw(history->previous_velocity, sizeof history->previous_velocity);
            capture_camera();
            ++alternate_camera_calls;
        }
    }
}

int main(int argc,char **argv)
{
    assert(argc == 2 || (argc == 3 && (!strcmp(argv[2], "alternate") || !strcmp(argv[2], "recording-write"))));
    output=fopen(argv[1],"wb"); assert(output); setup();
    if (argc == 3 && !strcmp(argv[2], "recording-write")) {
        recording_cases(true);
        assert(!fclose(output));
        printf("racer recording: %u frame cases passed\n", recording_frames);
        return 0;
    }
    if (argc == 3) goto alternate_camera;
    up_cases(); camera_cases(); route_cases(); replay_cases(); peek_cases();
    neighbor_cases(); reverse_cases(); transform_cases(); quad_cases(); contains_cases();
    section_cases(); orientation_cases(); angle_cases(); place_cases();
    classification_cases(); feedback_cases(); wall_soft_cases();
    active_order_cases(); reset_flag_cases(); triangle_cases(); signed_shift_cases(); disabled_cases();
    collision_vector_cases(); surface_push_cases(); weapon_projection_cases();
    collision_scalar_cases(); model_intersection_cases();
    scalar_ai_cases(); avoidance_cases(); neighbor_order_cases(); boost_cases();
    printf("ai steering: %u abs, %u offset random queries, %u face offsets, %u half edges, %u wander edges (%u updated), %u avoidance steers (%u wander/%u forward/%u reverse), %u forward/%u active neighbors (%u none/%u found), %u boost speeds\n",
           abs_calls,offset_peek_calls,face_offset_calls,edge_calls,wander_calls,wander_updates,avoidance_calls,avoidance_paths[0],avoidance_paths[1],avoidance_paths[2],forward_neighbor_calls,active_neighbor_calls,neighbor_found[0],neighbor_found[1],boost_calls);
    control_cases();
    printf("ship control: %u random draws, %u pickups (%u reservation changes), %u airbrakes, %u start countdowns, %u vector clears, %u AI setups, %u hovers (%u installs), %u lighting setups\n",
           random_next_calls,pickup_calls,pickup_reservations,airbrake_calls,countdown_calls,vector_zero_calls,ai_setup_calls,hover_calls,hover_installs,light_calls);
    selection_cases();
    printf("circuit/selection: %u next sections, %u point mirrors, %u face mirrors, %u mark clears, %u alternate tracks, %u challenge classes, %u challenge tracks, %u primary/%u secondary racers, %u feedback configures (%u change)\n",
           next_calls,mirror_point_calls,mirror_face_calls,clear_calls,alternate_calls,class_calls,track_calls,primary_calls,secondary_calls,configure_calls,configure_changes);
    scalar_cases();
    printf("scalars: %u raises/%u lowers, %u input edges, %u active marks, %u idle timers (%u elapsed), %u pressed clears, %u signed draws, %u bird resets, %u wide peeks, %u symbol maps, %u numbers, %u CD locations, %u record sizes, %u swaps, %u reversals, %u vector copies, %u translations, %u code flags\n",
           scalar_raise_calls,scalar_lower_calls,scalar_edge_calls,scalar_mark_calls,scalar_idle_calls,scalar_idle_hits,scalar_clear_pressed_calls,scalar_signed_calls,scalar_bird_calls,scalar_wide_calls,scalar_symbol_calls,scalar_number_calls,scalar_location_calls,scalar_size_calls,scalar_swap_calls,scalar_reverse4_calls,scalar_copy_calls,scalar_translation_calls,scalar_code_calls);
    helper_cases();
    blend_cases();
    wall_slide_cases();
    spectator_lens();
    timed_route_substeps();
    distance_route_substeps();
    mixed_route_substeps();
    printf("camera blend: %u calls (%u fixed second routes, %u held view-0 positions)\n",blend_calls,blend_static_calls,blend_held_calls);
    recording_cases(false);
    recording_playback_cases();
    printf("replay playback: %u local, %u remote (%u gated cases, %u exhausted cursors)\n",playback_calls[0],playback_calls[1],playback_skipped,playback_finished);
    printf("racer recording: %u button applies, %u encodes, %u reads, %u byte writes, %u frames (%u idle/%u written/%u stopped)\n",
           recording_apply_calls,recording_encode_calls,recording_read_calls,recording_write_calls,recording_frames,
           recording_frame_paths[0],recording_frame_paths[1],recording_frame_paths[2]);
    printf("recording playback: %u local/%u remote (%u gated/%u played/%u ended), %u setups\n",
           playback_calls[0],playback_calls[1],playback_paths[0],playback_paths[1],playback_paths[2],begin_calls);
    printf("control frame: %u/%u/%u mode 0/1/2 frames, %u camera restores, %u reversals\n",
           frame_calls[0],frame_calls[1],frame_calls[2],frame_restores,frame_reversals);
    printf("native helpers: %u backdrops, %u shuffles, %u recolours, %u matrix copies, %u rotations, %u positions, %u scalar operations\n",
           helper_backdrop_calls,helper_shuffle_calls,helper_recolour_calls,helper_matrix_calls,helper_rotation_calls,helper_position_calls,helper_scalar_calls);
    printf("model collision: %u magnitudes, %u inverse angles, %u folded angles, %u copies, %u intersections (%u miss/%u hit)\n",magnitude_calls,inverse_calls,fold_calls,copy_calls,model_intersection_calls,model_intersection_results[0],model_intersection_results[1]);
    printf("collision prerequisites: %u dots, %u crosses, %u deltas, %u surface pushes, %u weapon projections\n",dot_calls,cross_calls,delta_calls,surface_push_calls,weapon_projection_calls);
    printf("ship prerequisites: %u active orders, %u reset flags, %u disabled guards, %u triangle sums (%u below/%u at threshold), %u signed shifts\n",active_order_calls,reset_flag_calls,disabled_calls,triangle_calls,triangle_threshold[0],triangle_threshold[1],signed_shift_calls);
    printf("wall feedback: %u classifications, %u resets, %u requests, %u effects, %u soft contacts; complete feedback owners/full GTE\n",classification_calls,feedback_reset_calls,feedback_request_calls,feedback_effect_calls,wall_soft_calls);
    pickup_roll_cases();
    printf("pickup rolls: %u weight setups (%u profiles), %u weighted rolls (%u nonterminating skipped), %u non-player rolls\n",weight_calls,weight_profiles,roll_calls,roll_skips,ai_roll_calls);
    flatten_reset_cases();
    printf("section flatten and weapon reset: %u flattens, %u weapon resets\n",flatten_calls,weapon_reset_calls);
    kill_credit_cases();
    printf("kill credit: %u calls, %u credits\n",kill_credit_calls,kill_credits);
    homing_cases();
    printf("homing steer: %u calls (%u jittered)\n",homing_calls,homing_jittered);
    homing_update_cases();
    printf("homing update: %u calls (%u settles, %u flag-4-clear/%u flag-4-set puffs)\n",homing_update_calls,homing_settles,homing_puffs[0],homing_puffs[1]);
    gate_grid_cases();
    printf("gate grid: %u calls\n",gate_grid_calls);
    wave_spray_cases();
    printf("wave spray: %u calls (%u NULL, %u ahead, %u ring wraps)\n",wave_spray_calls,wave_spray_null,wave_spray_ahead,wave_spray_wraps);
    view_toggle_cases();
    printf("view button: %u calls (%u chase, %u attached, %u alternate installs)\n",view_calls,view_installs[0],view_installs[1],view_installs[2]);
    track_return_cases();
    printf("track rescue: %u calls (%u placements, %u with no flag-2 section in ten, %u steered, %u arrivals, %u reset-flag clears)\n",
           rescue_calls,rescue_placements,rescue_fallbacks,rescue_steers,rescue_arrivals,rescue_clears);
    long update_prefix_bytes=ftell(output); assert(update_prefix_bytes>=0);
    update_cases();
    long update_end_bytes=ftell(output); assert(update_end_bytes>=update_prefix_bytes);
    printf("route camera: %u calls (%u attached, %u global, %u short/%u long continuing, %u distant-section results); %ld appended bytes after %ld-byte unchanged prefix\n",
           update_calls,update_attached,update_global,update_walk[0],update_walk[1],update_branch,
           update_end_bytes-update_prefix_bytes,update_prefix_bytes);
    player_cases();
    long player_end_bytes=ftell(output); assert(player_end_bytes>=update_end_bytes);
    printf("source player camera: %u calls (%u short/%u exact-one long, %u distant/branch results, %u vertical-history wraps); %ld appended bytes after %ld-byte unchanged prefix\n",
           player_calls,player_walk[0],player_walk[1],player_branch,player_history_wraps,
           player_end_bytes-update_end_bytes,update_end_bytes);
    countdown_cases();
    long countdown_end_bytes=ftell(output); assert(countdown_end_bytes>=player_end_bytes);
    printf("source countdown camera: %u calls (%u global, %u short/%u exact-one long continuing, %u attached/%u player/%u alternate installs, %u retained callbacks); %ld appended bytes\n",
           countdown_camera_calls,countdown_global,countdown_walk[0],countdown_walk[1],countdown_installs[0],countdown_installs[1],countdown_installs[2],countdown_retained,
           countdown_end_bytes-player_end_bytes);
    points_cases();
    long points_end_bytes=ftell(output); assert(points_end_bytes>=countdown_end_bytes);
    printf("finish points: %u calls (%u reused two-round transitions); complete league/guards, semantic owners and GTE; %ld appended bytes after %ld-byte unchanged prefix\n",
           points_calls,points_transitions,points_end_bytes-countdown_end_bytes,countdown_end_bytes);
alternate_camera:
    alternate_camera_cases();
    printf("alternate camera: %u calls; retained history, transform and full GTE\n",
           alternate_camera_calls);
    assert(!fclose(output));
    replay_substeps();
    printf("ship geometry: %u nearest, %u containment-aware, %u orientation batches, %u vector angles, %u race placements\n",nearest_calls,contact_calls,orientation_calls,angle_calls,place_calls);
    printf("camera: %u up vectors, %u attached, %u orbit, %u interpolated routes, %u fixed routes; owners/retained scalars/full GTE\n",up_calls,attached_calls,orbit_calls,route_calls,fixed_calls);
    printf("replay cameras: %u moving, %u chase, %u stationary, %u actual selections, %u non-mutating random queries\n",replay_calls,chase_calls,stationary_calls,selection_calls,peek_calls);
    printf("actual selected handlers: %u moving, %u orbit, %u chase, %u stationary\n",selection_targets[0],selection_targets[1],selection_targets[2],selection_targets[3]);
    printf("geometry: %u neighbors, %u reverse updates, %u packed transforms, %u quad angles, %u face predicates (%u outside/%u inside)\n",neighbor_calls,reverse_calls,transform_calls,quad_calls,contains_calls,contained[0],contained[1]);
    free(ships); free(sections); free(racers); free(camera); free(object); free(matrix); free(config); free(entries); free(params);
    return 0;
}

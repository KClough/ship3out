/* Complete 8012bb58 calls. The oracle executes unbound retail instructions;
 * native common-attribute corrections are checked separately, not masked. */
#include "race_restart.h"
#include "particle_pool.h"
#include "ship_scan.h"
#include "callback.h"
#undef GUEST
#define GUEST(x) (x)

typedef struct {
    RacerResetBlock blocks[17];
    CallbackRecord weapons[31];
    SceneNodeEntry entries[93];
    ParticlePoolRecord particles[32];
    TransformObject transforms[30], root;
    Circuit circuit;
    TrackPoint points[96];
    TrackFace faces[64];
    Section ring[16];
    int16_t order[16];
    ShipListEntry active[16];
    uint32_t context[4];
} RestartOwners;

static void restart_raw(FILE *out,const void *bytes,size_t count)
{
    assert(fwrite(bytes,count,1,out)==1);
}
/* Retail racer bytes G no longer stores: the 0x5c restart and finish fixtures
 * fill racers with. */
static void restart_retired(FILE *out,size_t count)
{
    for(size_t i=0;i<count;++i)assert(fputc(0x5c,out)!=EOF);
}
/* Which reset last stored the retired grid-reset fields: none (they keep the
 * fill), the grid reset ship_racers_reset (retail stores at ra 80133bf0 and
 * 80133e60: +0xdc, +0xe0, +0x104 clear, +0xf4 256, +0x374..+0x37a 320, 256,
 * 512, 256) or the single racer ship_racer_restart (the same less +0xdc and
 * +0x104). */
typedef enum { RETIRED_FILL, RETIRED_GRID_RESET, RETIRED_RESTART } RetiredReset;
static void restart_retired_stored(FILE *out,const void *value,size_t count,bool stored)
{
    if(stored)restart_raw(out,value,count);else restart_retired(out,count);
}
static const int32_t retired_zero,retired_f4=256;
static const int16_t retired_374[4]={320,256,512,256};
/* Retail 0x58..0xe4 and 0xec..0x118, then 0x344..0x368 and 0x370..0x394
 * around the camera pointers, with the retired bytes as the fixture fill or
 * what `reset` stored. */
#define RR(first,last) restart_raw(out,&r->first,offsetof(Racer,last)+sizeof r->last-(offsetof(Racer,first)))
static void restart_racer_runs(FILE *out,const Racer *r,RetiredReset reset)
{
    RR(destroyed,place);restart_retired(out,0x7a+8);
    restart_retired_stored(out,&retired_zero,1,reset==RETIRED_GRID_RESET);restart_retired(out,3);
    restart_retired_stored(out,&retired_zero,4,reset!=RETIRED_FILL);
    RR(geom_offset_x,geom_offset_y);restart_retired_stored(out,&retired_f4,4,reset!=RETIRED_FILL);
    RR(rival_arrow_frame,rival_arrow_step_ticks);restart_retired_stored(out,&retired_zero,4,reset==RETIRED_GRID_RESET);
    RR(route_icon_running,route_icon_phase);
}
static void restart_racer_tail(FILE *out,const Racer *r,RetiredReset reset)
{
    RR(checkpoint_time_remaining,replay_camera_timer);restart_retired(out,2);
    RR(camera_left,camera_right);restart_retired_stored(out,retired_374,sizeof retired_374,reset!=RETIRED_FILL);
    restart_retired(out,4);RR(lap_banner_timer,lap_banner_timer);restart_retired(out,2);
    RR(target,target_pad_bytes);
}
#undef RR
static unsigned restart_section(const Section *section,const Section *ring)
{
    section=host(section);
    if(!section)return 0;
    assert(section>=ring&&section<ring+16);
    return (unsigned)(section-ring)+1;
}
static void restart_racer_dump(FILE *out,const Racer *r,const Racer *before,unsigned index,unsigned count)
{
    racer_head_capture(out,r,0x34,0x5c);
    restart_raw(out,&r->feedback,sizeof r->feedback);
    const RetiredReset reset=index<count?RETIRED_GRID_RESET:RETIRED_FILL;
    restart_racer_runs(out,r,reset);
    restart_racer_tail(out,r,reset);
    assert(memcmp((const uint8_t *)r+offsetof(Racer,recording),(const uint8_t *)before+offsetof(Racer,recording),
        offsetof(Racer,checkpoint_time_remaining)-offsetof(Racer,recording))==0);
    assert(r->engine_trail_bank==before->engine_trail_bank&&r->wingtip_trail_0==before->wingtip_trail_0&&r->wingtip_trail_1==before->wingtip_trail_1);
    assert(r->camera==before->camera&&r->camera_transform==before->camera_transform&&r->target_section==before->target_section);
    word(out,(u32)r->pickup_blink_timer);
    assert(r->drawenv_page_0==before->drawenv_page_0&&r->drawenv_page_1==before->drawenv_page_1&&r->saved_f39c==before->saved_f39c);
    word(out,r->f39c==camera_trap);
    assert(r->checkpoint_bonus_last_laps[0]==1&&r->checkpoint_bonus_last_laps[1]==1&&r->checkpoint_bonus_last_laps[2]==1);
    assert(r->f34c==0&&r->lap_mark_flash_timer==0&&r->final_lap_flash_timer==0&&r->lap_banner_timer==0);
    assert(r->checkpoint_time_remaining==(index<count?0:before->checkpoint_time_remaining));
    assert(r->missing_pad_timer==(index<count?2:before->missing_pad_timer));
}
static unsigned race_restart_cases(FILE *out)
{
    RestartOwners *o=malloc(sizeof *o);assert(o);
    if(sizeof(void *)>4)assert((uintptr_t)o>UINT32_MAX&&(uintptr_t)racers>UINT32_MAX);
    ChallengeResult challenge_owner,*challenge=&challenge_owner;
    uint32_t score_owner[16],*scores=score_owner;
    uint8_t tally_owner[31],*tallies=tally_owner;
    LapSlot lap_owner[16],*laps=lap_owner;
    CountdownState countdown_owner,*countdown=&countdown_owner;
    /* The energy guard is also the first fraction word in retail. */
    int32_t array_owner[2][16],energy_owner[31];
    int32_t *arrays[4]={array_owner[0],energy_owner+15,array_owner[1],energy_owner};
    ShipSoundSpatial spatial;ShipSoundGeometry sound_geometry;ShipSoundEngine engine;
    ShipControllerPoll poll;ShipFrame frame;ShipRaceTiming timing;
    ShipRaceConstruction field;ShipRaceTuning tuning;
    ViewCamera main_camera,*active_camera;
    int32_t scalar[8];int8_t replay_override,exit_pending;
    int16_t attract_idle_ticks;
    uint8_t four_reserved,targeted[16],type8;
    Gte *live_gte=&gte,*previous_gte=ship_psyz_gte_bind(&gte);
    static const int32_t clocks[]={INT32_MIN,-11,-9,0,9,10,INT32_MAX};
    unsigned calls=0;
    for(unsigned n=0;n<42;++n){
        arenas();memset(o,0,sizeof *o);memset(racers,0x5c,15*sizeof *racers);
        memset(ships,0x5c,15*sizeof *ships);memset(cameras,0x5c,15*sizeof *cameras);memset(setup,0,sizeof *setup);
        const unsigned count=(unsigned[]){0,1,2,4,14,15}[n%6],primary=(n*7+3)%15;
        uint8_t entrants[16];for(unsigned i=0;i<16;++i)entrants[i]=(uint8_t)(i%15);
        const unsigned participants=n%3==0?2:0,mode=(unsigned[]){0,1,99}[n/6%3];
        const int32_t clock=clocks[n%7],link=(int32_t)(n%3==0);
        for(unsigned i=0;i<96;++i)o->points[i]=(TrackPoint){(int32_t)i*50-1000,(int32_t)i*7-500,(int32_t)i*73+100};
        for(unsigned i=0;i<64;++i){
            for(unsigned j=0;j<4;++j)o->faces[i].point[j]=(int16_t)((i+j)%96);
            o->faces[i].flags=1;o->faces[i].normal=(Normal){0,-4096,0};
        }
        for(unsigned i=0;i<16;++i){
            o->ring[i]=(Section){.prev=GUEST(&o->ring[(i+15)%16]),.next=GUEST(&o->ring[(i+1)%16]),
                .pos={(int32_t)i*100,0,(int32_t)i*200},.face=(int16_t)(i*3),.face_count=3,.route=(int16_t)i};
            laps[i]=(LapSlot){0};laps[i].pos=(int16_t)(i*17);
        }
        o->circuit=(Circuit){96,64,16,GUEST(o->points),GUEST(o->faces),GUEST(o->ring),0,0,{0}};
        memset(o->blocks,0x6b,sizeof o->blocks);memset(o->particles,0x4d,sizeof o->particles);
        memset(challenge,0x79,sizeof *challenge);memset(scores,0x35,16*4);memset(tallies,0x67,31);
        memset(countdown,0x59,sizeof *countdown);
        for(unsigned a=0;a<4;++a)for(unsigned i=0;i<16;++i)arrays[a][i]=(int32_t)(0x12340000u+a*99+i);
        for(unsigned i=0;i<31;++i){o->weapons[i].active=(int16_t)(i+1);o->weapons[i].kind=(uint8_t)(i+3);}
        for(unsigned i=0;i<93;++i)o->entries[i].reserved=(int32_t)(i+5);
        for(unsigned i=0;i<15;++i){
            Racer *r=&racers[i];Ship *s=&ships[i];
            r->control_type=(uint8_t)(i%2);r->participant_enabled=(uint8_t)(i%3==0);
            r->engine_trail_bank=GUEST(o->blocks);r->wingtip_trail_0=GUEST(&o->blocks[15]);
            r->wingtip_trail_1=GUEST(&o->blocks[n%2?15:16]);r->recording.bits=NULL;r->remote.bits=NULL;
            r->drawenv_page_0=NULL;
            r->drawenv_page_1=NULL;r->saved_f39c=NULL;
            r->camera=GUEST(&cameras[i]);r->camera_transform=(ViewObject *)GUEST(&o->transforms[15+i]);
            r->target_section=NULL;r->f39c=NULL;
            cameras[i].object=(ViewObject *)GUEST(&o->transforms[i]);cameras[i].section=GUEST(o->ring);
            s->section=GUEST(o->ring);s->last_section=GUEST(&o->ring[1]);s->lap_slot=0;
            s->flags_ec=0x8000;s->cls=(uint8_t)(i%8);
            s->handler=(void (*)())ai_trap;
        }
        setup->track_id=13;setup->speed_class=(uint8_t)(n%4);setup->entrant_count=(uint8_t)count;
        setup->race_menu_state=0x6f7d;
        memset(&loading_sound,0,sizeof loading_sound);
        loading_sound.driver=&ship_sound_spu;
        loading_sound.reverb.enabled=n%7!=0;loading_sound.ready=1;
        loading_sound.master_volume[0]=101;loading_sound.master_volume[1]=97;loading_sound.cd_volume=83;
        for(unsigned i=0;i<128;++i)loading_sound.samples[i]=(ShipSoundSample){0x2000+i*64,64,0,0,4096};
        for(unsigned i=0;i<24;++i){loading_sound.channels[i].owner=-1;loading_sound.slots[i].channel0=-1;loading_sound.slots[i].channel1=-1;}
        spu_reset();
        SpuInit();memset(&spatial,0,sizeof spatial);memset(&sound_geometry,0,sizeof sound_geometry);engine=(ShipSoundEngine){0};
        sound_geometry.racers=racers;sound_geometry.ships=ships;
        for(unsigned i=0;i<32;++i){spatial.source[i].sample=-1;spatial.slot[i][0]=spatial.slot[i][1]=-1;}
        for(unsigned i=0;i<64;++i)spatial.samples[i]=(int32_t)i;
        poll=(ShipControllerPoll){.clock=clock};frame=(ShipFrame){0};
        timing=(ShipRaceTiming){.delta=77,.pulse_clock=123};
        runtime=(ShipRacerRuntime){.racers=racers,.ships=ships,.capacity=15,.count=(uint16_t)count,
            .tracking=&tracking,.primary=(int32_t)primary,
            .secondary=(int32_t)((primary+1)%15),.excluded={2,3},.race_mode=(int32_t)mode,
            .participant_mode=(uint8_t)participants,.entrant_slots=entrants,.entrant_count=(uint8_t)count,
            .callbacks={camera_trap,player_trap,ai_trap}};
        const uint32_t class_addresses[]={0x80173b04,0x80173b38,0x80173b6c,0x80173ba0,0x80173bd4,0x80173c08};
        runtime.parameters=(ShipRacerClass){asset_word(class_addresses[0]),asset_word(class_addresses[1]),
            asset_word(class_addresses[2]),asset_word(class_addresses[3]),asset_word(class_addresses[4]),asset_word(class_addresses[5])};
        uint8_t tuning_bytes[512];asset_bytes(0x80175ff8,tuning_bytes,sizeof tuning_bytes);
        uint16_t tuning_words[256];for(unsigned i=0;i<256;++i)tuning_words[i]=ship_asset_u16(tuning_bytes+i*2);
        _Static_assert(sizeof tuning==sizeof tuning_words,"tuning tables");memcpy(&tuning,tuning_words,sizeof tuning);
        field=(ShipRaceConstruction){.ships=ships,.racers=racers,.circuit=&o->circuit,.laps=laps,.entrants=entrants,
            .order=o->order,.active=o->active,.start=o->ring,.tuning=&tuning,.primary=(int32_t)primary,
            .race_mode=(int32_t)mode,.track=13,.count=(uint8_t)count,.participant_mode=(uint8_t)participants,.speed_mode=(int8_t)(n%4)};
        main_camera=(ViewCamera){.object=(ViewObject *)&o->root};active_camera=&cameras[0];
        for(unsigned i=0;i<8;++i)scalar[i]=0x6543210;
        replay_override=exit_pending=31;attract_idle_ticks=77;four_reserved=type8=19;memset(targeted,0x53,sizeof targeted);
        setup_birds=(ShipBirds){.entries=(BirdEntry *)geometry,.circuit=&o->circuit,.random=&bird_seed,.gte=&gte};
        /* Construct actual scenery models and records, including the root
         * shared with the main camera; link restarts must retain them. */
        ships[primary].section=GUEST(&o->ring[1]);
        static const int16_t bird_routes[4]={244,195,76,345};
        for(unsigned i=0;i<4;++i)o->ring[i].route=bird_routes[i];
        bird_seed=0x0b5e55edu+n;
        ship_bird_init(&setup_birds,ship_temp_heap,&o->root,o->ring,&o->ring[1],0,1);
        ShipBirdFrames *const bird_frames[2]={&setup_birds.gull_frames,&setup_birds.bbird_frames};
        const BirdSetup *bird_setups=setup_birds.setups;
        for(unsigned i=0;i<16;++i)o->ring[i].route=(int16_t)i;
        /* First call starts a quiet engine; the second must release its real
         * protected slots, retain tails and reconstruct the same owners. */
        for(unsigned pass=0;pass<2;++pass){
            Racer before[15];memcpy(before,racers,sizeof before);
            ParticlePoolRecord expected_particles[32];memcpy(expected_particles,o->particles,sizeof expected_particles);
            CallbackRecord expected_weapons[31];memcpy(expected_weapons,o->weapons,sizeof expected_weapons);
            SceneNodeEntry expected_entries[93];memcpy(expected_entries,o->entries,sizeof expected_entries);
            for(unsigned i=0;i<30;++i){expected_weapons[i].active=0;expected_weapons[i].kind=0;}
            for(unsigned i=0;i<92;++i)expected_entries[i].reserved=0;
            for(unsigned i=0;i<31;++i)expected_particles[i].body.active=0;
            for(unsigned i=0;i<32;++i){gte_write_data(live_gte,i,0x13579bdfu+i*977u);gte_write_ctrl(live_gte,i,0x2468ace0u-i*613u);}
            ShipParticleStorage particles={.records=o->particles};
            ShipRaceRestart restart={.field=&field,.runtime=&runtime,.timing=&timing,.countdown=countdown,
                .setting=&setup->race_menu_state,.challenge=challenge,.scores=scores,.tallies=tallies,
                .sound=&loading_sound,.spatial=&spatial,.geometry=&sound_geometry,.engine=&engine,.output_mode=2,
                .circuit=&o->circuit,.weapons=o->weapons,.entries=o->entries,.four_reserved=&four_reserved,
                .targeted=targeted,.type8=&type8,.main_camera=&main_camera,.active_camera=&active_camera,
                .random_b=&scalar[0],.unknown_d75c0=&scalar[1],.ready=arrays[0],.energy_fraction=arrays[1],
                .previous_energy=arrays[2],.energy=arrays[3],.unknown_8f0ac=&scalar[2],.menu_page=&scalar[3],
                .dim_value=&scalar[4],.fade_step=&scalar[5],.fade_value=&scalar[6],.menu_state=&scalar[7],
                .replay_override=&replay_override,.exit_pending=&exit_pending,.attract_idle_ticks=&attract_idle_ticks,
                .birds=&setup_birds,.link_mode=link,.particles=&particles};
            ship_race_restart(&restart,ship_controller_clock(&poll,&frame));
            ship_racers_visual_reset(&runtime,&display,&game,&hud);
            assert(active_camera==&main_camera&&frame.nesting==0&&poll.clock==clock);
            assert(timing.clock==clock/10&&timing.previous_clock==clock/10&&timing.ticks==-1&&timing.auxiliary_clock==0);
            assert(timing.delta==77&&timing.pulse_clock==123);
            word(out,(uint32_t)timing.clock);word(out,(uint32_t)timing.previous_clock);word(out,(uint32_t)timing.ticks);word(out,(uint32_t)timing.auxiliary_clock);
            restart_raw(out,scalar,sizeof scalar);word(out,(uint8_t)replay_override);word(out,(uint8_t)exit_pending);word(out,(uint16_t)attract_idle_ticks);
            word(out,four_reserved);restart_raw(out,targeted,sizeof targeted);word(out,type8);
            word(out,restart_section(main_camera.section,o->ring));word(out,(uint16_t)field.active_count);
            restart_raw(out,o->order,sizeof o->order);restart_raw(out,o->active,sizeof o->active);
            word(out,engine.active);word(out,loading_sound.output_mode);
            restart_raw(out,loading_sound.samples,sizeof loading_sound.samples);
            sound_tables_capture(out,&loading_sound);
            if(loading_sound.reverb.enabled){assert(spu_read_reg(0x1f801d80)==0x3fc0&&spu_read_reg(0x1f801d82)==0x3fc0);}
            uint8_t wire[256]={0};roster_capture(wire,setup);
            restart_raw(out,countdown,sizeof *countdown);restart_raw(out,wire,sizeof wire);
            restart_raw(out,challenge,sizeof *challenge);restart_raw(out,scores,16*4);restart_raw(out,tallies,31);
            for(unsigned a=0;a<4;++a)restart_raw(out,arrays[a],16*4);
            assert(memcmp(expected_particles,o->particles,sizeof expected_particles)==0);
            assert(memcmp(expected_weapons,o->weapons,sizeof expected_weapons)==0);
            assert(memcmp(expected_entries,o->entries,sizeof expected_entries)==0);
            for(unsigned i=0;i<32;++i)word(out,o->particles[i].body.active);
            restart_raw(out,o->blocks,sizeof o->blocks);
            for(unsigned i=0;i<31;++i){word(out,(uint16_t)o->weapons[i].active);word(out,o->weapons[i].kind);}
            for(unsigned i=0;i<93;++i)word(out,(uint32_t)o->entries[i].reserved);
            for(unsigned i=0;i<15;++i){
                restart_racer_dump(out,&racers[i],&before[i],i,count);
                Ship *s=&ships[i];restart_raw(out,s,offsetof(Ship,unknown_94)+sizeof s->unknown_94);
                word(out,restart_section(s->section,o->ring));word(out,restart_section(s->last_section,o->ring));
                restart_raw(out,&s->flags,offsetof(Ship,unknown_169)+sizeof s->unknown_169-(offsetof(Ship,flags)));
            }
            bird_setup_dump(out,true,o->ring,o->faces,&o->root,bird_setups,bird_frames);
            word(out,bird_seed);
            for(unsigned i=0;i<32;++i){word(out,gte_read_data(live_gte,i));word(out,gte_read_ctrl(live_gte,i));}
            ++calls;
        }
    }
    ship_psyz_gte_bind(previous_gte);free(o);
    return calls;
}
#undef GUEST

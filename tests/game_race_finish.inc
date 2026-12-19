/* Complete finish transitions against unbound original 801274c4 instructions. */
#include "race_finish.h"
#include "sound_effects.h"
static void finish_camera(ViewCamera *a,Racer *b){(void)a;(void)b;abort();}
static void finish_chase(ViewCamera *a,Racer *b){(void)a;(void)b;abort();}
static void finish_replay(ViewCamera *a,Racer *b){(void)a;(void)b;abort();}
static void finish_autopilot(Ship *a,s32 b){(void)a;(void)b;abort();}
#undef GUEST
#define GUEST(x) (x)

typedef struct {
    Circuit circuit;
    TrackPoint points[96];
    TrackFace faces[64];
    Section ring[16];
    ViewObject objects[15];
    CallbackRecord weapons[30];
    uint8_t messages[345][32];
    uint8_t streams[2][0x3000];
} FinishOwners;

static void finish_racer_dump(FILE *out,const Racer *r,const Racer *before,const FinishOwners *o)
{
    racer_head_capture(out,r,0x34,0x5c);
    restart_raw(out,&r->feedback,sizeof r->feedback);
    assert(!r->engine_trail_bank&&!r->wingtip_trail_0&&!r->wingtip_trail_1&&!r->drawenv_page_0);
    assert(!r->drawenv_page_1&&!r->saved_f39c);
    /* A finish restarts a racer through ship_racer_restart, whose kept stores
     * include camera_right 160; the fixture fill is 0x5c5c. */
    const RetiredReset reset=r->camera_right==160?RETIRED_RESTART:RETIRED_FILL;
    restart_racer_runs(out,r,reset);
    restart_raw(out,&r->recording,offsetof(Recording,bits));
    restart_raw(out,&r->remote,offsetof(Recording,bits));
    assert(r->recording.bits==GUEST((u16 *)o->streams[0])&&r->remote.bits==GUEST((u16 *)o->streams[1]));
    assert(memcmp(&r->droid,&before->droid,sizeof r->droid)==0);
    assert(r->droid_model==before->droid_model);
    restart_racer_tail(out,r,reset);word(out,(u32)r->pickup_blink_timer);
    assert(r->camera==before->camera&&r->camera_transform==before->camera_transform&&r->target_section==before->target_section);
    unsigned callback=r->f39c==camera_trap?0:r->f39c==finish_camera?1:r->f39c==finish_chase?2:r->f39c==finish_replay?3:4;
    assert(callback<4);word(out,callback);
}
static unsigned race_finish_cases(FILE *out)
{
    FinishOwners *o=malloc(sizeof *o);PlayerProfile *profile=malloc(sizeof *profile);assert(o&&profile);
    CodeState entry_owner,*entry=&entry_owner;ChallengeResult challenge_owner,*challenge=&challenge_owner;
    CountdownState countdown_owner,*countdown=&countdown_owner;
    u32 score_owner[15],*scores=score_owner;u8 tally_owner[31],*tallies=tally_owner,league_owner[176],*league=league_owner;
    int16_t order_owner[16],*order=order_owner,control_owner[16],*controls=control_owner;
    LapSlot lap_owner[16],*laps=lap_owner;
    int32_t wreck_owner[16],energy_owner[31],previous_owner[16],extra_owner[16];
    int32_t *arrays[5]={wreck_owner,energy_owner,energy_owner+15,previous_owner,extra_owner};
    u8 movie_owner[8],*movie=movie_owner,target_owner[16],*targeted=target_owner;
    int32_t shade,selected;u8 elimination_active,special_reward,class_rewards[2]={0,0};
    const u8 *messages[347]={0};ShipResultNotes notes;
    ShipSoundSpatial spatial;ShipDrain drain={.targeted=targeted};
    Gte *live_gte=&gte,*previous_gte=ship_psyz_gte_bind(&gte);
    if(sizeof(void *)>4)assert((uintptr_t)o>UINT32_MAX&&(uintptr_t)profile>UINT32_MAX&&(uintptr_t)ships>UINT32_MAX);
    static FinishOwners before_owners;static Racer before_racers[15];
    unsigned calls=0;controller_seed=0x274c4;
    for(unsigned n=0;n<8*6*12;++n){
        const unsigned scenario=n%12,count=(unsigned[]){0,1,2,4,14,15}[n/12%6];
        const int32_t mode=(int32_t[]){0,1,6,7,8,99,-1,7}[n/72];
        const unsigned entrants=count+(count&&scenario==11),viewed=(n*7+3)%15;
        memset(o,0,sizeof *o);memset(racers,0x5c,15*sizeof *racers);memset(ships,0x6b,15*sizeof *ships);
        memset(cameras,0x39,15*sizeof *cameras);memset(profile,0x97,sizeof *profile);memset(entry,0x35,sizeof *entry);
        memset((u8 *)profile+0x1b80,0,0x21b0-0x1b80);memset(setup,0,sizeof *setup);
        memset(setup->local_p1_name,'A',8);memset(setup->local_p2_name,'B',8);
        memset(setup->remote_p1_name,'C',8);memset(setup->remote_p2_name,'D',8);
        setup->track_id=(u8)((unsigned[]){5,13,18,21}[scenario%4]);setup->speed_class=(u8)(scenario%4);setup->entrant_count=(u8)entrants;
        const u8 lap_limit=(u8)(scenario%4?3:0);
        memset(challenge,0,sizeof *challenge);challenge->kind=(u8)(scenario%4);challenge->slot=(u8)(scenario%8);
        memcpy(challenge->score,(u8[]){200,100,30},3);memcpy(challenge->place,(u8[]){1,2,3},3);
        memcpy(challenge->time,(u16[]){100,1000,3000},6);challenge->result=(u16)(scenario%2?0:199);
        memset(countdown,0x53,sizeof *countdown);countdown->halt=(u8[]){1,0,2,2}[scenario%4];
        countdown->run_on=(u8)(scenario%4==3);countdown->countdown_phase=(u8)(scenario%2);
        memset(league,0xf9,176);memset(movie,0xa3,8);memset(targeted,1,16);
        memset(tallies,0x67,31);
        for(unsigned a=0;a<5;++a)for(unsigned i=0;i<16;++i)arrays[a][i]=(int32_t)(0x12340000u+a*99+i);
        for(unsigned i=0;i<16;++i){order[i]=(int16_t)(i<count?i:0);controls[i]=(int16_t)(0x5400+i);laps[i]=(LapSlot){.pos=(int16_t)(i*17)};}
        if(entrants>2&&scenario%2){int16_t swap=order[0];order[0]=order[entrants-1];order[entrants-1]=swap;}
        for(unsigned i=0;i<96;++i)o->points[i]=(TrackPoint){(int32_t)i*50-1000,(int32_t)i*7-500,(int32_t)i*73+100};
        for(unsigned i=0;i<64;++i){for(unsigned j=0;j<4;++j)o->faces[i].point[j]=(int16_t)((i+j)%96);
            o->faces[i].flags=1;o->faces[i].normal=(Normal){0,-4096,0};}
        for(unsigned i=0;i<16;++i){
            o->ring[i]=(Section){.prev=GUEST(&o->ring[(i+15)%16]),.next=GUEST(&o->ring[(i+1)%16]),
                .pos={(int32_t)i*100,0,(int32_t)i*200},.face=(int16_t)(i*3),.face_count=3,.route=(int16_t)i};
        }
        o->circuit=(Circuit){96,64,16,GUEST(o->points),GUEST(o->faces),GUEST(o->ring),0,0,{0}};
        for(unsigned i=0;i<sizeof o->streams;++i)((u8 *)o->streams)[i]=(u8)(i*73+n*11);
        for(unsigned i=0;i<345;++i){snprintf((char *)o->messages[i],32,"finish-%03u",i);
            messages[i]=o->messages[i];
        }
        for(unsigned i=0;i<15;++i){
            Racer *r=&racers[i];Ship *s=&ships[i];
            r->control_type=(u8)(scenario%4==1?0:scenario%4==2?1:i%2);r->participant_enabled=(u8)(i%3!=2);
            r->ship_index=(u8)((i+viewed)%15);r->destroyed=(u8)(scenario==9?1:0);r->place=(u8)(i%3+1);
            r->engine_trail_bank=r->wingtip_trail_0=r->wingtip_trail_1=NULL;r->drawenv_page_0=NULL;
            r->drawenv_page_1=NULL;r->saved_f39c=NULL;r->f39c=camera_trap;
            r->camera=GUEST(&cameras[i]);r->camera_transform=NULL;r->target_section=NULL;
            r->recording.bits=GUEST((u16 *)o->streams[0]);r->remote.bits=GUEST((u16 *)o->streams[1]);
            cameras[i].object=GUEST(&o->objects[i]);cameras[i].section=GUEST(&o->ring[(i+1)%16]);
            s->section=GUEST(&o->ring[i%16]);s->last_section=GUEST(&o->ring[(i+1)%16]);
            s->pos=(VECTOR){(int32_t)i*100+17,13,(int32_t)i*200+37,0};s->flags=0xabc14044;
            if(scenario==8&&i%2)s->flags&=~0x40u;
            s->flags_ec=(u32)(scenario==3||scenario==4?0x8000|(scenario%2?4:0):0);
            s->lap_number=(s8)(scenario==1||scenario==2?lap_limit+1:(int[]){-1,0,3,4,127}[(i+scenario)%5]);
            s->race_progress=(int32_t)(i%3*17);s->race_time=(int32_t)(99+viewed*100+i);
            for(unsigned j=0;j<5;++j)s->lap_times[j]=(int32_t)(100+j*11+i);
            s->update_displacement=(s16)(i*123-700);s->speed_cap=(u16)(i*200+100);s->cls=(u8)(i%8);
            arrays[0][i]=scenario==5?10:scenario==6?1:scenario==7?-1:i%3==0?10:0;
            scores[i]=255-i*13;tallies[i]=(u8)(scenario==5||scenario==6?3:(i+scenario)%9);
            s->handler=(void (*)())ai_trap;
        }
        tallies[30]=(u8)(n/72==7?(scenario%2?0:255):7);
        for(unsigned i=0;i<30;++i){o->weapons[i].active=(s16)(i<15?50:0);o->weapons[i].ship_index=(u8)(i%15);
            o->weapons[i].kind=(u8[]){2,3,5,9,11}[i%5];o->weapons[i].kind_data[0]=(u8)((i+1)%15);}
        memset(&loading_sound,0,sizeof loading_sound);loading_sound.reverb.enabled=1;loading_sound.ready=1;
        loading_sound.driver=&ship_sound_spu;
        loading_sound.master_volume[0]=101;loading_sound.master_volume[1]=97;
        for(unsigned i=0;i<128;++i)loading_sound.samples[i]=(ShipSoundSample){0x2000+i*64,64,0,0,4096};
        for(unsigned i=0;i<24;++i){loading_sound.channels[i].owner=-1;loading_sound.slots[i].channel0=-1;loading_sound.slots[i].channel1=-1;}
        spu_reset();
        SpuInit();memset(&spatial,0,sizeof spatial);
        for(unsigned i=0;i<32;++i){spatial.source[i].sample=-1;spatial.slot[i][0]=spatial.slot[i][1]=-1;}
        for(unsigned i=0;i<64;++i)spatial.samples[i]=(int32_t)i;
        shade=77;selected=(int32_t)viewed;elimination_active=(u8)(scenario%3?0:9);special_reward=0;
        notes=(ShipResultNotes){.shown=5,.first=(u8 *)profile+0x22b0};
        runtime=(ShipRacerRuntime){.racers=racers,.ships=ships,.capacity=15,.count=(u16)count,
            .race_mode=mode,.viewport_mode=(int32_t)(scenario==10),.participant_mode=(u8)(scenario%3==0?0:2)};
        ShipRaceConstruction field={.ships=ships,.racers=racers,.circuit=&o->circuit,.laps=laps,
            .order=order,.start=o->ring,.race_mode=mode,.track=setup->track_id,.count=(u8)entrants,.resource_flags=(u8)(scenario%2)};
        ShipRaceRecords records={.ships=ships,.profile=profile,.entry=entry,.setup=setup,.mode=mode,
            .primary=(int32_t)viewed,.secondary=2,.third=3,.challenge_kind=challenge->kind,.laps=lap_limit};
        ShipProgressionAwards progression={.profile=profile,.entry=entry,.notes=&notes,.messages=messages,
            .special_reward=&special_reward,.class_rewards=class_rewards,.mode=mode};
        ShipRaceAwards awards={.progression=&progression,.ships=ships,.racers=racers,.selected=&racers[(viewed+4)%15],
            .scores=scores,.setup=setup,.challenge=challenge,.split=(int32_t)(scenario==10)};
        ShipRecordingSave recording={.racers=racers,.ships=ships,.selected=&selected,.result_pending=movie+5};
        ShipRacePoints points={.ships=ships,.racers=racers,.order=order,.count=(u8)entrants,
            .league=league,.league_bytes=176,.round=(u8)(scenario%2),.mode=mode};
        ShipWeapons weapons={.records=o->weapons,.ships=ships,.racers=racers,.sound=&loading_sound,.spatial=&spatial,
            .viewed=(int32_t)viewed,.countdown=ship_countdown(countdown->halt,countdown->countdown_phase),.drain=&drain};
        ShipRaceFinish finish={.field=&field,.runtime=&runtime,.setup=setup,.countdown=countdown,.challenge=challenge,
            .playback_mode=(int32_t)(scenario%3),
            .tallies=tallies,.wrecks=arrays[0],.energy=arrays[1],.energy_fraction=arrays[2],.previous_energy=arrays[3],
            .energy_display=arrays[4],.controls=controls,.shade=&shade,.elimination_active=&elimination_active,
            .weapons=&weapons,.records=&records,.awards=&awards,.recording=&recording,.points=&points,
            .restart={camera_trap,player_trap,ai_trap},.autopilot=(void (*)())finish_autopilot,
            .camera=finish_camera,.chase=finish_chase,.replay=finish_replay};
        for(unsigned pass=0;pass<2;++pass){
            if(pass){for(unsigned i=0;i<count;++i)tallies[i]=tallies[30];countdown->halt=0;}
            before_owners=*o;memcpy(before_racers,racers,sizeof before_racers);
            int16_t order_before[16];LapSlot laps_before[16];u32 scores_before[15];
            memcpy(order_before,order,sizeof order_before);memcpy(laps_before,laps,sizeof laps_before);
            memcpy(scores_before,scores,sizeof scores_before);
            for(unsigned i=0;i<32;++i){gte_write_data(live_gte,i,0x13579bdfu+i*977u);gte_write_ctrl(live_gte,i,0x2468ace0u-i*613u);}
            word(out,n);word(out,pass);
            loading_spu_write_count=0;loading_spu_capture=true;
            weapons.countdown=ship_countdown(countdown->halt,countdown->countdown_phase);
            ship_race_finish(&finish,live_gte);
            ship_sound_update(&loading_sound,ship_countdown(countdown->halt,countdown->countdown_phase));
            word(out,(u32)shade);word(out,elimination_active);word(out,special_reward);word(out,notes.shown);
            const u8 *identities[]={notes.first,notes.second,notes.third,notes.fourth};
            for(unsigned i=0;i<4;++i)word(out,identities[i]?SCREEN_PROFILE+(u32)(identities[i]-(u8 *)profile):0);
            sound_tables_capture(out,&loading_sound);
            word(out,loading_sound.voice_cursor);word(out,loading_sound.release_mask);
            restart_raw(out,&spatial,sizeof spatial);
            loading_spu_capture=false;word(out,(u32)loading_spu_write_count);
            restart_raw(out,loading_spu_writes,loading_spu_write_count*sizeof loading_spu_writes[0]);
            restart_raw(out,profile,sizeof *profile);restart_raw(out,entry,sizeof *entry);restart_raw(out,challenge,sizeof *challenge);
            uint8_t wire[256]={0};roster_capture(wire,setup);
            restart_raw(out,countdown,sizeof *countdown);restart_raw(out,wire,sizeof wire);restart_raw(out,movie,8);
            restart_raw(out,tallies,31);restart_raw(out,league,176);restart_raw(out,controls,16*2);restart_raw(out,targeted,16);
            for(unsigned a=0;a<5;++a)restart_raw(out,arrays[a],16*4);
            assert(memcmp(o->messages,before_owners.messages,sizeof o->messages)==0);
            assert(memcmp(order,order_before,sizeof order_before)==0&&memcmp(laps,laps_before,sizeof laps_before)==0);
            assert(memcmp(scores,scores_before,sizeof scores_before)==0);
            assert(memcmp(o->points,before_owners.points,sizeof o->points)==0&&memcmp(o->faces,before_owners.faces,sizeof o->faces)==0);
            assert(memcmp(o->ring,before_owners.ring,sizeof o->ring)==0&&memcmp(&o->circuit,&before_owners.circuit,sizeof o->circuit)==0);
            restart_raw(out,o->streams,sizeof o->streams);
            for(unsigned i=0;i<30;++i){
                CallbackRecord expected=before_owners.weapons[i];expected.active=o->weapons[i].active;
                assert(memcmp(&expected,&o->weapons[i],sizeof expected)==0);word(out,(u16)o->weapons[i].active);
            }
            for(unsigned i=0;i<15;++i){
                finish_racer_dump(out,&racers[i],&before_racers[i],o);
                restart_raw(out,&ships[i],offsetof(Ship,handler));
                word(out,restart_section(ships[i].section,o->ring));word(out,restart_section(ships[i].last_section,o->ring));
                restart_raw(out,&ships[i].flags,offsetof(Ship,unknown_169)+sizeof ships[i].unknown_169- offsetof(Ship,flags));
                unsigned handler=ships[i].handler==(void (*)())ai_trap?0:ships[i].handler==(void (*)())player_trap?1:
                    ships[i].handler==(void (*)())finish_autopilot?2:3;
                assert(handler<3);word(out,handler);
                assert(cameras[i].object==GUEST(&o->objects[i])&&!o->objects[i].rotation);
                word(out,restart_section(cameras[i].section,o->ring));
                /* Retail +0x08..+0x1f; retired +0x0e, +0x1a and +0x1d hold the 0x39 camera fill. */
                static const u8 fill[6]={0x39,0x39,0x39,0x39,0x39,0x39};
                restart_raw(out,cameras[i].rot,6);restart_raw(out,fill,6);restart_raw(out,cameras[i].lag,6);
                restart_raw(out,fill,2);restart_raw(out,&cameras[i].flag_1c,1);restart_raw(out,fill,3);
                restart_raw(out,&o->objects[i],0x44);
            }
            for(unsigned i=0;i<32;++i){word(out,gte_read_data(live_gte,i));word(out,gte_read_ctrl(live_gte,i));}
            ++calls;
        }
    }
    ship_psyz_gte_bind(previous_gte);free(profile);free(o);
    return calls;
}
#undef GUEST

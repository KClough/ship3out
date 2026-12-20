/* Real original caller/callees versus native scene stepping. No bindings,
 * HAL overrides, guest-stack seeds or acceptance-mask changes. The approved
 * colour-code departure has separate native emission expectations. */
#include "event_scene.h"
#include "full_effects.h"
#include "rescue_droid.h"
#include "event_data.h"
#include "asset.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static ShipEventScene scene;
static ShipAnimationAssets assets;
static ShipSoundGeometry geometry;
static ShipEventContext dispatch;
static ShipRenderer renderer;
static uint32_t shared_words[256];
static ShipClipInput clip;
static ShipGameRenderer game;
static ShipModelQueue models;
static Gte native_gte;
static ShipFullEffects full;

enum { COUNT=20, SECTION_COUNT=4 };
static EventScript *scripts;
static ObjectHeader *objects;
static TransformObject *transforms;
static ShipEventRenderState *states;
static Section *sections;
static TrackObject *tracks;
static uint8_t (*streams)[64];
static FILE *output;
static unsigned cases;
static void word(uint32_t value){uint8_t b[4];ship_asset_put32(b,value);assert(fwrite(b,4,1,output)==1);}
static void raw(const void *p,size_t n){assert(fwrite(p,n,1,output)==1);}
static void *link(unsigned kind,unsigned i)
{
    return kind==0?(void *)&scripts[i]:kind==1?(void *)&objects[i]:kind==2?(void *)&transforms[i]:
        kind==3?(void *)&sections[i]:(void *)&tracks[i];
}
static uint32_t identity(unsigned kind,const void *p)
{
    if(!p)return 0;
    for(unsigned i=0;i<(kind<3?COUNT:SECTION_COUNT);++i)if(p==link(kind,i))return i+1;
    fprintf(stderr,"unowned event-step link kind=%u pointer=%p\n",kind,p);abort();
}
static Gte *gte_state(void)
{
    return &native_gte;
}
/* Each case can flush once. Keep the slot identities across overwrite;
 * the projected matrices themselves survive until the next flush. */
static const ObjectHeader *flushed[64];
static void before_push(void)
{
    if(models.count!=64)return;
    assert(!flushed[0]);
    memcpy(flushed,models.nodes,sizeof flushed);
}

static void setup(int16_t count,int32_t mode,unsigned walk,unsigned preset,unsigned header,
                  int32_t elapsed,unsigned mirrored)
{
    memset(scripts,0,COUNT*sizeof *scripts);memset(objects,0,COUNT*sizeof *objects);
    memset(transforms,0,(COUNT+1)*sizeof *transforms);memset(states,0,COUNT*sizeof *states);
    memset(sections,0,SECTION_COUNT*sizeof *sections);memset(tracks,0,SECTION_COUNT*sizeof *tracks);
    memset(streams,0,COUNT*sizeof *streams);
    TransformObject *root=&transforms[COUNT];root->local_m00=root->local_m11=root->local_m22=4096;
    for(unsigned i=0;i<SECTION_COUNT;++i){
        sections[i].next=link(3,(i+1)%SECTION_COUNT);sections[i].prev=link(3,(i+3)%SECTION_COUNT);
        sections[i].pos[0]=(int32_t)i*2048;sections[i].pos[1]=-(int32_t)i*321;
        sections[i].pos[2]=-(int32_t)i*1536;sections[i].visibility_stamp=0x100|header;
        ship_track_object_set_stamp(&tracks[i], 0x100 | header);
    }
    for(unsigned i=0;i<COUNT;++i){
        objects[i].transform=link(2,i);scripts[i].obj=link(1,i);
        objects[i].list.table=(VariableRecordTableEntry *)(streams[i]+32);
        objects[i].list.records=(VariableRecord *)(streams[i]+48);
        transforms[i].local_m00=transforms[i].local_m11=transforms[i].local_m22=4096;
        transforms[i].local_tx=sections[i%4].pos[0];transforms[i].local_ty=sections[i%4].pos[1];
        transforms[i].local_tz=sections[i%4].pos[2];transforms[i].parent=link(2,COUNT);
        scripts[i].base.t[0]=transforms[i].local_tx;scripts[i].base.t[1]=transforms[i].local_ty;
        scripts[i].base.t[2]=transforms[i].local_tz;
        states[i].index=(int16_t)i;states[i].slot=i%3==0?(int16_t)i:-1;
        states[i].flags=i%2==0?(i%4==0?6:2):1;
        if(states[i].flags&2){
            states[i].target.section=link(3,(i+1)%SECTION_COUNT);
            streams[i][0]=8;ship_asset_put32(streams[i]+1,20);
            ship_asset_put32(streams[i]+5,2048);ship_asset_put32(streams[i]+9,(uint32_t)-321);
            ship_asset_put32(streams[i]+13,(uint32_t)-1536);streams[i][17]=3;
            scripts[i].active[0]=18;
            scripts[i].stream[0]=streams[i];
        }else states[i].target.object=link(4,i%SECTION_COUNT);
    }
    Gte *g=gte_state();gte_reset(g);
    for(unsigned i=0;i<32;++i){gte_write_data(g,i,0x5b329400u+i*0x10321u);gte_write_ctrl(g,i,0x83b6a100u+i*0x13421u);}
    memset(&geometry,0x5b,sizeof geometry);memset(&scene,0,sizeof scene);scene.states=states;
    assets=(ShipAnimationAssets){.scripts=scripts,.count=count};dispatch=(ShipEventContext){.mirrored=(uint8_t)mirrored};
    memset(&clip,0,sizeof clip);renderer=(ShipRenderer){.gte=g,.clip=&clip,.shared=shared_words};
    game=(ShipGameRenderer){.renderer=&renderer,.frame=0x100,.aspect=256,.screen=256};
    memset(&models,0,sizeof models);models.count=(int32_t)preset;
    memset(flushed,0,sizeof flushed);
    for(unsigned i=0;i<64;++i){models.nodes[i]=i<preset?&objects[i%COUNT]:NULL;
        models.modes[i]=i<preset?(uint8_t)(i%3):0xcc;models.colors[i]=0x12340000u+i;}
    event_script_timer=elapsed;event_updates_active=0;
    (void)mode;(void)walk;
}
static void capture(void)
{
    for(unsigned i=0;i<COUNT;++i){
        word((uint16_t)states[i].index);word((uint16_t)states[i].slot);word(states[i].flags);
        word(states[i].flags&2?identity(3,states[i].target.section):identity(4,states[i].target.object));
        raw(&scripts[i].flags,4);raw(scripts[i].matrix,sizeof scripts[i].matrix);raw(&scripts[i].base,sizeof scripts[i].base);
        static const uint8_t retired[12]; /* Retail +0x68..+0x73: setup's zero fill. */
        raw(retired,sizeof retired);
        raw(scripts[i].active,sizeof scripts[i].active);raw(scripts[i].pos,sizeof scripts[i].pos);
        raw(scripts[i].counter,sizeof scripts[i].counter);raw(scripts[i].counter_pad,sizeof scripts[i].counter_pad);
        raw(scripts[i].last,sizeof scripts[i].last);raw(scripts[i].pending,sizeof scripts[i].pending);
        raw(scripts[i].pending_pad,sizeof scripts[i].pending_pad);
        TransformObject retail=transforms[i];
        for(unsigned q=0;q<64;++q)if(flushed[q]==&objects[i]){
            memcpy(retail.cached_transform,&models.projected[q],sizeof retail.cached_transform);
            /* Slot zero was placed before the capacity flush. Later
             * placements can dirty the resident transform again. */
            retail.transform_dirty=0;
            for(int j=1;j<models.count;++j)
                if(models.nodes[j]==&objects[i])retail.transform_dirty=transforms[i].transform_dirty;
        }
        raw(&retail,68);
    }
    word(event_updates_active);word((uint32_t)models.count);raw(geometry.positions,sizeof geometry.positions);
    for(unsigned i=0;i<64;++i){word(identity(1,models.nodes[i]));word(models.modes[i]);word(models.colors[i]);}
    Gte *g=gte_state();for(unsigned i=0;i<32;++i){word(gte_read_data(g,i));word(gte_read_ctrl(g,i));}
}
static ShipEventResult step(const ShipEventFrame *frame,bool draw)
{
    ShipEventPose pose={0};
    while(ship_event_scene_next(&scene,&assets,frame,&pose)){
        if(draw){
            ShipEventModel model;
            ship_event_sample(&model,frame,&pose);
            if(model.visible)before_push();
            ship_event_model(&game,&models,&model);
        }
    }
    return pose.result;
}
static void visit(int32_t mode,unsigned walk,bool error)
{
    uint8_t before[COUNT][64];memcpy(before,streams,sizeof before);
    ShipEventFrame frame={.dispatch=&dispatch,.sound_geometry=&geometry,
        .frame=game.frame,.mode=mode,.walk_mode=(int32_t)walk};
    assert(step(&frame,true)==(error?SHIP_EVENT_DIVISOR_ZERO:SHIP_EVENT_OK));
    assert(memcmp(before,streams,sizeof before)==0);word(error);capture();++cases;
}
/* Rescue droid draw 800f0264: the fixed script 8017f84c dispatched under
 * texture base 8017f848 (801732d8 restored), then every riding/returning
 * racer's model posed and queued in mode 0, through the 64-entry flush. */
static unsigned droid_draws,droid_queued;
static void droid_draw_case(unsigned n,unsigned preset)
{
    setup(5,0,0,preset,n%4,19,n&1);
    const unsigned k=n%5;const uint16_t base=(uint16_t)(0x40+n);
    static Racer native_racers[15];Racer *racers=native_racers;
    memset(racers,0x5c,15*sizeof *racers);
    uint32_t seed=0x9e3779b9u*(n+1);
    for(unsigned i=0;i<15;++i){
        ShipDroid *d=&racers[i].droid;
        seed=seed*1103515245u+12345u;d->state=(uint8_t)((seed>>16)%5);
        d->pos=(VECTOR){(int32_t)(seed>>8)%40000-20000,(int32_t)(seed%3000)-1500,(int32_t)(seed>>4)%40000-20000,0};
        seed=seed*1103515245u+12345u;
        d->yaw=(int16_t)seed;d->pitch=(int16_t)(seed>>16);d->roll=(int16_t)(seed>>5);
        racers[i].droid_model=link(1,(i*3+n)%COUNT);
    }
    static Racer before[15];memcpy(before,racers,sizeof before);
    unsigned riding=0;for(unsigned i=0;i<15;++i)riding+=racers[i].droid.state==2||racers[i].droid.state==3;
    ShipEventContext context=dispatch;context.texture_base=base;
    assert(ship_event_dispatch(&context,&scripts[k])==SHIP_EVENT_OK);
    for(unsigned i=0;i<15;++i){
        ShipModelPose model;
        if(ship_droid_pose(&racers[i],&model)){
            before_push();
            ship_droid_model(&game,&models,&model,i);
        }
    }
    assert(!memcmp(racers,before,sizeof before));
    word(n);word(base);capture();++cases;++droid_draws;droid_queued+=riding;
}
static void emission_cases(void)
{
    /* Golden values observed by executing original 800ef038 and its actual
     * spawners, seed 12345670, track kind 3, origin zero. Retail CODE was
     * unwritten (68/69 in that observation); only G's approved CODE is zero.
     * All other bytes, including record padding and untouched slots, matter. */
    static const int32_t position[3][3]={{40,0,-52},{-52,0,30},{13,0,7}};
    static const int16_t velocity[3][3]={{1,60,7},{5,78,0},{-7,80,1}};
    static const uint32_t colors[3]={0x20150f,0x201009,0x20100c};
    static const uint8_t sizes[3]={3,2,1};
    for(unsigned c=0;c<10;++c){
        setup(1,0,0,0,c==7?0:2,0,0);dispatch.track_kind=c==5?2:3;
        ParticlePoolRecord records[32],expected_records[32];
        ShipEventStorage events,expected_events;
        memset(records,0x5b,sizeof records);memset(expected_records,0x5b,sizeof expected_records);
        memset(&events,0x5b,sizeof events);events.index=254;events.mask=255;
        ship_effect_event_reindex(&events);expected_events=events;
        ShipParticleStorage particles={.records=records,.free_count=c==3?0:1,.free_indices={5}};
        uint32_t random=c==4?0x12345678:0x12345670,expected_random=random;
        scene.emitters.count=1;
        scene.emitters.entries[0]=(ShipEventEmitter){.kind=c==0?2:c==2?3:c==8?4:1,
            .script=c==6?&scripts[1]:&scripts[0],.offset={100,(uint32_t)-200,300}};
        if(c==9){scene.emitters.count=2;scene.emitters.entries[1]=scene.emitters.entries[0];
            scene.emitters.entries[0].kind=2;scene.emitters.entries[0].script=&scripts[1];}
        if(c==0){
            expected_events.index=1;expected_random=0xde581c20;
            for(unsigned i=0;i<3;++i){EventRec48 *r=&expected_events.records[(255+i)&255];
                ++expected_events.lifetimes[(255+i)&255];
                for(unsigned a=0;a<3;++a){r->data[a]=(uint32_t)position[i][a];
                    r->h_a[a]=(uint16_t)velocity[i][a];r->h_b[a]=0;}
                r->src_word=colors[i];r->word_24=0;r->stack_arg1=63;
                r->pad_2c=0;r->id=0;r->stack_arg2=sizes[i];r->active=1;
            }
        }else if(c==1||c==2||c==9){
            expected_random=0xfc09d59c;ParticleRecord *r=&expected_records[5].body;
            r->data0=100;r->data1=(uint32_t)-200;r->data2=300;
            r->velocity_x=(uint16_t)-4;r->velocity_y=(uint16_t)-174;r->velocity_z=7;
            r->acceleration_x=r->acceleration_y=r->acceleration_z=0;r->src_word=0x465d4b;r->section=NULL;
            r->progress=0;r->progress_rate=127;r->id=2;r->stack_arg0=288;r->stack_arg1=16;
            r->active=1;r->rotation=1436;r->spin=(uint32_t)-7;
        }else if(c==3)expected_random=0xe198b1a9;
        else if(c==4)expected_random=0x98b898fc;
        ShipEventFrame frame={.dispatch=&dispatch,.sound_geometry=&geometry,
            .frame=game.frame,.particles=&particles,.events=&events,.random_state=&random};
        const ShipParticleStorage initial_particles=particles;
        const ShipEventStorage initial_events=events;
        const uint32_t seed=random;
        assert(step(&frame,true)==SHIP_EVENT_OK);
        assert(random==expected_random);assert(memcmp(&events,&expected_events,sizeof events)==0);
        assert(memcmp(records,expected_records,sizeof records)==0);
        assert(particles.index==0 && particles.free_count==((c==1||c==2||c==3||c==9)?0u:1u));
        assert(particles.free_indices[0]==5);

        /* Repeat the golden case as a shared miss. A native rejection on
         * the first view must not earn a second roll on the hidden view. */
        if(c==7)continue;
        ParticlePoolRecord private_records[32];
        memset(private_records,0x5b,sizeof private_records);
        full.particles=initial_particles;
        full.particles.records=private_records;
        full.events=initial_events;
        full.random=seed;
        full.seen_emitters=0;
        frame.full=&full;
        for(unsigned i=0;i<SECTION_COUNT;++i)sections[i].visibility_stamp=0;
        assert(step(&frame,true)==SHIP_EVENT_OK);
        assert(full.random==seed);
        frame.last_view=true;
        assert(step(&frame,true)==SHIP_EVENT_OK);
        assert(full.random==expected_random && full.particles.free_count==particles.free_count);
        assert(!memcmp(private_records,expected_records,sizeof private_records));
        assert(!memcmp(&full.events,&expected_events,sizeof expected_events));
        assert(random==expected_random && !memcmp(records,expected_records,sizeof records));
        assert(!memcmp(&events,&expected_events,sizeof events));
        if(c==3||c==4){
            full.random=0x12345670;
            full.particles.free_count=1;
            random=seed;
            frame.last_view=false;
            for(unsigned i=0;i<SECTION_COUNT;++i)sections[i].visibility_stamp=0x102;
            assert(step(&frame,true)==SHIP_EVENT_OK);
            frame.last_view=true;
            for(unsigned i=0;i<SECTION_COUNT;++i)sections[i].visibility_stamp=0;
            assert(step(&frame,true)==SHIP_EVENT_OK);
            assert(random==expected_random && full.random==0x12345670 && full.particles.free_count==1);
        }
    }
    puts("native emission: exact original-derived RGB/motion/life/spin/RNG, approved CODE=0, ring wrap, free-pool exhaustion, visibility/track/identity gates and untouched record bytes");
}
static void emission_before_fault(void)
{
    /* A flush can intervene between the pose and its emitters. A later
     * dispatch fault must neither suppress nor repeat the first emission. */
    setup(3,0,0,64,3,19,0);
    ship_asset_put32(streams[2]+1,0);
    scene.emitters.count=2;
    scene.emitters.entries[0]=(ShipEventEmitter){.script=&scripts[0],.kind=2};
    scene.emitters.entries[1]=(ShipEventEmitter){.script=&scripts[2],.kind=2};
    ShipEventStorage events={.mask=255};
    uint32_t random=0x12345670;
    ShipEventFrame frame={.dispatch=&dispatch,.sound_geometry=&geometry,.frame=game.frame,
        .events=&events,.random_state=&random};
    ShipEventPose pose={0};
    assert(ship_event_scene_next(&scene,&assets,&frame,&pose));
    ShipEventModel model;
    ship_event_sample(&model,&frame,&pose);
    ship_event_model(&game,&models,&model);
    assert(events.index==0 && random==0x12345670);
    assert(ship_event_scene_next(&scene,&assets,&frame,&pose));
    assert(events.index==3 && random==0xde581c20);
    ship_event_sample(&model,&frame,&pose);
    ship_event_model(&game,&models,&model);
    assert(!ship_event_scene_next(&scene,&assets,&frame,&pose));
    assert(pose.result==SHIP_EVENT_DIVISOR_ZERO && events.index==3 && random==0xde581c20);
}
static void split_fountains(bool draw)
{
    /* Two offsets on one stationary object. Switch which camera sees it,
     * lose both, then regain both. Private records survive the handoff. */
    setup(2,0,0,0,0,0,0);
    scene.emitters.count=16;
    scene.emitters.entries[0]=(ShipEventEmitter){.script=&scripts[1],.kind=2};
    scene.emitters.entries[15]=(ShipEventEmitter){.script=&scripts[1],.kind=2,.offset={0,999,0}};
    ShipEventStorage events={.mask=255};
    uint32_t random=0x12345670;
    full.events=events;
    full.random=random;
    ShipEventFrame frame={.dispatch=&dispatch,.sound_geometry=&geometry,.frame=game.frame,
        .events=&events,.random_state=&random,.full=&full};
    const unsigned masks[]={1,0,2,3};
    unsigned native=0;
    for(unsigned i=0;i<4;++i){
        full.seen_emitters=0;
        for(unsigned view=0;view<2;++view){
            frame.mode=view?2:1;
            frame.last_view=view==1;
            bool visible=(masks[i]&(1u<<view))!=0;
            ship_track_object_set_stamp(&tracks[1],visible?0x100|view:0);
            assert(step(&frame,draw)==SHIP_EVENT_OK);
            if(visible)native+=6;
            assert((unsigned)events.index==native);
            assert(full.events.index==((i>1||(i==1&&view))?6:0));
        }
        if(i==1)assert(random==full.random);
    }
    for(unsigned j=1;j<=6;++j){
        assert(full.events.records[j].data[1]==(uint32_t)transforms[1].local_ty);
        assert(!memcmp(&events.records[j],&full.events.records[j],sizeof(EventRec48)));
    }
}
/* The second placement precedes the full-queue flush. A later, unqueued
 * placement must not move the pose retained in the new batch. */
static void shared_droid_pose(void)
{
    setup(1,0,0,63,0,0,0);
    Racer racer={.droid_model=&objects[0]};
    racer.droid.state=2;
    ShipModelPose pose;
    racer.droid.pos.vx=100;
    assert(ship_droid_pose(&racer,&pose));
    ship_droid_model(&game,&models,&pose,0);
    racer.droid.pos.vx=300;
    assert(ship_droid_pose(&racer,&pose));
    ship_droid_model(&game,&models,&pose,1);
    assert(models.projected[63].t[0]==300);
    racer.droid.pos.vx=500;
    assert(ship_droid_pose(&racer,&pose));
    ship_game_render_models(&game,&models);
    assert(models.projected[0].t[0]==300);
}

int main(int argc,char **argv)
{
    assert(argc==2);output=fopen(argv[1],"wb");assert(output);
    scripts=calloc(COUNT,sizeof *scripts);objects=calloc(COUNT,sizeof *objects);transforms=calloc(COUNT+1,sizeof *transforms);
    states=calloc(COUNT,sizeof *states);sections=calloc(SECTION_COUNT,sizeof *sections);tracks=calloc(SECTION_COUNT,sizeof *tracks);
    streams=calloc(COUNT,sizeof *streams);assert(scripts && objects && transforms && states && sections && tracks && streams);
#if UINTPTR_MAX>UINT32_MAX
    assert((uintptr_t)scripts>UINT32_MAX && (uintptr_t)states>UINT32_MAX);
#endif
    const int16_t counts[]={0,1,5,20};const unsigned presets[]={0,63,64};
    const int32_t elapsed[]={0,19,20,21};
    for(unsigned c=0;c<4;++c)for(unsigned mode=0;mode<2;++mode)for(unsigned walk=0;walk<2;++walk)
        for(unsigned p=0;p<3;++p)for(unsigned header=0;header<4;++header)for(unsigned time=0;time<4;++time){
            if(c==0 && (mode||walk||p||header||time))continue;
            setup(counts[c],(int32_t)mode,walk,presets[p],header,elapsed[time],time&1);
            visit((int32_t)mode,walk,false);
        }
    setup(-1,0,0,0,2,19,0);visit(0,0,false);
    setup(5,-1,UINT32_MAX,63,3,19,1);visit(-1,UINT32_MAX,false);
    setup(20,0,0,0,2,19,0);
    scene.states=NULL;ShipEventPose pose={0};
    assert(!ship_event_scene_next(&scene,NULL,NULL,&pose) && pose.result==SHIP_EVENT_OK);
    visit(0,0,false);
    for(unsigned mirrored=0;mirrored<2;++mirrored){
        setup(5,0,1,63,3,19,mirrored);ship_asset_put32(streams[2]+1,0);
        visit(0,1,true);
    }
    for(unsigned n=0;n<120;++n)droid_draw_case(n,presets[n%3]);
    printf("rescue droid draw: %u original/native calls, %u models posed and queued\n",droid_draws,droid_queued);
    assert(droid_queued);
    printf("event scene step: %u real original/native coupled visits, source positions, section walks, full queue/transform/script/GTE state and partial BREAK-7 effects\n",cases);
    assert(fclose(output)==0);
    shared_droid_pose();
    emission_cases();
    emission_before_fault();
    split_fountains(true);
    split_fountains(false);
    free(streams);free(tracks);free(sections);free(states);free(transforms);free(objects);free(scripts);
    return 0;
}

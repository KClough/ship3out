/* Smoke tests for resident helpers; not a retail capture comparison. */
#include "resident_game.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

int main(void)
{
    uint8_t table[256], a[9], d[9];
    for(unsigned i=0;i<256;++i)table[i]=(uint8_t)(255u-i);
    for(unsigned i=0;i<9;++i)a[i]=(uint8_t)i;
    ship_challenge_characters(table,a,d);
    for(unsigned i=0;i<8;++i)assert(d[i]==255u-i);
    assert(d[8]==0);

    CircuitConfig *config=calloc(1,sizeof *config);
    assert(config);config->route_camera_gate=17;
    ship_circuit_config_clear(config);assert(config->route_camera_gate==0);free(config);
    assert(!ship_recording_legacy_result() && !ship_recording_secondary_result());
    char *mixed[]={"A","B"}, *upper[]={"AA","BB"};
    assert(ship_team_name(mixed,upper,1,0)==mixed[1]);
    assert(ship_artist_name(mixed,upper,0,1)==upper[0]);
    int32_t deferred=99;ship_controller_clear_deferred(&deferred);assert(deferred==0);
    uint32_t claim=8;assert(ship_claim_once(&claim)==1 && !claim);
    assert(ship_claim_once(&claim)==0);

    Racer *racers=calloc(15,sizeof *racers);assert(racers);
    Recording *r=calloc(1,sizeof *r),*other=calloc(1,sizeof *other);assert(r && other);
    uint16_t *bits=malloc(0x3000),*other_bits=malloc(0x3000);assert(bits && other_bits);
    memset(bits,0x96,0x3000);memset(other_bits,0x96,0x3000);
    r->bits=bits;other->bits=other_bits;
    const RosterEntry setup={.track_id=7,.speed_class=2,.entrant_count=9};
    uint8_t classes[15],ships[15];
    for(unsigned i=0;i<15;++i){classes[i]=i;ships[i]=14u-i;}
    uint16_t views[2][3]={{0,0x8fef,0},{0,0x8ff1,0}};
    int32_t selected=3,pending=1,remote_mode=7;
    ShipRecordingInit in={0};
    /* 80104858 begins Racer+0x204 (remote), 801048f8 Racer+0x118 (local). */
    in.racers=racers;in.count=15;in.remote[2]=r;in.local[2]=other;
    in.setup=&setup;in.classes=classes;in.ships=ships;in.views=views;
    in.seed_a=0x12345678;in.seed_b=0x9abcdef0;
    in.viewed=2;in.phase=1;in.selected=&selected;
    in.remote_pending=&pending;in.remote_mode=&remote_mode;
    racers[2].control_kind=3;racers[2].control_type=0;racers[2].participant_enabled=1;
    for(unsigned i=0;i<15;++i)if(i!=2)racers[i].control_type=1;
    ship_recording_begin_remote(&in);
    assert(selected==1 && r->cursor==0 && r->clock==999999);
    assert(other->clock==0 && other_bits[0]==0x9696);
    assert(r->rng_seed==in.seed_a && r->pickup_rng_state==in.seed_b);
    assert(r->modes[0]==3 && r->track_id==7 && r->speed_class==2);
    assert(r->extra==0 && !memcmp(r->classes,classes,15));
    assert(!memcmp(r->ships,ships,15));
    for(unsigned i=0;i<0x1800;++i)assert(bits[i]==0);
    memset(bits,0x56,0x3000);r->clock=5;
    ship_recording_begin_local(&in,1);
    assert(!pending && remote_mode==2 && other_bits[0]==0 && other_bits[0x17ff]==0 && other->clock==999999);
    assert(r->clock==5 && bits[0]==0x5656);
    free(bits);free(other_bits);free(r);free(other);free(racers);

    ShipResidentPool pools[3]={0};
    uint8_t block[17];ship_resident_pool_register(pools,1,block,17);
    assert(pools[1].base==block && pools[1].capacity==16 && pools[1].cursor==0);
    VECTOR pos={0};assert(ship_legacy_count_guard(pos,-1)==-1);
    uint8_t p[12]={10,1,2,3,4,5,6,7,8,9,10,11};
    assert(ship_primitive_swap(p,NULL,NULL)==0);
    assert(p[2]==3 && p[3]==2 && p[8]==9 && p[9]==8);
    assert(ship_primitive_swap((uint8_t[]){1},NULL,NULL)==0);
    Racer *active=calloc(15,sizeof *active);assert(active);
    assert(ship_racers_all_inactive(active,0)==1);
    assert(ship_racers_all_inactive(active,15)==0);
    active[0].destroyed=1;for(unsigned i=1;i<15;++i)active[i].control_type=1;
    assert(ship_racers_all_inactive(active,15)==1);free(active);

    ShipSceneSelectionSub sub={0};
    ShipSceneSelection rec={.sub=&sub},*selected_record=NULL;
    ship_scene_select(&rec,&selected_record,0,0xbeef);
    assert(selected_record==&rec && sub.value==0xbeef);
    ship_scene_select(&rec,&selected_record,1,42);
    assert(selected_record==NULL && sub.value==0xbeef);
    uint16_t mask[8][6]={0};ShipControllerMasks mapper={0};
    for(unsigned i=0;i<8;++i)mapper.table[i]=mask[i];
    ship_controller_masks_initialize(&mapper);
    assert(mask[0][0]==0x1000 && !mask[0][1] && mask[0][2]==0x1000);
    assert(mask[1][3]==0x2000 && mask[1][4]==0x8ff0);
    assert(mask[5][1]==0x8ff1 && mask[5][5]==0x4000);
    return 0;
}

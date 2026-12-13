/* Finish awards 800ff7b8, including real propagation and shared note backing. */
static unsigned race_awards_cases(FILE *out)
{
 enum { MESSAGES=345, WIDTH=64, CHALLENGES=4*2*8*12, ALIASES=64,
        NORMAL=22*4*8, GATES=24, CASES=CHALLENGES+ALIASES+NORMAL+GATES };
 static const u8 grades[]={0,1,2,3,0x80,0xff};
 static const u8 places[]={1,2,3,4,0,255,1,2,3,4,0,1};
 static const u32 score_values[]={255,200,100,30,29,0,0x80c8,0x800000c8,0xffff7fff,199,99,INT32_MAX};
 static const u16 times[]={0,99,100,199,200,299,300,65535,100,200,300,1};
 static u8 message_before[MESSAGES][WIDTH];
 static Ship ships_before[15];static Racer racers_before[15];
 static PlayerProfile profile_storage;PlayerProfile *profile=&profile_storage;
 static CodeState entry_storage;CodeState *entry=&entry_storage;
 static Ship ship_storage[15];Ship *case_ships=ship_storage;
 static Racer racer_storage[15];Racer *case_racers=racer_storage;
 static u8 message_storage[MESSAGES][WIDTH];u8 (*message_bytes)[WIDTH]=message_storage;
 const u8 *messages[347]={0};
 RosterEntry setup_storage,*setup=&setup_storage;
 u8 reward_storage[2],special_storage,*class_rewards=reward_storage,*special_reward=&special_storage;
 u32 score_storage[15];u32 *scores=score_storage;
 ChallengeResult challenge_storage;ChallengeResult *challenge=&challenge_storage;
 Gte *live_gte=&gte;
#if UINTPTR_MAX > UINT32_MAX
 assert((uintptr_t)profile>UINT32_MAX&&(uintptr_t)case_racers>UINT32_MAX&&(uintptr_t)case_ships>UINT32_MAX);
#endif
 for(unsigned i=0;i<MESSAGES;++i){
  memset(message_bytes[i],0xd3,WIDTH);
  int length=snprintf((char *)message_bytes[i],WIDTH,"note-%03u %% %s",i,
   i%3==0?"retained text across the next note":"text");
  assert(length>0&&length<WIDTH);
  messages[i]=message_bytes[i];
 }
 memcpy(message_before,message_bytes,sizeof message_before);
 unsigned calls=0;controller_seed=0xff7b8;
 for(unsigned n=0;n<CASES;++n){
  const unsigned group=n<CHALLENGES?0:n<CHALLENGES+ALIASES?1:n<CHALLENGES+ALIASES+NORMAL?2:3;
  const unsigned local=n-(group==0?0:group==1?CHALLENGES:group==2?CHALLENGES+ALIASES:CHALLENGES+ALIASES+NORMAL);
  const unsigned scenario=local%12,index=n%15,selected_row=(index+4)%15,selected_ship=(index+7)%15;
  const int32_t mode=group<2?8:group==2?0:(int32_t[]){1,6,8,0,99,-1}[local%6];
  const int32_t split=group==3?(int32_t[]){0,1,-1,2}[local/6]:0;
  const int8_t cls=group==1?(int8_t[]){-1,0,1,2}[local/16]:group==0?(int8_t)(local/96%2):0;
  const u8 kind=group==1?(u8)(4+local%4):group==0?(u8)(local/192):0;
  const u8 slot=group==1?(u8)(local/4%7):group==0?(u8)(local/12%8):0;
  u8 *bytes=(u8 *)profile;
  for(size_t i=0;i<sizeof *profile;++i)bytes[i]=(u8)controller_random();
  memset(bytes+0x1b80,0,0x21b0-0x1b80);
  memset(entry,0x3d,sizeof *entry);entry->medal_index=grades[local%6];
  memset(case_ships,0x5c,15*sizeof *case_ships);memset(case_racers,0x6b,15*sizeof *case_racers);
  case_racers[selected_row].ship_index=(int16_t)selected_ship;
  memset(setup,0x42,sizeof *setup);setup->track_id=(u8)(group==2?local/32+1:1);setup->speed_class=(u8)(group==2?local/8%4:0);
  setup->track_group=(u8)cls;case_ships[index].cls=(u8)(group==2?local%8:7);
  memset(challenge,0xa7,sizeof *challenge);challenge->kind=kind;challenge->slot=slot;
  memcpy(challenge->score,(u8[]){200,100,30},3);memcpy(challenge->place,(u8[]){1,2,3},3);
  memcpy(challenge->time,(u16[]){100,200,300},6);
  if(group<2){
   if(scenario%2)for(unsigned k=0;k<3;++k)bytes[0x1ee0+cls*32+k*8+7]=3;
   bytes[0x1ee0+cls*32+kind*8+slot]=grades[scenario%6];
  }else{
   if(local%17==0)memset(bytes+0x1b80,1,22*32);
   bytes[0x1b80+(setup->track_id-1)*32+(int8_t)setup->speed_class*8+case_ships[index].cls]=grades[local%6];
  }
  *special_reward=(u8)(local%2);class_rewards[0]=(u8)(local%3);class_rewards[1]=(u8)(local%5);
  ShipResultNotes notes={.shown=0xff,.first=bytes+0x22b1,.second=bytes+0x22d1,.third=bytes+0x22f1,.fourth=bytes+0x2311};
  const ShipProgressionAwards progression={.profile=profile,.entry=entry,.notes=&notes,.messages=messages,
   .special_reward=special_reward,.class_rewards=class_rewards,.mode=mode};
  const ShipRaceAwards context={.progression=&progression,.ships=case_ships,.racers=case_racers,
   .selected=&case_racers[selected_row],.scores=scores,.setup=setup,.challenge=challenge,.split=split};
  memset(live_gte,0xa5,sizeof *live_gte);Gte gte_before=*live_gte;
  const u8 rewards_before[2]={class_rewards[0],class_rewards[1]};
  for(unsigned step=0;step<3;++step){
   case_racers[index].place=step==0?places[scenario]:step==1?1:4;
   challenge->result=step==0?times[scenario]:step==1?0:65535;
   for(unsigned i=0;i<15;++i)scores[i]=0x0bad0000+i;
   scores[index]=step==0?score_values[scenario]:step==1?255:0;
   scores[selected_ship]=step==0?score_values[(scenario+5)%12]:step==1?255:0;
   memcpy(ships_before,case_ships,sizeof ships_before);memcpy(racers_before,case_racers,sizeof racers_before);
   ChallengeResult challenge_before=*challenge;RosterEntry setup_before;u32 scores_before[15];
   memcpy(&setup_before,setup,sizeof setup_before);memcpy(scores_before,scores,sizeof scores_before);
   ship_race_awards(&context,(int32_t)index);
   word(out,notes.shown);
   const u8 *identities[]={notes.first,notes.second,notes.third,notes.fourth};
   for(unsigned i=0;i<4;++i){
    assert(!identities[i]||(identities[i]>=bytes&&identities[i]<bytes+sizeof *profile));
    word(out,identities[i]?SCREEN_PROFILE+(u32)(identities[i]-bytes):0);
   }
   assert(memcmp(case_ships,ships_before,sizeof ships_before)==0&&memcmp(case_racers,racers_before,sizeof racers_before)==0);
   assert(memcmp(challenge,&challenge_before,sizeof *challenge)==0&&memcmp(setup,&setup_before,sizeof setup_before)==0);
   assert(memcmp(scores,scores_before,sizeof scores_before)==0&&memcmp(message_bytes,message_before,sizeof message_before)==0);
   assert(memcmp(class_rewards,rewards_before,2)==0&&memcmp(live_gte,&gte_before,sizeof gte_before)==0);
   assert(fwrite(profile,sizeof *profile,1,out)==1&&fwrite(entry,sizeof *entry,1,out)==1);
   word(out,*special_reward);assert(fwrite(live_gte,sizeof *live_gte,1,out)==1);++calls;
  }
 }
 return calls;
}

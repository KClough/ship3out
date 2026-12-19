/* Whole in-race name-entry visits; the oracle has no native bindings. */
#include "record_name.h"
#include "text_resources.h"

static void record_name_packets(FILE *out,u8 *pool,size_t bytes,const ShipOrderingTag *head)
{
 const ShipOrderingTag *packets[512];unsigned lengths[512],count=0;
 for(size_t offset=0;offset<bytes;){
  assert(count<512);const ShipOrderingTag *tag=(const void *)(pool+offset);
  unsigned len=tag->len;
  assert(len==5||len==9);packets[count]=tag;lengths[count++]=len;
  offset+=len==5?sizeof(POLY_F4):sizeof(POLY_FT4);assert(offset<=bytes);
 }
 word(out,count);const ShipOrderingTag *at=head;unsigned seen=0;
 for(;;){
  const ShipOrderingTag *next=(const void *)at->tag;
  if(next==text_tail)break;
  unsigned index=0;while(index<count&&packets[index]!=next)++index;
  assert(index<count&&++seen<=count);word(out,index);at=next;
 }
 assert(seen==count);
 for(unsigned i=0;i<count;++i){
  word(out,lengths[i]);const void *payload=lengths[i]==5?(const void *)&((const POLY_F4 *)packets[i])->r0:
   (const void *)&((const POLY_FT4 *)packets[i])->r0;
  restart_raw(out,payload,lengths[i]*4);
 }
}

static unsigned record_name_cases(FILE *out)
{
 PlayerProfile *profile=malloc(sizeof *profile);CodeState *entry=malloc(sizeof *entry);
 RaceFlags flags_owner,*flags=&flags_owner;CountdownState countdown_owner,*countdown=&countdown_owner;
 u8 *pool=malloc(65536);text_heads=malloc(2*sizeof *text_heads);text_tail=malloc(sizeof *text_tail);
 assert(profile&&entry&&pool&&text_heads&&text_tail);
 Gte *live_gte=&gte,*previous_gte=ship_psyz_gte_bind(&gte);
 if(sizeof(void *)>4)assert((uintptr_t)profile>UINT32_MAX&&(uintptr_t)entry>UINT32_MAX&&(uintptr_t)pool>UINT32_MAX);
 u8 alphabet[40],commit[40];char speed_names[8][8],cheat_words[15][10];
 const u8 *codes[15];u32 code_addresses[15];int32_t last_character;
 asset_bytes(asset_word(0x80173a30),alphabet,40);asset_bytes(asset_word(0x80173a34),commit,40);
 last_character=(int32_t)asset_word(0x80173a38);asset_bytes(0x801749b8,speed_names,sizeof speed_names);
 for(unsigned i=0;i<15;++i){code_addresses[i]=asset_word(0x80173a3c+i*4);asset_bytes(code_addresses[i],cheat_words[i],9);cheat_words[i][9]=0;}
 ShipFontLayouts fonts={0};u8 widths[6][200];
 static const u32 width_addresses[6]={0x80173c74,0x80173cd8,0x80173de8,0x80173d30,0x80173ea0,0x80173f0c};
 for(unsigned i=0;i<6;++i){asset_bytes(width_addresses[i],widths[i],200);fonts.widths[i]=widths[i];}
 ship_font_configure(&fonts,8,0);ship_font_configure(&fonts,8,2);ship_font_configure(&fonts,18,0);
 ship_font_configure(&fonts,8,1);ship_font_configure(&fonts,9,1);ship_font_configure(&fonts,16,0);
 ShipTextRenderer text={.fonts={fonts.font18,fonts.font8,fonts.side9,fonts.font16},.textures=text_table,.texture_base=4};
 const u8 *messages[279]={0};static const u8 prompt[]="ENTER NAME",lap_label[]="LAP",race_label[]="RACE",name_label[]="NAME",medal_label[]="AWARD";
 messages[123]=prompt;messages[0x103]=lap_label;messages[0x104]=race_label;messages[0x107]=name_label;messages[278]=medal_label;
 messages[0xd4]=(const u8 *)"CONTINUE";
 ShipSoundSpatial spatial;
 assert(last_character==37);
 for(unsigned i=0;i<32;++i){memset(&texture_records[i],0,sizeof texture_records[i]);
  texture_records[i].palette_x=960;texture_records[i].palette_y=400;texture_records[i].pixel_x=768;
  text_table[i]=&texture_records[i];
 }
 unsigned calls=0;
 for(unsigned n=0;n<384;++n){
  unsigned player=(n*7)%15,selected=(player+1)%15,count=(unsigned[]){0,1,2,15}[n/4%4],primary=(n*11)%15;
  int32_t mode=(int32_t[]){0,1,6,7,8,-1}[n/16%6];
  memset(profile,0xa7,sizeof *profile);memset(entry,0x39,sizeof *entry);memset(flags,0,sizeof *flags);
  memset(setup,0x93,sizeof *setup);setup->track_id=(u8)(1+n%22);setup->speed_class=(u8)(n/22%4);
  memset(countdown,0x4b,sizeof *countdown);countdown->halt=(u8)(n%3);
  countdown->pause_owner=(u8)(n%16);countdown->run_on=(u8)(n%4==0);
  for(unsigned i=0;i<9;++i){entry->edit_indices[i]=(u8)(1+(n+i*3)%36);entry->flags[i]=(u8)(1+(n+i*5)%37);}
  entry->alphabet_index=(int32_t[]){0,37,1,36,2,3}[n%6];
  entry->character_count=(int32_t[]){0,1,6,7,8}[n/6%5];entry->confirm_selected=(int32_t[]){0,1,2,0}[n/30%4];
  entry->entry.pending[0]=(u8)(n&1?1:0);entry->entry.pending[1]=(u8)(n&2?7:0);entry->medal_index=(u8)(n/4%4);
  ShipNameRepeat repeat={(int32_t[]){-1,0,2,6,7,INT32_MAX,INT32_MIN}[n%7],
   (int32_t[]){-10,-9,-1,0,1,2,INT32_MAX}[n/7%7],(int32_t[]){-10,-9,0,1,2,3,INT32_MAX}[n/49%7]};
  if(n%11==0){flags->unlock_cheats[1+n%5]=2;flags->mirror_and_craft_cheats[0]=3;}
  flags->shield_gate=(u8)(n%4);flags->zero_gate=(u8)(n/2%4);flags->height_gate=(u8)(n/3%4);
  flags->unlimited_pickups=(u8)(n/4%4);flags->collision_cheat=(u8)(n/5%4);flags->mirror_and_craft_cheats[1]=(u8)(n/6%4);flags->boosted_handling=(u8)(n/7%4);
  for(unsigned i=0;i<15;++i){codes[i]=(const u8 *)cheat_words[i];
  }
  if(n>=256){
   count=15;primary=0;countdown->halt=2;
   const char *word=n<376?cheat_words[(n-256)/8]:"A";size_t length=strnlen(word,8);
   entry->character_count=(int32_t)length;entry->confirm_selected=1;entry->alphabet_index=0;
   for(unsigned i=0;i<length;++i){unsigned code=0;while(code<40&&commit[code]!=(u8)word[i])++code;
    assert(code<40);entry->edit_indices[i]=(u8)code;}
   if(n<376&&(n&4)&&length<8){entry->edit_indices[length++]=27;entry->character_count=(int32_t)length;}
   if(n>=376)for(unsigned i=0;i<15;++i){codes[i]=(const u8 *)"A";
   }
  }
  if(n>=376){
   memset(entry,1,offsetof(CodeState,alphabet_index));entry->edit_indices[0]=2;
   entry->character_count=(int32_t[]){1,8,9,17,18,26,27,35}[n-376];
  }
  int32_t columns[4]={28,80,160,240},rows[16];for(unsigned i=0;i<16;++i)rows[i]=(int32_t)i*18;
  if(n%13==0)for(unsigned i=0;i<16;++i)rows[i]=0;
  for(unsigned i=0;i<2;++i)profile->records[mode==1][setup->track_id-1][i][setup->speed_class].time=(u32)(i?12345+n:54321+n);
  memset(&loading_sound,0,sizeof loading_sound);loading_sound.reverb.enabled=1;loading_sound.ready=1;
  loading_sound.driver=&ship_sound_spu;
  loading_sound.master_volume[0]=101;loading_sound.master_volume[1]=97;
  for(unsigned i=0;i<128;++i)loading_sound.samples[i]=(ShipSoundSample){0x2000+i*64,64,0,0,4096};
  for(unsigned i=0;i<24;++i){loading_sound.channels[i].owner=-1;loading_sound.slots[i].channel0=-1;loading_sound.slots[i].channel1=-1;}
  spu_reset();u8 analog=7,repeat_gate=(u8)(n%3==0);
  SpuInit();memset(&spatial,0,sizeof spatial);
  for(unsigned i=0;i<32;++i){spatial.source[i].sample=-1;spatial.slot[i][0]=spatial.slot[i][1]=-1;}
  for(unsigned i=0;i<64;++i)spatial.samples[i]=(int32_t)i;
  ShipMenuInput input={.racers=racers,.selected=&racers[selected],.countdown=countdown,.count=(u16)count,.primary=(int32_t)primary,
   .repeat=(int8_t)repeat_gate,.analog=&analog};
  ShipMenuText menu={.text=&text,.messages=messages,.columns=columns,.rows=rows,.link_mode=(int32_t)(n%3),.font_override=(int32_t)(n%2)};
  ShipRenderer graphics={0};
  ShipRecordName state={.menu=&menu,.input=&input,.racers=racers,.entry=entry,.profile=profile,.cheats=flags,.repeat=&repeat,
   .renderer=&graphics,.sound=&loading_sound,.spatial=&spatial,.setup=setup,.mode=mode,.last_character=last_character,
   .alphabet=alphabet,.commit_alphabet=commit,.alphabet_size=40,.commit_size=40,.codes=codes,.speed_names=speed_names};
  for(unsigned pass=0;pass<4;++pass){
   memset(racers,0x59,15*sizeof *racers);
   for(unsigned i=0;i<15;++i){racers[i].local_view_slot=(u8)(i%3!=0);racers[i].ship_index=(u8)i;
    memset(racers[i].pad_sample,128,sizeof racers[i].pad_sample);racers[i].pad_sample[0]=0;racers[i].pad_sample[1]=0x41;
    racers[i].held_pad_buttons=0;racers[i].pressed_pad_buttons=(u16[]){0,0x40,0x10,0x4000,0x4040,0x4010,0x1040,0x50}[(n+pass+i)%8];}
   racers[player].held_pad_buttons=(u16[]){0,0x80,0x20,0xa0}[(n+pass)%4];
   if(n%3==0){racers[player].pad_sample[1]=0x73;racers[player].pad_sample[6]=(u8[]){34,35,36,220,221,222,128}[(n+pass)%7];}
   if(n%5==0){racers[selected].pad_sample[1]=0x73;racers[selected].pad_sample[7]=(u8[]){34,35,36,220,221,222,128}[(n+pass)%7];}
   if(n>=256){for(unsigned i=0;i<15;++i)racers[i].pressed_pad_buttons=0;racers[0].local_view_slot=1;
    racers[0].pressed_pad_buttons=pass==0?0x4000:pass==1?0x40:pass==2?0x4000:0x10;
    racers[player].held_pad_buttons=0;racers[player].pad_sample[1]=0x41;racers[selected].pad_sample[1]=0x41;}
   Racer before[15];memcpy(before,racers,sizeof before);
   memset(pool,0xa5,65536);unsigned buffer=n%2;
   text.next=(POLY_FT4 *)pool;text.head=&text_heads[buffer];
   for(unsigned i=0;i<2;++i)text_link(&text_heads[i],(uintptr_t)text_tail,1);
   for(unsigned i=0;i<32;++i){gte_write_data(live_gte,i,0x13579bdfu+i*977u);gte_write_ctrl(live_gte,i,0x2468ace0u-i*613u);}
   text_link(text_tail,0xffffff,0);loading_spu_write_count=0;loading_spu_capture=true;
   ship_record_name(&state,(int32_t)player);
   size_t bytes=(size_t)((u8 *)text.next-pool);
   ship_sound_update(&loading_sound,ship_countdown(countdown->halt,countdown->countdown_phase));
   loading_spu_capture=false;assert(bytes<=65536);word(out,n);word(out,pass);
   record_name_packets(out,pool,bytes,&text_heads[buffer]);
   restart_raw(out,profile,sizeof *profile);restart_raw(out,entry,sizeof *entry);restart_raw(out,flags,sizeof *flags);
   uint8_t wire[256];memset(wire,0x93,sizeof wire);roster_capture(wire,setup);
   restart_raw(out,&repeat,sizeof repeat);word(out,analog);restart_raw(out,countdown,sizeof *countdown);restart_raw(out,wire,sizeof wire);
   for(unsigned i=0;i<15;++i){racer_head_capture(out,&racers[i],0x34,0x59);
    assert(memcmp((u8 *)&racers[i]+0x34,(u8 *)&before[i]+0x34,sizeof(Racer)-0x34)==0);}
   word(out,loading_sound.voice_cursor);word(out,loading_sound.mute_ticks);
   sound_tables_capture(out,&loading_sound);
   restart_raw(out,&spatial,sizeof spatial);
   word(out,(u32)loading_spu_write_count);restart_raw(out,loading_spu_writes,loading_spu_write_count*sizeof loading_spu_writes[0]);
   for(unsigned i=0;i<32;++i){word(out,gte_read_data(live_gte,i));word(out,gte_read_ctrl(live_gte,i));}
   ++calls;
  }
  if(n==383){ /* keyboard entry; the oracle has none: unshowable keys, a ninth character and Backspace */
   memset(entry,0,sizeof *entry);entry->entry.pending[0]=1;
   for(unsigned i=0;i<9;++i)entry->flags[i]=1;
   entry->alphabet_index=1;setup->track_id=3;setup->speed_class=2;state.mode=0;input.count=0;
   ShipTextInput typed={0};state.text=&typed;
   { /* Detached samples between editor passes must neither close the field nor lose typed keys. */
    ShipTextInput held={0};
    ship_text_want(&held);assert(ship_text_turn_end(&held,true));
    ship_text_put(&held,(const uint8_t *)"AB");
    for(unsigned i=0;i<LINK_RACE_MAX_STEPS;++i)assert(ship_text_turn_end(&held,false));
    assert(ship_text_turn_end(&held,true));
    const unsigned first=ship_text_take(&held),second=ship_text_take(&held),none=ship_text_take(&held);
    unsigned fields=0;while(ship_text_turn_end(&held,true))++fields;
    ship_text_put(&held,(const uint8_t *)"C");const bool dropped=!ship_text_turn_end(&held,true);
    assert(first=='A'&&second=='B'&&!none&&fields==SHIP_TEXT_HOLD&&dropped&&!held.count);
   }
   static const char sent[3][8]={"ab!0\bc","defghij","\b\n"};
   for(unsigned step=0;step<3;++step){
    ship_text_put(&typed,(const uint8_t *)sent[step]);
    text.next=(POLY_FT4 *)pool;text.head=&text_heads[0];
    for(unsigned i=0;i<2;++i)text_link(&text_heads[i],(uintptr_t)text_tail,1);
    text_link(text_tail,0xffffff,0);
    const bool done=ship_record_name(&state,(int32_t)player);
    assert(typed.hold&&done==(step==2));
    if(step==0)assert(entry->character_count==2&&entry->edit_indices[0]==2&&entry->edit_indices[1]==4);
    if(step==1)assert(entry->character_count==8&&entry->confirm_selected==1&&entry->edit_indices[7]==10);
    if(step==2)assert(entry->character_count==0&&!entry->entry.pending[0]&&
                      memcmp(profile->records[0][2][1][2].name,"ACDEFGH\0\0",9)==0);
   }
   /* Back leaves the draft editable by pad; returning from Exit reopens typing. */
   state.default_name="PILOT 12";
   typed=(ShipTextInput){0};
   input.count=15;input.frontend=1;racers[player].local_view_slot=1;
   for(unsigned i=0;i<15;++i)racers[i].pressed_pad_buttons=0;
   static const struct { uint16_t press; char keys[8]; bool typing; const char *saved; } actions[]={
    {0,"",false,NULL}, {0x4000,"",false,"PILOT 12"},
    {0x10,"",false,NULL}, {0x4000,"",true,NULL}, {0,"\b3",true,NULL},
    {0x1000,"",false,NULL}, {0x4000,"",false,NULL}, {0x80,"",false,NULL},
    {0x4000,"",false,NULL}, {0x40,"",false,NULL}, {0x10,"",true,NULL},
    {0,"\n",false,"PILOT 19"},
    {0x10,"",false,NULL}, {0x4000,"",true,NULL}, {0,"\b4\n",false,"PILOT 14"},
   };
   for(unsigned step=0;step<sizeof actions/sizeof actions[0];++step){
    if(step==0||step==2||step==12)entry->entry.pending[0]=entry->entry.pending[1]=1;
    racers[player].pressed_pad_buttons=actions[step].press;
    racers[player].held_pad_buttons=actions[step].press & 0xa0;
    if(typed.hold)ship_text_put(&typed,(const uint8_t *)actions[step].keys);
    text.next=(POLY_FT4 *)pool;text.head=&text_heads[0];
    text_link(text.head,(uintptr_t)text_tail,1);text_link(text_tail,0xffffff,0);
    const bool done=ship_record_name(&state,(int32_t)player);
    assert(ship_text_turn_end(&typed,true)==actions[step].typing);
    assert(done==(actions[step].saved!=NULL));
    if(done){
     assert(!entry->entry.any);
     for(unsigned record=0;record<2;++record)
      assert(memcmp(profile->records[0][2][record][2].name,actions[step].saved,9)==0);
    }
   }
  }
 }
 ship_psyz_gte_bind(previous_gte);free(profile);free(entry);free(pool);free(text_heads);free(text_tail);
 return calls;
}

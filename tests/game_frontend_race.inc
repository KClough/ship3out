#include "challenge_settings.h"
#include "frontend_race.h"

static void frontend_race_setup_cases(FILE *out)
{
 RosterEntry storage;RosterEntry *entry=&storage;u8 classes[15],entrants[15];
 ChallengeResult challenge;ChallengeSettings settings[2][4][8];
 asset_bytes(0x801734cc,settings,sizeof settings);
 for(unsigned scenario=0;scenario<384;++scenario)for(unsigned configure=0;configure<2;++configure){
  u32 seed=0x12345678u+scenario*977;unsigned split=(scenario>>3)&1;
  static const s32 phases[]={0,1,2,6,7,8};s32 phase=phases[(scenario/16)%6];
  u8 status=(u8)((scenario/96)%3),mirrored=(scenario>>2)&1;
  if(configure&&phase==8)split=0;
  memset(entry,0x5a,sizeof *entry);entry->entrant_count=(u8)(split?2+scenario%7:1+scenario%12);
  entry->track_group=(s8)(scenario&1);
  entry->track_id=(u8)(12+scenario%4);entry->speed_class=(u8)(scenario%4);
  for(unsigned i=0;i<4;++i)entry->ship_class_pool[i]=(u8)((scenario+i)%8);
  s32 primary=scenario%15,secondary=(primary+7)%15,selected=(primary+3)%15;
  if(phase==1&&!split)entry->entrant_count=2;
  memset(ships,0x5a,15*sizeof *ships);
  u8 race[36]={0},championship[180]={0};
  race[0x21]=(u8)(scenario%8);race[0x22]=(u8)((scenario+1)%8);
  championship[0xa7]=14;championship[0xa8]=(u8)((scenario+2)%8);championship[0xa9]=(u8)((scenario+3)%8);
  s32 recording=-7,result=-8,ready=-9,pickup=-10;u8 speed=0xaa;int8_t limits[4];
  memset(classes,0x33,sizeof classes);for(unsigned i=0;i<15;++i)entrants[i]=(u8)((i+5)%15);
  memset(&challenge,0x6b,sizeof challenge);challenge.kind=(u8)(scenario%2);challenge.slot=(u8)(scenario%4);
  ShipRaceSetup owner={.ships=ships,.classes=classes,.entrants=entrants,.random=&seed,.split=(s32)split,
   .primary=primary,.secondary=secondary,.selected=selected,.phase=phase,.link_status=status,.mirrored=mirrored,
   .race=race,.championship=championship,.remote_track=14,.challenge=&challenge,.settings=settings,
   .recording_mode=&recording,.result_mode=&result,.roster_ready=&ready,.pickup_level=&pickup,.speed_flag=&speed,.limits=limits};
  if(configure)ship_race_configure(&owner,entry);else ship_race_entrants(&owner,scenario%8,(scenario+1)%8,entry);
  status=owner.link_status;
  word(out,scenario);word(out,configure);word(out,seed);word(out,status);
  roster_fixture_write(out,entry,0x5a,false,false);
  assert(fwrite(classes,15,1,out)==1&&fwrite(entrants,15,1,out)==1);
  assert(fwrite(&challenge,sizeof challenge,1,out)==1);
  for(unsigned i=0;i<15;++i){word(out,ships[i].flags_ec);word(out,ships[i].cls);}
  if(configure){word(out,(u32)recording);word(out,(u32)result);word(out,(u32)ready);word(out,(u32)pickup);word(out,speed);
   assert(fwrite(limits,4,1,out)==1);}
 }
}

static void frontend_race_menu_cases(FILE *out)
{
 ShipSoundSpatial spatial;CountdownState countdown;
 CallbackRecord records[30];Glyph fonts[4][64];POLY_FT4 packets[128];
 const u8 *messages[0xd1]={0};const u8 yes[]="YES",no[]="NO",heading[]="RESTART";u8 cursor[16];
 asset_bytes(0x8016e1e4,cursor,sizeof cursor);assert(memchr(cursor,0,sizeof cursor));
 messages[0xce]=heading;messages[0xcf]=yes;messages[0xd0]=no;
 s32 columns[4]={40,80,120,160},rows[16];for(unsigned i=0;i<16;++i)rows[i]=(s32)i*12;
 ShipTextRenderer text={.fonts={fonts[0],fonts[1],fonts[2],fonts[3]},.textures=text_table,.texture_base=4};
 ShipMenuText menu_text={.text=&text,.messages=messages,.columns=columns,.rows=rows,.link_mode=0,.font_override=1};
 for(unsigned font=0;font<4;++font)text_fonts[font]=fonts[font];
 for(unsigned font=0;font<4;++font)for(unsigned code=0;code<64;++code)
  text_fonts[font][code]=(Glyph){.u=(s16)(code*3),.v=(s16)(font*32),.width=(s16)(3+code%4)};
 for(unsigned i=0;i<32;++i){memset(&texture_records[i],0,sizeof texture_records[i]);
  texture_records[i].palette_x=960;texture_records[i].palette_y=400;texture_records[i].pixel_x=768;
  text_table[i]=&texture_records[i];
 }
 for(unsigned scenario=0;scenario<256;++scenario)for(unsigned kind=0;kind<3;++kind){
  memset(&loading_sound,0,sizeof loading_sound);memset(&spatial,0,sizeof spatial);
  loading_sound.driver=&ship_sound_spu;
  loading_sound.reverb.enabled=1;loading_sound.ready=1;loading_sound.master_volume[0]=127;
  loading_sound.master_volume[1]=113;
  for(unsigned i=0;i<128;++i)loading_sound.samples[i]=(ShipSoundSample){.spu_addr=0x2000+i*64,.size=64,.base_pitch=4096};
  for(unsigned i=0;i<24;++i){loading_sound.channels[i].owner=-1;loading_sound.slots[i].channel0=-1;loading_sound.slots[i].channel1=-1;}
  for(unsigned row=0;row<32;++row){spatial.slot[row][0]=spatial.slot[row][1]=-1;
   spatial.source[row]=(ShipSoundSource){.sample=(s32)(row+1),.gain=128};}
  for(unsigned i=0;i<64;++i)spatial.samples[i]=(s32)i;
  memset(&countdown,0,sizeof countdown);countdown.countdown_phase=(scenario>>5)&1;
  countdown.halt=(scenario>>6)&1;countdown.pause_owner=(u8)(scenario%3);
  countdown.run_on=(scenario>>7)&1;
  memset(racers,0,15*sizeof *racers);memset(records,0,30*sizeof *records);
  static const u16 presses[]={0,0x10,0x40,0x50,0x1000,0x4000,8,0x5048};
  for(unsigned i=0;i<3;++i){racers[i].ship_index=(u8)i;racers[i].local_view_slot=(u8)(i!=0);
   racers[i].pressed_pad_buttons=presses[(scenario+i)%8];racers[i].participant_enabled=(u8)((scenario+i)%2);
   racers[i].control_type=(u8)((scenario+i)%3==0);}
  for(unsigned i=0;i<30;++i){records[i].active=(s16)((i+scenario)%3-1);
   static const u8 types[]={2,3,5,11,4};records[i].kind=types[i%5];records[i].ship_index=(u8)(i%3);}
  s32 level=-1,selection=(scenario>>3)&1,confirmation=(s32)((scenario/16)%3),fade=(scenario&128)?0:-1;
  s32 options=0,statistics=0,course=(s32)((scenario/8)%3),course_yes=0,page=7,phase=6,recording=scenario&1;
  u32 claimed=(scenario>>4)&1;u8 exit_pending=0,music=17,effects=19,track=21,analog=0;
  s16 link=(scenario&32)?-1:0;
  RosterEntry *entry=setup;memset(entry,0x5a,sizeof *entry);
  entry->music_volume=83;entry->sfx_volume=97;entry->music_selection=11;
  ShipMenuInput input={.racers=racers,.selected=&racers[0],.countdown=&countdown,.count=3,.primary=0,
   .frontend=0,.repeat=(u8)(scenario&1),.analog=&analog};
  ShipRaceMenu owner={.input=&input,.text=&menu_text,.racers=racers,.setup=entry,.countdown=&countdown,
   .records=records,.sound=&loading_sound,.spatial=&spatial,.primary=0,.count=3,.link=&link,
   .phase=&phase,.recording_mode=&recording,.level=&level,.selection=&selection,.confirmation=&confirmation,
   .fade=&fade,.options=&options,.statistics=&statistics,.course=&course,.course_yes=&course_yes,.page=&page,
   .claimed=&claimed,.exit_pending=&exit_pending,.music=&music,.effects=&effects,.track=&track};
  text.next=packets;text.head=display.ot[0];memset(packets,0,sizeof packets);
  ClearOTagR(display.ot[0],1074);
  loading_spu_write_count=0;loading_spu_capture=true;
  if(kind==0)ship_menu_restart_confirm(&owner,(s32)scenario,cursor);
  else if(kind==1)ship_menu_action(&owner,(s32)(scenario%7));
  else ship_weapon_sound_restore(records,racers,0,&loading_sound,&spatial,&countdown);
  unsigned emitted=(unsigned)(text.next-packets);POLY_FT4 *polygons=packets;
  loading_spu_capture=false;
  word(out,scenario);word(out,kind);word(out,emitted);assert(emitted<128);
  for(unsigned i=0;i<emitted;++i)assert(fwrite(&polygons[i].r0,36,1,out)==1);
  s32 result[]={level,selection,confirmation,fade,options,statistics,course,course_yes,page,phase,recording};
  assert(fwrite(result,sizeof result,1,out)==1);word(out,claimed);
  word(out,exit_pending);word(out,music);word(out,effects);word(out,track);word(out,analog);
  assert(fwrite(&countdown,sizeof countdown,1,out)==1);
  roster_fixture_write(out,entry,0x5a,false,false);
  for(unsigned i=0;i<15;++i)word(out,racers[i].pressed_pad_buttons);
  assert(fwrite(&spatial,sizeof spatial,1,out)==1);
  word(out,loading_sound.voice_cursor);
  sound_tables_capture(out,&loading_sound);
  word(out,(u32)loading_spu_write_count);
  assert(fwrite(loading_spu_writes,sizeof loading_spu_writes[0],loading_spu_write_count,out)==loading_spu_write_count);
 }
}

static void frontend_race_cases(FILE *out)
{
 frontend_race_setup_cases(out);
 frontend_race_menu_cases(out);
}

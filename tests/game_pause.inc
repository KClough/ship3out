#include "pause_menu.h"
#include "game_main.h"

static char pause_music_names[2][15][64];
typedef struct {
 ShipGame *player;
 ShipRaceMenu *race;
} PauseMusic;

static void pause_music_label(const void *data, unsigned track, ShipMusicLabel kind, char *text, size_t size)
{
 (void)data;
 snprintf(text,size,"%s",kind==SHIP_MUSIC_FOLDER?"":pause_music_names[kind][track-1]);
}

static bool pause_music_choose(void *data, const ShipMenuInput *input)
{
 PauseMusic *music=data;
 return ship_game_music_choose(music->player,input);
}

/* Retail 8012850c processes both horizontal edges independently, with a
 * sound per edge. Cross and Start are not shuffle commands on this page. */
static bool pause_retail_choose(void *data, const ShipMenuInput *input)
{
 PauseMusic *music=data;
 ShipMenuInput edge=*input;
 edge.count=0;
 bool changed=false;
 for(int direction=2;direction<=3;++direction)if(ship_menu_input(input,direction)){
  edge.touch_confirm=direction+1;
  if(changed)ship_sound_effect_play(music->race->sound,music->race->spatial,6,255,15,15,256,(ShipSoundPhase){0,0});
  changed=ship_game_music_choose(music->player,&edge);
  assert(changed);
 }
 return changed;
}

static void pause_cases(FILE *out)
{
 static const u32 font_addresses[6]={0x801ce518,0x801ce698,0x801cdce0,0x801cda88,0x801cdf38,0x801ce218};
 Glyph *block=malloc(EXT_FONT_GLYPHS*sizeof *block);
 POLY_FT4 *tpolys=malloc(RESULT_TEXT*sizeof *tpolys),*epolys=malloc(RESULT_EXT*sizeof *epolys);
 text_heads=malloc(2*sizeof *text_heads);text_tail=malloc(sizeof *text_tail);
 assert(block&&tpolys&&epolys&&text_heads&&text_tail);
 const Glyph *fonts[6];for(unsigned i=0;i<6;++i)fonts[i]=(const Glyph *)((const u8 *)block+font_addresses[i]-EXT_FONT_BASE);
 ShipTextRenderer text={.fonts={fonts[0],fonts[1],fonts[2],fonts[3]},.textures=text_table,.texture_base=4};
 ShipExtendedTextRenderer extended={.base=text,.font8_side=fonts[4],.font8_special=fonts[5],
  .font18_textures={0,1,2,3},.font8_textures={5,6,7,8,9,10},.side8_textures={11,12},.side9_textures={13,14},.font16_textures={15,16,17,18}};
 static char strings[512][8];static const u8 *messages[512];
 static PlayerProfile profile;ChallengeResult challenge;ChallengeSettings settings[2][4][8];
 static char tracks[4][8][64],teams[8][64],speed_names[8][8];
 static ShipGameHost host;
 static ShipGame player={.host=&host};
 ShipMusicTrack playlist[14]={0};
 for(unsigned i=0;i<14;++i)playlist[i].folder_first=i<3?2:i<6?5:8;
 player.playlist=(ShipMusicPlaylist){.tracks=playlist,.count=14};
 s32 labels[3][6],counts[3];
 asset_bytes(0x8016e210,labels,sizeof labels);asset_bytes(0x8016e2a0,counts,sizeof counts);
 asset_bytes(0x801734cc,settings,sizeof settings);asset_bytes(0x801749f8,tracks,sizeof tracks);
 asset_bytes(0x80175378,teams,sizeof teams);asset_bytes(0x801749b8,speed_names,sizeof speed_names);
 for(unsigned i=0;i<15;++i){asset_bytes(asset_word(0x80175bec+i*4),pause_music_names[0][i],64);
  asset_bytes(asset_word(0x80175c64+i*4),pause_music_names[1][i],64);}
 CallbackRecord records[30];Standing standings[15];s32 saved_scores[15],wrecks[15];u8 scores[15];char names[15][9];
 for(unsigned i=0;i<EXT_FONT_GLYPHS;++i)block[i]=(Glyph){.u=(s16)(i*3),.v=(s16)(i*7),.width=(s16)(3+i%5)};
 for(unsigned i=0;i<512;++i){char string[8];snprintf(string,sizeof string,"M%03u",i);
  memcpy(strings[i],string,8);messages[i]=(u8 *)strings[i];
 }
 for(unsigned i=0;i<32;++i){memset(&texture_records[i],0,sizeof texture_records[i]);
  texture_records[i].palette_x=960;texture_records[i].palette_y=400;texture_records[i].pixel_x=768;
  text_table[i]=&texture_records[i];
 }
 s32 columns[4]={40,80,120,160},rows[16];for(unsigned i=0;i<16;++i)rows[i]=(s32)i*12;
 for(unsigned n=0;n<384;++n)for(unsigned kind=0;kind<5;++kind){
  RosterEntry *entry=&player.entry;memset(entry,0,sizeof *entry);
  player.music_folder=0;player.host->frontend.presentation_mode=-9;
  entry->track_id=(u8)(1+n%21);entry->speed_class=(u8)(n%3);entry->track_group=(s8)(n%2);
  entry->ship_class_pool[0]=(u8)(n%8);entry->entrant_count=8;entry->music_selection=(u8)(1+n%15);
  entry->music_volume=(s16)((n%15)*10-20);entry->sfx_volume=(s16)((n%14)*10-10);
  memcpy(entry->local_p1_name,"PLAYER A",9);memcpy(entry->local_p2_name,"PLAYER B",9);
  memcpy(entry->remote_p1_name,"REMOTE A",9);memcpy(entry->remote_p2_name,"REMOTE B",9);
  CountdownState countdown={0};countdown.halt=(u8)((n/8)%2);countdown.pause_owner=(u8)(n%13==0?255:n%4);
  countdown.run_on=(u8)((n/16)%2);
  static const u16 presses[]={0,0x10,0x40,0x50,0x80,0x20,0x1000,0x4000,8,0x1040,0x4020,0x1080};
  memset(racers,0,15*sizeof *racers);memset(ships,0,15*sizeof *ships);memset(records,0,30*sizeof *records);
  for(unsigned i=0;i<15;++i){racers[i].ship_index=(u8)i;racers[i].local_view_slot=(u8)(i<3);
   racers[i].participant_enabled=1;racers[i].control_type=(u8)(i>=3);racers[i].pressed_pad_buttons=i<3?presses[(n+i)%12]:0;
   racers[i].held_pad_kind=(u16)((n/4+i)%3);racers[i].missing_pad_timer=(s16)(n%5-2);
   racers[i].destroyed=(u8)((n+i)%3==0);racers[i].recording.stopped=(u8)((n/32+i)%2);
   ships[i].timer=(s32)(145+n%145);ships[i].flags=0x15;ships[i].autopilot_time_left=37;
   ships[i].grid_participant=1;wrecks[i]=(s32)((n+i)%8)-2;scores[i]=(u8)(i*3);
   snprintf(names[i],9,"P%u",i);memset(&standings[i],0x5a,sizeof standings[i]);saved_scores[i]=-7;
  }
  ShipSoundSpatial spatial={0};memset(&loading_sound,0,sizeof loading_sound);
  loading_sound.driver=&ship_sound_spu;
  loading_sound.reverb.enabled=1;loading_sound.ready=1;loading_sound.master_volume[0]=127;loading_sound.master_volume[1]=113;
  for(unsigned i=0;i<128;++i)loading_sound.samples[i]=(ShipSoundSample){.spu_addr=0x2000+i*64,.size=64,.base_pitch=4096};
  for(unsigned i=0;i<24;++i){loading_sound.channels[i].owner=-1;loading_sound.slots[i].channel0=-1;loading_sound.slots[i].channel1=-1;}
  for(unsigned i=0;i<32;++i){spatial.slot[i][0]=spatial.slot[i][1]=-1;spatial.source[i]=(ShipSoundSource){.sample=(s32)(i+1),.gain=128};}
  for(unsigned i=0;i<64;++i)spatial.samples[i]=(s32)i;
  static const s32 phases[]={0,1,6,7,8,99};
  s32 values[16]={-1,(s32)(n%2),(s32)((n/32)%3),-1,0,0,0,(s32)(n%2),0,phases[(n/4)%6],(s32)((n/64)%4),
   (s32)((n/8)%4),-9,(s32)(n%4),3,(s32)((n/16)%3)*4};
  if(kind==4){values[4]=(n%7==0);values[5]=(n%7==1);values[6]=(n%7==2);values[2]=(n%7==3);}
  if(kind==3&&values[9]!=8)values[9]=(n&1)?0:7;
  u32 claimed=(n>>5)&1;u8 exit_pending=0,music_level=80,effects_level=90,track=3,analog=0,initial=(u8)(n&1),remote_track=0;
  s8 advance_race=0,advance_challenge=0,course_state=-1;s16 challenge_slot=(s16)(n%8),challenge_group=(s16)(n%4);
  ShipCourseMenu course={.slot=(s16)(n%8),.mode=(s16)(n%4),.craft=(s16)(n%8),.page=-1};
  s32 split=(n&4)?2:0;u8 status=(n&8)?2:0;unsigned selected=n%4;
  if(kind==0)memset(selected==3?entry->remote_p1_name:entry->remote_p2_name,'X',9);
  memset(&profile,1,sizeof profile);memset(&challenge,0,sizeof challenge);
  challenge.kind=(u8)(n%4);challenge.slot=(u8)((n/8)%8);challenge.track=1;challenge.player_ship=2;
  s16 link=0;
  ShipMenuInput input={.racers=racers,.selected=&racers[selected],.countdown=&countdown,.count=3,.primary=0,.analog=&analog};
  ShipMenuText menu={.text=&text,.messages=messages,.columns=columns,.rows=rows,.link_mode=split,.font_override=1};
  ShipRaceMenu race={.input=&input,.text=&menu,.racers=racers,.setup=entry,.countdown=&countdown,.records=records,
   .sound=&loading_sound,.spatial=&spatial,.primary=0,.count=3,.link=&link,.level=&values[0],.selection=&values[1],
   .confirmation=&values[2],.fade=&values[3],.options=&values[4],.statistics=&values[5],.course=&values[6],
   .course_yes=&values[7],.page=&values[8],.phase=&values[9],.recording_mode=&values[10],.claimed=&claimed,
   .exit_pending=&exit_pending,.music=&music_level,.effects=&effects_level,.track=&track};
  PauseMusic music={&player,&race};
  const u8 help[]="HELP",cursor[]="_";
  ShipPauseMenu state={.race=&race,.extended=&extended,.ships=ships,.wrecks=wrecks,.speed=(u16)(n%6),.split=split,
   .secondary=1,.remote_primary=2,.link_status=status,.help=help,.cursor=cursor,.clock=(s32)n,.shade=128,.labels=labels,.counts=counts,
   .initial=&initial,.option=&values[11],.controller_frames=&values[13],.dispatch=&values[14],
   .statistics_page=&values[15],.track_count=15,.music_label=pause_music_label,.music_data=&music,
   .music_choose=pause_retail_choose,.music_folder=&player.music_folder,
   .profile=&profile,.challenge=&challenge,.settings=settings,.course=course,.challenge_slot=&challenge_slot,.challenge_group=&challenge_group,
   .advance_race=&advance_race,.advance_challenge=&advance_challenge,.course_state=&course_state,.remote_track=&remote_track,
   .speed_names=speed_names,.tracks=tracks,.teams=teams,.summary_texture=0,.standings=standings,.saved_scores=saved_scores,
   .scores=scores,.pilot_names=names,.autopilot=(void (*)())player_trap};
  text.next=tpolys;text.head=&text_heads[0];extended.base.next=epolys;extended.base.head=&text_heads[0];
  text.textures=text_table;extended.base.textures=text_table;
  if(kind==0&&n%16==0){
   racers[selected].destroyed=0;racers[selected].held_pad_kind=1;ships[selected].timer=(n&16)?INT32_MIN:0;
   text.textures=NULL;extended.base.textures=NULL;
  }
  memset(tpolys,0xa5,RESULT_TEXT*sizeof *tpolys);memset(epolys,0xa5,RESULT_EXT*sizeof *epolys);
  for(unsigned i=0;i<RESULT_EXT;++i){text_link((ShipOrderingTag *)&epolys[i],0xffffff,9);epolys[i].code=0x2c;}
  text_link(&text_heads[0],(uintptr_t)text_tail,1);text_link(&text_heads[1],(uintptr_t)text_tail,1);
  text_link(text_tail,0xffffff,0);loading_spu_write_count=0;loading_spu_capture=true;s32 result=0;
  if(kind==0){
   bool missing=ship_menu_pad_missing(racers,state.wrecks,state.race->countdown,*state.race->recording_mode,(s32)selected,state.speed);
   ship_menu_controller(&state,(s32)selected,missing);
  }else if(kind==1)ship_menu_options(&state);
  else if(kind==2)result=ship_menu_choices(&state,(s32)(n%3));else if(kind==3)ship_menu_course_confirm(&state);else ship_menu_pause(&state);
  course=state.course;unsigned nt=(unsigned)(text.next-tpolys),ne=(unsigned)(extended.base.next-epolys);
  loading_spu_capture=false;word(out,n);word(out,kind);if(kind==2)word(out,(u32)result);
  assert(nt<=RESULT_TEXT&&ne<=RESULT_EXT);word(out,nt);word(out,ne);
  unsigned seen=0;const ShipOrderingTag *at=&text_heads[0];
  for(unsigned index;(index=result_index(at,tpolys,epolys))<RESULT_TEXT+RESULT_EXT;
      at=(const ShipOrderingTag *)(index<RESULT_TEXT?&tpolys[index]:&epolys[index-RESULT_TEXT])){
   assert(++seen<=nt+ne);word(out,index);
  }
  assert(seen==nt+ne&&result_index(&text_heads[1],tpolys,epolys)==RESULT_TEXT+RESULT_EXT);
  for(unsigned i=0;i<nt;++i)assert(fwrite(&tpolys[i].r0,36,1,out)==1);
  for(unsigned i=0;i<ne;++i)assert(fwrite(&epolys[i].r0,36,1,out)==1);
  values[12]=player.host->frontend.presentation_mode;
  assert(fwrite(values,sizeof values,1,out)==1);word(out,(u16)course.slot);word(out,(u16)course.mode);word(out,(u16)course.craft);
  word(out,(u16)challenge_slot);word(out,(u16)challenge_group);word(out,(u8)advance_race);word(out,(u8)advance_challenge);
  word(out,(u8)course_state);word(out,remote_track);word(out,initial);word(out,claimed);word(out,exit_pending);word(out,analog);
  assert(fwrite(&countdown,sizeof countdown,1,out)==1);
  roster_fixture_write(out,entry,0,false,false);
  assert(fwrite(&challenge,sizeof challenge,1,out)==1);
  assert(fwrite(standings,15*sizeof *standings,1,out)==1&&fwrite(saved_scores,15*4,1,out)==1);
  for(unsigned i=0;i<15;++i){word(out,racers[i].pressed_pad_buttons);word(out,racers[i].missing_pad_timer);
   word(out,ships[i].timer);word(out,ships[i].flags);word(out,ships[i].autopilot_time_left);
   word(out,ships[i].handler==state.autopilot);
  }
  word(out,music_level);word(out,effects_level);word(out,track);
  assert(fwrite(&spatial,sizeof spatial,1,out)==1);
  word(out,loading_sound.voice_cursor);
  sound_tables_capture(out,&loading_sound);
  /* Common controls have the separate G-only sound-init policy gate. */
  size_t effect_writes=0;
  for(size_t i=0;i<loading_spu_write_count;++i)switch(loading_spu_writes[i][0]){
   case 0x1f801d80:case 0x1f801d82:case 0x1f801db0:case 0x1f801db2:
   case 0x1f801db4:case 0x1f801db6:case 0x1f801daa:break;
   default:memmove(loading_spu_writes[effect_writes++],loading_spu_writes[i],sizeof loading_spu_writes[i]);break;
  }
  word(out,(u32)effect_writes);assert(fwrite(loading_spu_writes,sizeof loading_spu_writes[0],effect_writes,out)==effect_writes);
  word(out,loading_sound.cd_volume);word(out,loading_sound.master_volume[0]);word(out,loading_sound.master_volume[1]);
  if(n==383&&kind==4){
   state.music_choose=pause_music_choose;countdown.halt=0;values[11]=2;
   for(unsigned i=0;i<3;++i)racers[i].pressed_pad_buttons=0;
   racers[0].pressed_pad_buttons=0x800;entry->music_selection=5;player.host->frontend.presentation_mode=0;
   text.next=tpolys;text_link(&text_heads[0],(uintptr_t)text_tail,1);ship_menu_options(&state);
   assert(entry->music_selection==8&&player.host->frontend.presentation_mode==2);
   racers[0].pressed_pad_buttons=0x400;player.host->frontend.presentation_mode=0;
   text.next=tpolys;text_link(&text_heads[0],(uintptr_t)text_tail,1);ship_menu_options(&state);
   assert(entry->music_selection==5&&player.host->frontend.presentation_mode==2);
  }
 }
 free(block);free(tpolys);free(epolys);free(text_heads);free(text_tail);
 puts("pause: 1920 controller/options/choice/course/dispatch calls against original instructions");
}

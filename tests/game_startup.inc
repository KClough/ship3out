/* Included by the loading fixture; all game/SDK callees remain real. */
#include "roster_entry.h"
#include "roster_capture.h"
#include "rand_record.h"
#include "event_script.h"
#include "startup_assets.h"
#include "frontend_state.h"
#include "gte_state.h"
static u8 startup_source[0x80053dc8u-0x8003484cu];
static void *startup_source_at(u32 location)
{
 assert(location>=0x8003484c && location<0x80053dc8);
 return startup_source+location-0x8003484c;
}
static void startup_transform_capture(FILE *out,const TransformObject *transform)
{
 assert(fwrite(transform,68,1,out)==1);
 assert(fwrite(&transform->unknown_48,8,1,out)==1);
}
static void startup_object_capture(FILE *out,const ObjectHeader *first,const TransformObject *parent)
{
 static const u8 strides[12]={0,12,24,12,24,20,28,24,36,0,14,14};
 unsigned count=0;
 for(const ObjectHeader *object=first;object;object=host(object->next)){
  assert(++count<64);assert(fwrite(&object->list,24,1,out)==1);
  const TransformObject *transform=host(object->transform);
  startup_transform_capture(out,transform);
  word(out,host(transform->parent)==parent);
  unsigned entries=(object->list.vertex_count+2u)&~1u;
  assert(fwrite(host(object->list.table),entries*6u,1,out)==1);
  const u8 *record=host(object->list.records);
  for(s32 i=0;i<object->list.count;++i){assert(record[0]<12&&strides[record[0]]);
   assert(fwrite(record,strides[record[0]],1,out)==1);record+=strides[record[0]];}
 }
 word(out,count);
}
static void startup_roster_cases(FILE *out)
{
 ShipControllerPoll *poll=malloc(sizeof *poll);assert(poll);
 RosterEntry entry;CodeState codes;
 char names[2][9];asset_bytes(0x8016e0a4,names[0],9);asset_bytes(0x8016e0b0,names[1],9);
 for(unsigned scenario=0;scenario<128;++scenario){
  u8 fill=(u8)(scenario*37);u32 seed=0x12345678u+scenario*977u;
  memset(&entry,fill,sizeof entry);memset(&codes,fill,sizeof codes);memset(poll,fill,sizeof *poll);
  if(scenario&1)entry.startup_tag=0x25345327;
  ShipBiosRandom random={seed};
  ship_roster_defaults(&entry,&codes,poll,&random,names[0],names[1]);
  roster_fixture_write(out,&entry,fill,true,!(scenario&1));
  assert(fwrite(&codes,sizeof codes,1,out)==1);
  assert(fwrite(poll->calibration,sizeof poll->calibration,1,out)==1);
  word(out,random.state);
 }
 free(poll);
 static const s32 kinds[]={INT32_MIN,-1,0,1,2,3,INT32_MAX};
 static const s16 fields[]={INT16_MIN,-1,0,1,5,6,INT16_MAX};
 for(unsigned k=0;k<7;++k)for(s32 state=-1;state<42;++state)for(unsigned f=0;f<7;++f){
  s16 selection=fields[f],mode=fields[(f+2)%7];
  word(out,(u32)ship_frontend_return(kinds[k],state,selection,mode));
 }
 puts("startup: 128 reused rosters and 2107 frontend return cases");
}
static void startup_font_frame_publish(const ShipResourceRuntime *runtime)
{
 loading_frame.index=runtime->display_buffer;loading_frame.head=runtime->display_ready;
 loading_frame.tail=runtime->draw_buffer;loading_frame.busy=runtime->frame_busy;
 loading_frame.fields=runtime->frame_advance;loading_frame.enabled=runtime->frame_stopped;
 loading_frame.period=runtime->frame_mode;loading_frame.nesting=runtime->critical_depth;
}
static void startup_font_cases(FILE *out)
{
 static const u32 banks[14]={0x80042650,0x800427d8,0x80042a34,0x800423bc,
  0x80042bd8,0x80042354,0x80042434,0x80042494,0x800424d8,0x800425c8,
  0x80042c34,0x80043768,0x800463c8,0x800421d0};
 static const unsigned glyph_counts[6]={64,64,100,100,64,64};
 static const unsigned hud_counts[13]={6,6,3,3,2,2,2,1,3,3,14,5,1};
 u8 header[32];rewind(exe);assert(fread(header,sizeof header,1,exe)==1);
 u8 *arena=malloc(0x40000),*scratch=malloc(0x30000);assert(arena&&scratch);
 static QuadTextureResource *table[1024];static u8 *images[400];
 static POLY_FT4 packets[900];static ShipFontResources fonts;static ShipHudResources hud;
 static ShipHudQuads hud_quads;
 static OT_TYPE ot[1074];u8 status[1];
 u8 widths[6][200];const u32 width_addresses[6]={0x80173c74,0x80173cd8,0x80173de8,0x80173d30,0x80173ea0,0x80173f0c};
 for(unsigned i=0;i<6;++i){asset_bytes(width_addresses[i],widths[i],sizeof widths[i]);fonts.layouts.widths[i]=widths[i];}
 for(unsigned scenario=0;scenario<4;++scenario){
  u8 fill=(u8)(scenario*67);
  assert(fseek(exe,0x800+0x8003484c-ship_asset_u32(header+0x18),SEEK_SET)==0);
  assert(fread(startup_source,sizeof startup_source,1,exe)==1);
  memset(arena,fill,0x40000);memset(scratch,fill,0x30000);
  ship_heap_init(scratch,0x30000,arena,0x40000);memset(table,0,sizeof table);
  memset(packets,fill,sizeof packets);memset(&hud,fill,sizeof hud);
  memset(&hud_quads,fill,sizeof hud_quads);hud.quads=&hud_quads;
  ShipTextureStore textures={.textures=table,.capacity=1024,.current_a=-1,.current_b=-1};
  ShipTextureBatch batch={.images=images,.capacity=400};
  ShipDisplay display={0};OT_TYPE *tables[1]={ot};
  ShipResourceRuntime runtime={.loading=scenario&1,.view_count=1,.view_status=status,.ordering_tables=tables,.publish=startup_font_frame_publish};
  ShipStartupFonts state={.fonts=&fonts,.textures=&textures,.batch=&batch,.bank=startup_source_at(0x8003c010),
   .packets=packets,.runtime=&runtime,.display=&display,.hud=&hud};
  for(unsigned i=0;i<14;++i)state.hud_banks[i]=startup_source_at(banks[i]);
  texture_palette_cursor_x=960;texture_palette_cursor_y=400;texture_pixels_cursor_x=512;texture_pixels_cursor_y=0;
  ship_psyz_clock_reset();ResetGraph(0);ExitCriticalSection();
  loading_frame=(ShipFrame){.count=1,.renderer=&renderer};loading_frame.buffers[0].ot=ot;
  assert(ship_frame_bind(&loading_frame)==NULL);ship_frame_init(&loading_frame);
  loading_gpu_seed();capture=out;
  ship_startup_fonts_load(&state);DrawSync(0);capture=NULL;
  unsigned count=(u16)textures.count;
  const ShipExtendedTextRenderer *r=&fonts.renderer;
  const s16 values[22]={r->base.texture_base,r->font18_textures[0],r->font18_textures[1],r->font18_textures[2],r->font18_textures[3],
   r->font8_textures[0],r->font8_textures[1],r->font8_textures[2],r->font8_textures[3],r->font8_textures[4],r->font8_textures[5],
   r->side8_textures[0],r->side8_textures[1],r->side9_textures[0],r->side9_textures[1],r->font16_textures[0],
   r->font16_textures[1],r->font16_textures[2],r->font16_textures[3],fonts.texture_801ce990,fonts.texture_801cda38,fonts.texture_801cda34};
  for(unsigned i=0;i<22;++i)word(out,(u16)values[i]);
  word(out,(u32)fonts.texture_end);
  const Glyph *layouts[6]={fonts.layouts.font18,fonts.layouts.font8,fonts.layouts.side8,fonts.layouts.side9,fonts.layouts.font16,fonts.layouts.special8};
  const QuadTextureResource *const *maps[13]={(const QuadTextureResource *const *)hud.pickup_and_rival_textures,
   (const QuadTextureResource *const *)hud.frame_textures,(const QuadTextureResource *const *)hud.split_frame_textures,
   (const QuadTextureResource *const *)hud.full_energy_textures,(const QuadTextureResource *const *)hud.full_bar_textures,
   (const QuadTextureResource *const *)hud.full_thrust_textures,(const QuadTextureResource *const *)hud.compact_bar_textures,
   (const QuadTextureResource *const *)hud.compact_thrust_textures,(const QuadTextureResource *const *)hud.compact_energy_textures,
   (const QuadTextureResource *const *)hud.lap_time_marker_textures,(const QuadTextureResource *const *)hud.pickup_icon_textures,
   (const QuadTextureResource *const *)hud.direction_icon_textures,(const QuadTextureResource *const *)&hud.split_border_texture};
  word(out,count);
  for(unsigned i=0;i<6;++i)assert(fwrite(layouts[i],sizeof(Glyph),glyph_counts[i],out)==glyph_counts[i]);
  for(unsigned i=0;i<count;++i){
   const QuadTextureResource *texture=table[i];
   assert(fwrite(texture,sizeof *texture,1,out)==1);
  }
  for(unsigned g=0;g<13;++g)for(unsigned i=0;i<hud_counts[g];++i){unsigned index=0;
   while(index<count&&table[index]!=maps[g][i])++index;
   assert(index<count);
  word(out,index);
  }
  for(unsigned i=0;i<909;++i){
   const POLY_FT4 *packet=i<900?packets+i:i<903?hud.quads->pickup_narrow_quads+i-900:i<906?hud.quads->rival_arrow_quads+i-903:hud.quads->route_icon_quads+i-906;
   word(out,getlen(packet));assert(fwrite((const u8 *)packet+sizeof(OT_TYPE),36,1,out)==1);
  }
  word(out,runtime.loading);
  word(out,runtime.resume_mode);
  word(out,runtime.frame_advance);
  word(out,runtime.frame_stopped);
  word(out,runtime.frame_mode);
  word(out,runtime.frame_busy);
  word(out,loading_frame.index);
  assert(!loading_frame.busy&&((loading_frame.tail+1)&7)==loading_frame.head);
  word(out,(u16)hud.compact_hud_icon_texture_base);
  word(out,(u16)hud.full_hud_icon_texture_base);
  assert(fwrite(hud.route_icon_blinks,sizeof hud.route_icon_blinks,1,out)==1);
  assert(fwrite(hud.energy_icon_blinks,sizeof hud.energy_icon_blinks,1,out)==1);assert(fwrite(hud.standing_flash_timers,sizeof hud.standing_flash_timers,1,out)==1);
  static u16 pixels[VRAM_W*VRAM_H];gpu_copy_vram(pixels);assert(fwrite(pixels,sizeof pixels,1,out)==1);
  static const s16 starts[]={INT16_MIN,-1,0,1,2,3,INT16_MAX};
  for(unsigned c=0;c<sizeof starts/sizeof *starts;++c){
   CountdownState state;memset(&state,0x57,sizeof state);state.countdown=starts[c];
   s32 level=-127;const u8 *first=(const u8 *)"READY?",*second=(const u8 *)"WAIT 1/3";
   for(unsigned step=0;step<3;++step){
    ClearOTagR(ot,1);termPrim(ot);fonts.renderer.base.head=ot;fonts.renderer.base.next=packets;
    fonts.renderer.base.texture_base=1;
    if(ship_menu_countdown_step(&state,&level))
     ship_menu_countdown(&fonts.renderer,first,second,28,100,120,128);
    unsigned emitted=(unsigned)(fonts.renderer.base.next-packets);
    word(out,emitted);word(out,(u32)level);assert(fwrite(&state,sizeof state,1,out)==1);
    for(unsigned i=0;i<emitted;++i){
     assert(getaddr(&packets[i])==(i?(uintptr_t)&packets[i-1]:0xffffffu));
     assert(fwrite(&packets[i].r0,36,1,out)==1);
    }
   }
  }
  ship_frame_restore_draw(&loading_frame);assert(ship_frame_bind(NULL)==&loading_frame);
 }
 free(arena);free(scratch);
 puts("startup: four complete font/loading/HUD constructions");
}

static void startup_asset_cases(FILE *out)
{
 u8 header[32];rewind(exe);assert(fread(header,sizeof header,1,exe)==1);
 assert(fseek(exe,0x800+0x8003484c-ship_asset_u32(header+0x18),SEEK_SET)==0);
 assert(fread(startup_source,sizeof startup_source,1,exe)==1);
 startup_roster_cases(out);
 u8 *arena=malloc(0x40000),*scratch=malloc(0x30000);assert(arena&&scratch);
 static QuadTextureResource *table[1024];static u8 *images[400];
 static SceneNodeEntry entries[92];static RandomEntry randoms[32];
 static TransformObject parent;static EventScript droid;
 ResetGraph(0);loading_frame=(ShipFrame){.count=1,.renderer=&renderer};
 loading_frame.buffers[0].ot=display.ot[0];assert(ship_frame_bind(&loading_frame)==NULL);
 ship_frame_init(&loading_frame);
 for(unsigned scenario=0;scenario<12;++scenario){
  assert(fseek(exe,0x800+0x8003484c-ship_asset_u32(header+0x18),SEEK_SET)==0);
  assert(fread(startup_source,sizeof startup_source,1,exe)==1);
  u8 fill=(u8)(scenario*23);u32 seed=0x12345678u+scenario*313u;
  unsigned kind=scenario%3;
  memset(arena,fill,0x40000);memset(scratch,fill,0x30000);
  ship_heap_init(scratch,0x30000,arena,0x40000);
  memset(entries,fill,sizeof entries);memset(randoms,fill,sizeof randoms);memset(&parent,fill,sizeof parent);
  memset(&droid,fill,sizeof droid);memset(table,0,sizeof table);
  ShipTextureStore textures={.textures=table,.capacity=1024,.current_a=-1,.current_b=-1};
  ShipTextureBatch batch={.images=images,.capacity=400};
  ShipStartupModels models={.textures=&textures,.batch=&batch,.loader={.embedded_transform=1},
   .entries=entries,.parent=&parent,.random=randoms,.rng=&seed};
  const u32 banks[6]={0x800467a4,0x800466c4,0x80046470,0x80046510,0x800465b4,0x8004663c};
  const u32 sources[5]={0x80052744,0x80052458,0x80052b1c,0x80052e90,0x80052d0c};
  for(unsigned i=0;i<6;++i)models.banks[i]=startup_source_at(banks[i]);
  models.images[0]=startup_source_at(0x80047140);models.images[1]=startup_source_at(0x80047dc0);
  for(unsigned i=0;i<5;++i)models.models[i]=(ShipStartupModel){startup_source_at(sources[i]),
   ship_asset_u32(startup_source_at(sources[i]-4))};
  ShipAnimationAssets animations={0};
  ShipStartupAssets assets={.frame=&loading_frame,.models=&models,.droid=&droid,.animations=&animations,
   .route_image=startup_source_at(0x80047980),.droid_bank=startup_source_at(0x8003804c),
   .droid_model=startup_source_at(0x80053010),.shadow_pixels=startup_source_at(0x8003484c)};
  const u32 effects[4]={0x800390e4,0x8003a510,0x8003b308,0x8003bd38};
  for(unsigned i=0;i<4;++i)assets.effect_banks[i]=startup_source_at(effects[i]);
  texture_palette_cursor_x=960;texture_palette_cursor_y=400;texture_pixels_cursor_x=512;texture_pixels_cursor_y=0;
  gte_reset(&gte);ship_psyz_gte_bind(&gte);loading_gpu_seed();capture=out;
  if(kind==0)ship_startup_models_load(&models);
  else if(kind==1)ship_startup_weapons_load(&models);
  else ship_startup_assets_load(&assets);
  DrawSync(0);capture=NULL;
  const SceneNodeEntry *result=models.entries;const TransformObject *root=models.parent;
  unsigned count=(u16)textures.count;
  word(out,count);
  word(out,seed);
  for(unsigned i=0;i<92;++i){word(out,result[i].reserved);
  word(out,result[i].unknown_06);
   if(i<45){const ObjectHeader *object=host(result[i].node);startup_object_capture(out,object,root);
    unsigned source=i<3?i:i<17?2:i<32?17:32;
    const ObjectHeader *original=host(result[source].node);
    word(out,object==original);
  word(out,object->list.table==original->list.table);
    word(out,object->list.records==original->list.records);}}
  for(unsigned i=0;i<count;++i){
   const QuadTextureResource *texture=table[i];
   assert(fwrite(texture,sizeof *texture,1,out)==1);
  }
  assert(fwrite(randoms,sizeof randoms,1,out)==1);
  u32 bases[5]={models.texture_base,(u16)models.pulse_base,models.pickup_base,models.random_base,(u16)models.position_base};
  assert(fwrite(bases,sizeof bases,1,out)==1);
  if(kind==2){startup_transform_capture(out,root);startup_transform_capture(out,host(root->parent));
   const QuadTextureResource *standalone[4]={models.first,models.second,assets.route,assets.shadow};
   const EventScript *script=&droid;word(out,assets.route_base);
  word(out,assets.droid_base);
   for(unsigned i=0;i<4;++i)assert(fwrite(standalone[i],sizeof *standalone[i],1,out)==1);
   assert(fwrite(script,4,1,out)==1);assert(fwrite(script->matrix,64,1,out)==1);
   assert(fwrite(&script->base,32,1,out)==1);
   for(unsigned i=0;i<8;++i)assert(fputc(fill,out)!=EOF); /* retired retail +0x68..+0x6f: droid's fill */
   word(out,0); /* Retired retail +0x70: cleared by the loader. */
   assert(fwrite(script->active,12,1,out)==1&&fwrite(script->pos,12,1,out)==1);
   assert(fwrite(script->counter,8,1,out)==1&&fwrite(script->last,24,1,out)==1&&fwrite(script->pending,8,1,out)==1);
   startup_object_capture(out,host(script->obj),root);
  }
  Gte *live=&gte;
  for(unsigned i=0;i<32;++i){word(out,gte_read_data(live,i));
  word(out,gte_read_ctrl(live,i));}
  static u16 pixels[VRAM_W*VRAM_H];gpu_copy_vram(pixels);
  assert(fwrite(pixels,sizeof pixels,1,out)==1);
 }
 ship_frame_restore_draw(&loading_frame);assert(ship_frame_bind(NULL)==&loading_frame);
 free(arena);free(scratch);
 puts("startup: 12 real-asset model/weapon/full-construction runs");
}

#include "player_slots.h"
static void frontend_state_cases(FILE *out)
{
 RosterEntry storage[2];PlayerSlots slots;u8 racer_class_by_slot[15],racer_ship_by_slot[15];
 RosterEntry *entry=&storage[0],*config=&storage[1];
 for(unsigned scenario=0;scenario<512;++scenario)for(unsigned direct=0;direct<2;++direct){
  u8 fill=(u8)(scenario*37);u32 seed=0x12345678u+scenario*977;
  memset(entry,fill,sizeof *entry);memset(config,fill,sizeof *config);
  RosterEntry *active=(scenario&1)?entry:config;
  active->entrant_count=entry->entrant_count=(u8)(4+scenario%12);
  entry->ship_class_pool[0]=(u8)(scenario%8);entry->ship_class_pool[1]=(u8)((scenario/8)%8);
  PlayerSlots *players=&slots;
  for(unsigned i=0;i<4;++i){
   static const s32 kinds[]={-1,255,0,1,1,7};
   players->ship[i]=(scenario&(1u<<i))?(s32)(9+i):-1;
   players->cls[i]=kinds[(scenario+i)%6];
  }
  s16 link=(scenario&16)?-1:0;u8 status=(u8)((scenario/32)%3);
  s32 split=(scenario&64)?2:0,secondary=(scenario&128)?-1:10,remote=(scenario&256)?-1:12;
  ShipFrontendGrid state={.players=players,.setup=active,.classes=racer_class_by_slot,
   .ships=racer_ship_by_slot,.random=&seed,.split=split,.secondary=secondary,
   .remote_secondary=remote,.link_enabled=link,.link_status=status};
  memset(racer_class_by_slot,fill,15);memset(racer_ship_by_slot,fill^0x55,15);
  if(direct)ship_frontend_grid(&state);else ship_frontend_players(&state,entry);
  assert(fwrite(players,sizeof *players,1,out)==1);
  roster_fixture_write(out,entry,fill,false,false);
  roster_fixture_write(out,config,fill,false,false);word(out,seed);
  assert(fwrite(racer_class_by_slot,15,1,out)==1);assert(fwrite(racer_ship_by_slot,15,1,out)==1);
 }
 static const s16 directions[]={-32768,-1,0,1,2,3,4,5,6,7,8,9,10,11,12,32767};
 static const u8 axes[]={0,35,36,127,128,220,221,255};
 for(unsigned scenario=0;scenario<1024;++scenario){
  memset(racers,0,16*sizeof *racers);
  for(unsigned i=0;i<16;++i){
   racers[i].ship_index=(s16)i;racers[i].local_view_slot=(u8)((scenario+i)%3==0);
   racers[i].pressed_pad_buttons=(u16)(0xa51du*(scenario+i+1));
  }
  for(unsigned i=14;i<16;++i){
   u8 *pad=racers[i].pad_sample;u16 kind=(scenario&2)?0x7300:(scenario&4)?0x4100:0x2300;
   pad[0]=(u8)kind;pad[1]=(u8)(kind>>8);
   pad[6]=axes[(scenario+i)%8];pad[7]=axes[(scenario/8+i)%8];
  }
  CountdownState countdown;memset(&countdown,(int)(scenario&255),sizeof countdown);
  countdown.halt=(u8)((scenario/8)%3);
  countdown.pause_owner=(u8)((scenario/32)%17-1);
  countdown.run_on=(u8)((scenario/512)%2);
  u8 frontend=(u8)(scenario&1),analog=(u8)(scenario*19);
  s8 repeat=(s8)((scenario/16)%3-1);s32 menu=(scenario&32)?21:7;
  s16 selection=(s16)((scenario/64)%2);s8 viewed=(s8)countdown.pause_owner;
  bool second=frontend?(menu==7||selection==1):viewed==15;
  u16 count=(u16)(scenario%17);s32 primary=(s32)(scenario%18)-1;
  ShipMenuInput input={.racers=racers,.selected=&racers[second?15:14],.countdown=&countdown,
   .count=count,.primary=primary,.frontend=frontend,.repeat=repeat,.analog=&analog};
  for(unsigned d=0;d<sizeof directions/sizeof *directions;++d){
   word(out,(u32)ship_menu_input(&input,directions[d]));
   word(out,analog);
  }
 }
 Gte *live=&gte;CVECTOR color;
 for(unsigned scenario=0;scenario<512;++scenario){
  gte_reset(live);
  for(unsigned i=0;i<32;++i){gte_write_data(live,i,0xa5124769u*(scenario+i+1));gte_write_ctrl(live,i,0x654321u*(scenario+i+1));}
  u16 depth=(u16)(scenario*131);CVECTOR initial={(u8)scenario,(u8)(scenario*37),(u8)(scenario*73),(u8)(scenario*97)};
  color=initial;ship_menu_color(live,&color,depth);assert(fwrite(&color,4,1,out)==1);
  for(unsigned i=0;i<32;++i){word(out,gte_read_data(live,i));word(out,gte_read_ctrl(live,i));}
 }
 puts("frontend: 1024 grid/player transitions, 16384 input queries and 512 full-GTE fades");
}

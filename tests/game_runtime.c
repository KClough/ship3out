/* Consumer parity for retail display, racer viewport/reset and HUD ownership. */
#define _POSIX_C_SOURCE 200809L
#include "racer_runtime.h"
#include "racer_projection.h"
#include "bios_libc.h"
#include "frame.h"
#ifdef SHIP_LOADING_SCREEN
#include "loading_screen.h"
#include "startup_loading.h"
#include <libspu.h>
#endif
#include "roster_capture.h"
#include "controller.h"
#include "pal.h"
#include <libapi.h>
#include <libetc.h>
#include <psyz/gte.h>
#include "record_models.h"
#include "weapon_dispatch.h"
#include "route_markers.h"
#include "birds.h"
#include "scene_record.h"
#include "random_records.h"
#include "race_timing.h"
#include "race_rules.h"
#include "race_finish.h"
#include "progression_awards.h"
#include "race_reset.h"
#include "ship_control.h"
#include "weapon_records.h"
#include "control_map.h"
#include "asset.h"
#include "progression.h"
#include "variable_records.h"
#include "text.h"
#include "hud_corners.h"
#include "standings.h"
#include "../src/game/types/player_profile.h"
#include "challenge_result.h"
#include "code_state.h"
#include <stddef.h>
#include "animation_assets.h"
#include "race_result.h"
#include "screen_overlay.h"
#include "league_standings.h"
#include "progression.h"
#include "records_screen.h"
#include "challenge_summary.h"
#include "wipe/gpu.h"
#include "test_assets.h"
#include <errno.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static FILE *capture,*exe;
static FILE *track_archive;
static char executable_path[sizeof test_assets + sizeof "/files/SCES_028.45"];
static char track_path[sizeof test_assets + sizeof "/files/WIPEOUTC/TRACKM01.PBP"];
#ifdef SHIP_LOADING_SCREEN
static char manifest_path[sizeof test_assets + sizeof "/manifest.txt"];
static bool have_manifest;
#endif

static FILE *open_optional_asset(const char *path)
{
 FILE *file=fopen(path,"rb");
 if(!file && errno!=ENOENT && errno!=ENOTDIR){perror(path);exit(EXIT_FAILURE);}
 return file;
}

static int finish_capture(FILE *out,const char *skipped)
{
 bool missing_exe=*executable_path&&!exe,missing_track=*track_path&&!track_archive;
 assert(fclose(out)==0);
 if(exe)assert(fclose(exe)==0);
 if(track_archive)assert(fclose(track_archive)==0);
 if(skipped){
  fflush(stdout);
  fprintf(stderr,"warning: skipped %s; full retail capture not checked\n",skipped);
  if(missing_exe)fprintf(stderr,"warning: missing %s\n",executable_path);
  if(missing_track)fprintf(stderr,"warning: missing %s\n",track_path);
#ifdef SHIP_LOADING_SCREEN
  if(*manifest_path&&!have_manifest)fprintf(stderr,"warning: missing %s\n",manifest_path);
#endif
 }
 return skipped&&getenv("SHIP_TEST_CAPTURE")?77:0;
}
static heap_blk *temp,*main_heap;
static Racer *racers;
static Ship *ships;
static ViewCamera *cameras;
static ViewObject *views;
static Section *sections;
static RosterEntry setup_storage, *setup=&setup_storage;
static u8 *geometry;
static QuadTextureResource *texture_records;
static s16 (*indices)[21];
static ShipDisplay display;
static ShipHudPackets hud;
static ShipRenderer renderer;
static uint32_t shared_words[256];
static ShipGameRenderer game;
static ShipRacerRuntime runtime;
static Gte gte;
static CameraTracking tracking;
static QuadTextureResource *texture_table[512];
static ShipTextureBank banks[4][2];
static ShipTextureStore textures;
static ShipRenderResources render_resources;
static void *host(const void *p){return (void *)p;}
/* Initializing a racer must select callbacks, never execute control code. */
static void camera_trap(ViewCamera *a,Racer *b){(void)a;(void)b;abort();}
static void player_trap(Ship *a,s32 b,s32 c,ControlState *d){(void)a;(void)b;(void)c;(void)d;abort();}
static void ai_trap(Ship *a,s32 b){(void)a;(void)b;abort();}
void __real_gpu_gp0(u32);
void __wrap_gpu_gp0(u32 word){if(capture)assert(fwrite(&word,4,1,capture)==1);__real_gpu_gp0(word);}
void __real_gpu_gp0_list(const u32 *words, int count);
void __wrap_gpu_gp0_list(const u32 *words, int count)
{
 if(capture)assert(fwrite(words,sizeof *words,count,capture)==(size_t)count);
 __real_gpu_gp0_list(words,count);
}
static void word(FILE *out,u32 x){assert(fwrite(&x,4,1,out)==1);}
/* Racer bytes 0..size in the retail layout. G stores nothing at the retired
 * +5..+7, which held the fixture's fill. */
static void racer_head_capture(FILE *out,const Racer *r,size_t size,int fill)
{
 assert(fwrite(r,5,1,out)==1);
 for(unsigned i=0;i<3;++i)assert(fputc(fill,out)!=EOF);
 if(size>8)assert(fwrite((const u8 *)r+8,size-8,1,out)==1);
}
static void asset_bytes(u32 address,void *bytes,size_t count){u8 header[32];rewind(exe);assert(fread(header,32,1,exe)==1);
 u32 load=ship_asset_u32(header+0x18);assert(address>=load&&fseek(exe,0x800+address-load,SEEK_SET)==0&&fread(bytes,count,1,exe)==1);}
static u32 asset_word(u32 address){u8 bytes[4];asset_bytes(address,bytes,4);return ship_asset_u32(bytes);}
/* Exit through any return path without leaving the fixtures to LeakSanitizer. */
static void release_fixtures(void){
 for(unsigned i=0;i<2;++i){free(display.ot[i]);free(display.packets[i]);}
 free(indices);free(texture_records);free(geometry);free(sections);free(views);free(cameras);
 free(ships);free(racers);free(main_heap);free(temp);
}
static void initialize(void){
 assert(atexit(release_fixtures)==0);
 temp=malloc(0x30000);main_heap=malloc(0x20000);racers=malloc(16*sizeof *racers);ships=malloc(15*sizeof *ships);
 cameras=malloc(15*sizeof *cameras);views=malloc(30*sizeof *views);sections=malloc(3*sizeof *sections);
 geometry=malloc(0x6000);assert(geometry);
 texture_records=malloc(32*sizeof *texture_records);indices=malloc(4*sizeof *indices);
 for(unsigned i=0;i<2;++i){display.ot[i]=calloc(1074,sizeof *display.ot[i]);display.packets[i]=malloc(81920);assert(display.ot[i]&&display.packets[i]);}
 display.packet_capacity=81920;assert(temp&&main_heap&&racers&&ships&&cameras&&views&&sections&&texture_records&&indices);
#if UINTPTR_MAX>UINT32_MAX
 assert((uintptr_t)racers>UINT32_MAX&&(uintptr_t)display.ot[0]>UINT32_MAX);
#endif
 renderer.gte=&gte;game.renderer=&renderer;
}
static void arenas(void){memset(temp,0,0x30000);memset(main_heap,0,0x20000);
 ship_heap_init(temp,0x30000,main_heap,0x20000);
}
static DRAWENV *environment(unsigned index){
 if(index<2)return &display.overlay[index];
 if(index<4)return &display.background[index-2];
 if(index<16)return &display.strips_and_tiles[index-4];
 return &display.quadrants[index-16];
}
static void display_case(FILE *out){arenas();
 ResetGraph(0);for(unsigned i=0;i<32;++i)Psyz_GteCtrlWrite(i,0);
 capture=out;ship_display_init(&display);capture=NULL;
 for(unsigned i=0;i<32;++i){
 word(out,Psyz_GteCtrlRead(i));
 }
 assert(fwrite(display.display,sizeof(DISPENV),2,out)==2);
 const s32 switches[]={0,1,2,-1,1};
 for(unsigned n=0;n<5;++n){
 ship_display_dither(&display,switches[n]);word(out,display.dither_enabled);word(out,display.dither_bits);
 for(unsigned i=0;i<20;++i){DRAWENV *env=environment(i);assert(fwrite(env,28,1,out)==1);
 DR_ENV *packet=&env->dr_env;unsigned len=getlen(packet);
 word(out,len);assert(len<=15&&fwrite(packet->code,4,len,out)==len);
 }
 }
}
static void texture_case(FILE *out,unsigned buffer,unsigned count){arenas();
 memset(texture_records,0,32*sizeof *texture_records);
 for(unsigned i=0;i<32;++i){QuadTextureResource *t=&texture_records[i];t->header.component_1_or_tpage=0x120+i;t->header.component_2_or_clut=0x250+i*3;
  for(unsigned j=0;j<16;++j)((u8 *)t->u_top_left)[j]=(i*17+j*7)&255;
  texture_table[i]=t;
 }
 for(unsigned row=0;row<4;++row)for(unsigned col=0;col<21;++col)indices[row][col]=(row*11+col*5)%32;
 textures=(ShipTextureStore){.textures=texture_table,.capacity=512,.count=32};
 render_resources=(ShipRenderResources){.banks=banks,.bank_capacity=4};ship_texture_banks(&render_resources,&textures,indices,count,buffer);
 assert(fwrite(banks,504,count,out)==count);assert(render_resources.quads==render_resources.quad_buffers[buffer]&&render_resources.split==render_resources.split_buffers[buffer]);
}

static s32 environment_index(const ShipViewport *value){if(!value)return -1;
 for(unsigned i=0;i<20;++i)if(value->draw==environment(i))return i;
 abort();}
static void racer_case(FILE *out,unsigned viewport,unsigned primary,unsigned mode,unsigned participant){
 arenas();unsigned secondary=(primary+1)%4,klass=(viewport*12+primary*4+mode*2+participant)%13;
 memset(racers,0x5c,15*sizeof *racers);memset(ships,0x5c,15*sizeof *ships);memset(cameras,0x5c,15*sizeof *cameras);
 memset(views,0x5c,30*sizeof *views);memset(sections,0,3*sizeof *sections);memset(setup,0,sizeof *setup);setup->entrant_count=4;
 for(unsigned i=0;i<3;++i){sections[i].pos[0]=i*1111;sections[i].pos[1]=-(s32)i*350;sections[i].pos[2]=i*4000+1;
  sections[i].prev=&sections[(i+2)%3];sections[i].next=&sections[(i+1)%3];
 }
 for(unsigned i=0;i<15;++i){racers[i].ship_index=i;racers[i].recording.bits=NULL;ships[i].angle[0]=i*713-1024;
  racers[i].drawenv_page_0=racers[i].drawenv_page_1=NULL;racers[i].camera=&cameras[i];racers[i].camera_transform=&views[15+i];
  cameras[i].object=&views[i];cameras[i].section=&sections[0];views[i].rotation=(MATRIX *)&views[15+i];ships[i].section=&sections[1];ships[i].handler=ai_trap;
 }
 const u8 slots[4]={3,1,0,2};
 memset(&tracking,0x5c,sizeof tracking);
 runtime=(ShipRacerRuntime){.racers=racers,.capacity=15,.count=4,.ships=ships,
  .callbacks={camera_trap,player_trap,ai_trap},.tracking=&tracking,.primary=primary,.secondary=secondary,.excluded={2,3},
  .viewport_mode=viewport,.race_mode=mode?99:0,.participant_mode=participant?2:0,.entrant_slots=slots,.entrant_count=4};
 const u32 addresses[6]={0x80173b04,0x80173b38,0x80173b6c,0x80173ba0,0x80173bd4,0x80173c08};
 /* The later HUD cases use the viewports initialized here even in a partial run. */
 runtime.parameters=exe?
  (ShipRacerClass){asset_word(addresses[0]+klass*4),asset_word(addresses[1]+klass*4),asset_word(addresses[2]+klass*4),asset_word(addresses[3]+klass*4),asset_word(addresses[4]+klass*4),asset_word(addresses[5]+klass*4)}:
  (ShipRacerClass){.d=320,.b38=256,.b6c=100,.ba0=356,.bd4=240,.c08=256};
 ship_racers_init(&runtime);
 for(unsigned i=0;i<4;++i){
  const Racer *r=&racers[i];
  assert(!r->drawenv_page_0&&!r->drawenv_page_1);
  if(i==1||i==primary||(viewport&&i==secondary)){
   assert(r->geom_offset_x==(i!=1&&viewport==2?128:256));
   assert(r->geom_offset_y==(i!=1&&viewport==1?64:128));
  }
 }
 static ShipViewport pages[3][2];
 ship_racers_bind_views(&runtime,pages,&display);
 ship_racers_visual_reset(&runtime,&display,&game,&hud);
 word(out,runtime.selected-racers);word(out,runtime.active-racers);word(out,runtime.extra-racers);
 word(out,game.aspect);word(out,game.screen);word(out,game.distance);word(out,renderer.screen);word(out,renderer.horizontal);word(out,renderer.vertical);word(out,renderer.near);
 assert(fwrite(&tracking,offsetof(CameraTracking,previous_velocity),1,out)==1);
 word(out,64);word(out,8);word(out,32); /* Frozen retail grid-reset words. */
 assert(fwrite(tracking.previous_velocity,sizeof tracking.previous_velocity,1,out)==1);
 for(unsigned i=0;i<4;++i){Racer *r=&racers[i];racer_head_capture(out,r,8,0x5c);
 word(out,r->feedback.enabled);word(out,r->feedback.request_value);word(out,r->feedback.request_priority);
 word(out,r->feedback.effect_value);word(out,r->feedback.effect_priority);word(out,r->feedback.effect_payload);
#define FIELD(name) word(out,(u32)r->name)
 /* Retired +0xdc, +0xe0, +0xf4, +0x104 and +0x374..+0x37a hold what the grid
  * reset (ra 80133bf0) stores in them: 0, 0, 256, 0 and 320, 256, 512, 256. */
 FIELD(held_pad_buttons);FIELD(previous_pad_buttons);FIELD(pressed_pad_buttons);FIELD(destroyed);FIELD(place);word(out,0);word(out,0);
 FIELD(geom_offset_x);FIELD(geom_offset_y);word(out,256);FIELD(rival_arrow_frame);FIELD(rival_arrow_target_frame);FIELD(rival_arrow_step_ticks);word(out,0);FIELD(route_icon_running);
 FIELD(route_icon_closing);FIELD(route_icon_substep);FIELD(route_icon_phase);FIELD(checkpoint_time_remaining);FIELD(camera_sink);FIELD(replay_camera_timer);FIELD(camera_left);FIELD(camera_right);
 word(out,320);word(out,256);word(out,512);word(out,256);FIELD(pickup_blink_timer);
#undef FIELD
 assert(fwrite(r->lap_best_marks,8,1,out)==1);
 word(out,environment_index(r->drawenv_page_0));word(out,environment_index(r->drawenv_page_1));assert(r->f39c==camera_trap);
 word(out,ships[i].handler==(void (*)())player_trap?1:2);assert(ships[i].handler==(void (*)())player_trap||ships[i].handler==(void (*)())ai_trap);
 if(i==primary||i==secondary){assert(r->recording.bits);assert(fwrite(host(r->recording.bits),0x3000,1,out)==1);}else assert(!r->recording.bits);
 ViewCamera *camera=host(r->camera);word(out,(Section *)host(camera->section)-sections);
 assert(fwrite(camera->rot,6,1,out)==1&&fwrite(camera->lag,6,1,out)==1);word(out,camera->flag_1c);
 assert(fwrite(host(camera->object),68,1,out)==1&&fwrite(host(r->camera_transform),68,1,out)==1);
 assert(host(((ViewObject *)host(camera->object))->rotation)==host(r->camera_transform));
 }
 unsigned buffer=(viewport+primary+mode+participant)&1;
 hud.buffer=buffer;ClearOTagR(display.ot[buffer],1074);
 for(unsigned i=0;i<34;++i){s32 z=(i==31?1073:i%4)*64+(i&63);
  ship_hud_point(&hud,i*7-100,i*3-40,i*11,i*13,i*17,z,i%3);
 }
 capture=out;
 DrawOTag(&display.ot[buffer][1073]);DrawSync(0);
 capture=NULL;
 const s16 amounts[6]={-1,0,15,16,17,32767};unsigned which=(viewport*12+primary*4+mode*2+participant)%6;
 ShipHudFlash flash={.force_flash=participant,.flash_rgb={-30,100,250}};
 for(unsigned i=0;i<15;++i)flash.amounts[i]=i*13-10;
 flash.amounts[primary]=amounts[which];
 ClearOTagR(display.ot[buffer],1074);
 const int32_t index=ship_hud_flash_advance(&flash,runtime.active->ship_index);
 ship_hud_flash_emit(&hud,&flash,index);
 word(out,hud.point_count);word(out,flash.force_flash);assert(fwrite(flash.amounts,2,15,out)==15);
 capture=out;
 DrawOTag(&display.ot[buffer][1073]);DrawSync(0);
 capture=NULL;
}



static void progression_cases(FILE *out)
{
 PlayerProfile bank;
 for(unsigned all=0;all<2;++all){
  u32 random=0x739ad8c1;
  for(size_t i=0;i<sizeof bank;++i){random=random*1664525u+1013904223u;((u8 *)&bank)[i]=random>>24;}
  ship_progression_unlock(&bank,all);
  assert(fwrite(&bank,sizeof bank,1,out)==1);
 }
 int32_t order[8];
 for(unsigned i=0;i<8;++i)order[i]=(int32_t)asset_word(0x8016dd68+i*4);
 for(unsigned mode=0;mode<3;++mode)for(unsigned i=0;i<8;++i){
  word(out,ship_progression_track(i,mode,order));
 }
}

static void material_cases(FILE *out)
{
 const unsigned strides[8]={12,24,12,24,20,28,24,36};
 for(unsigned i=0;i<32;++i){QuadTextureResource *texture=&texture_records[i];
  memset(texture,0,sizeof *texture);texture->header.component_0_or_depth=i%3;
  texture->header.component_2_or_clut=0x240+i*7;texture->pixel_x=64*i;texture->pixel_y=(i&1)*256;
 }
 const QuadTextureResource *table[32];for(unsigned i=0;i<32;++i)table[i]=&texture_records[i];
 for(unsigned scenario=0;scenario<128;++scenario){
  u8 records[256];memset(records,0xa9,sizeof records);
  unsigned offset=0;for(unsigned i=0;i<8;++i){records[offset]=i+1;
   if(i==1 || i==3){records[offset+16]=scenario*3;records[offset+17]=scenario*7;records[offset+18]=scenario*11;}
   offset+=strides[i];
  }
  s32 raw=(scenario%5)?(s32)((scenario*31)%241)-120:0;
  raw=(s32)(((scenario*0x7491u)<<16)|(u16)raw);
  s32 clock=(s32)(scenario*0x3967f9d3u);
  VariableRecordList node={.records=(VariableRecord *)records,.count=(scenario%11)?8:0};
  word(out,ship_material_animate(&node,raw,clock,scenario%3,table,32));
  assert(fwrite(records,sizeof records,1,out)==1);
 }
}
/* helpers routes colour, the display wait and the draw-callback restore
 * through 800eead0/800eeea0/800eeb58 instead of direct state, with a marker
 * draw callback installed before init that the restore must reinstall.
 * Draw completes before the restore, so the marker never runs. */
static void frame_draw_marker(void) { abort(); }
static void frame_case(FILE *out,unsigned count,unsigned helpers)
{
 u8 *arena=malloc(0x300000);assert(arena);
 ship_heap_init(arena,0x300000,main_heap,0x20000);
 ship_psyz_clock_reset();ResetGraph(0);
 ShipFrame frame={.renderer=&renderer};assert(ship_frame_bind(&frame)==NULL);
 ship_frame_resize(&frame,(heap_blk *)arena,count);
 if(helpers)DrawSyncCallback(frame_draw_marker);
 capture=out;ship_frame_init(&frame);ship_frame_mask(&frame,count&1);capture=NULL;
 VSyncCallback(ship_frame_vblank);
 DRAWENV environment;memset(&environment,0,sizeof environment);
 SetDefDrawEnv(&environment,32,64,128,64);environment.isbg=1;
 SetDrawEnv(&environment.dr_env,&environment);
 DISPENV screen;SetDefDispEnv(&screen,0,0,512,256);
 RECT upload_area={8,16,2,3};u32 upload_pixels[3]={0x12345678,0x9abcdef0,0x13579bdf};
 if(count>=2){
  /* A display barrier holds both submissions in the queue until vblank.
   * Each distinct environment must retain its primitive tail when the draw
   * completion callback dispatches the second buffer. Capture real GP0 output
   * and VRAM, rather than asserting a particular adapter's private links. */
  DRAWENV deferred[2]={environment,environment};
  ship_frame_color(&frame,11,21,31);
  capture=out;ship_frame_barrier(&frame,NULL);
  for(unsigned queued=0;queued<2;++queued){
   const u32 payload[3]={queued?0x6000f800u:0x600000f8u,
      (20u<<16)|(10u+queued*20u),(8u<<16)|8u};
   ship_frame_claim(&frame);
   TILE *tile=(TILE *)renderer.packets;renderer.packets+=sizeof *tile;
   setlen(tile,3);memcpy((u8 *)tile+sizeof(OT_TYPE),payload,sizeof payload);
   setaddr(tile,renderer.ot[1072].tag);renderer.ot[1072].tag=(uintptr_t)tile;
   ship_frame_submit(&frame,&deferred[queued]);
  }
  VSync(0);VSync(0);DrawSync(0);
  capture=NULL;
  for(unsigned pixel=0;pixel<2;++pixel){
   gpu_gp0(0xc0000000u);gpu_gp0((84u<<16)|(42u+pixel*20u));gpu_gp0(0x00010001u);
   word(out,gpu_read());
  }
  ship_frame_reset(&frame);
 }
 for(unsigned iteration=0;iteration<18;++iteration){
  /* Hold earlier slots for the first claim so multi-buffer cases exercise
   * the per-buffer extended primitive base, not just the all-zero slot. */
  if(iteration==0)for(unsigned i=0;i+1<count;++i)frame.buffers[i].claimed=1;
  ship_frame_claim(&frame);
  word(out,frame.primitive_count);word(out,frame.primitive_base);
  if(iteration==0)for(unsigned i=0;i+1<count;++i)frame.buffers[i].claimed=0;
  if(iteration==0){
   /* Retail's entire 81920-byte arena can hold 10240 one-word commands.
    * Native tail alignment, not just tag growth, must fit every packet. */
   heap_blk *allocation=(heap_blk *)arena;
   while(allocation && allocation->block!=renderer.packets)allocation=allocation->next;
   assert(allocation && allocation->size>=10240*sizeof(DR_TPAGE));
   for(unsigned i=0;i<10240;++i){
    DR_TPAGE *command=(DR_TPAGE *)renderer.packets;renderer.packets+=sizeof *command;
    SetDrawTPage(command,0,0,i&1);setaddr(command,renderer.ot[0].tag);
    renderer.ot[0].tag=(uintptr_t)command;
   }
  }
  if(helpers)ship_frame_color(&frame,iteration*13,iteration*7,iteration*3);
  else{frame.color[0]=iteration*13;frame.color[1]=iteration*7;frame.color[2]=iteration*3;}
  capture=out;ship_frame_submit(&frame,&environment);ship_frame_barrier(&frame,iteration&1?&screen:NULL);
  if(iteration%6==0)ship_frame_upload(&frame,&upload_area,upload_pixels);
  /* The first wait consumes the previous display; the second waits for
   * this iteration's barrier display. */
  if(helpers && (iteration&1))for(unsigned wait=0;wait<2;++wait){
   int before=VSync(-1);ship_frame_wait(&frame);word(out,(u32)(VSync(-1)-before));
   word(out,frame.enabled);word(out,frame.fields);word(out,frame.tail);word(out,frame.busy);
  }
  DrawSync(0);VSync(0);capture=NULL;
  word(out,frame.index);word(out,frame.head);word(out,frame.tail);word(out,frame.busy);
  word(out,frame.enabled);word(out,frame.fields);word(out,frame.period);word(out,frame.nesting);
  for(unsigned i=0;i<count;++i)word(out,frame.buffers[i].claimed);
 }
 capture=out;ship_frame_reset(&frame);ship_frame_resize(&frame,(heap_blk *)arena,0);capture=NULL;
 VSyncCallback(NULL);
 if(helpers){ship_frame_restore_draw(&frame);word(out,DrawSyncCallback(NULL)==(u_long)(uintptr_t)frame_draw_marker);}
 else DrawSyncCallback(frame.previous_draw);
 assert(ship_frame_bind(NULL)==&frame);
 assert(!((heap_blk *)arena)->flag && !((heap_blk *)arena)->next);
 free(arena);ship_heap_init(temp,0x30000,main_heap,0x20000);
}
static void libc_cases(FILE *out)
{
 /* BIOS console printing has its own contract: zero return, byte characters,
  * ignored h modifiers, and puts without an added newline. */
 FILE *console=tmpfile();assert(console);
 word(out,ship_bios_printf(console,"log %s %ld %08x %c %%\n","ship",-1,0x89abcdefu,0x180));
 word(out,ship_bios_printf(console,"%hd/%hu ",0x12348001,0x89abcdefu));
 word(out,ship_bios_puts(console,"tail"));
 long console_size=ftell(console);assert(console_size>=0 && console_size<256);rewind(console);
 unsigned char console_bytes[256];assert(fread(console_bytes,1,console_size,console)==(size_t)console_size);
 word(out,console_size);assert(fwrite(console_bytes,1,console_size,out)==(size_t)console_size);assert(fclose(console)==0);
 /* Every byte, including negative plain char, must follow BIOS byte semantics. */
 char first[3],second[3];
 for(unsigned i=0;i<256;++i){first[0]=(char)i;first[1]='x';first[2]=0;
  second[0]=(char)(255-i);second[1]='x';second[2]=0;
  word(out,ship_bios_toupper((s8)i));
  word(out,ship_bios_strcmp(first,second));word(out,ship_bios_strncmp(first,second,i%4));
 }
 const char *numbers[]={"0","-1","2147483647","-2147483648","4294967295","4294967296","\t\r +1987x","-999999999999999999999","no digits"};
 for(unsigned i=0;i<sizeof numbers/sizeof *numbers;++i){
  word(out,ship_bios_atoi(numbers[i]));
 }
 for(unsigned seed=0;seed<4;++seed){
  ShipBiosRandom random={seed?0x81234567u*seed:1};
  for(unsigned i=0;i<1024;++i){
   word(out,ship_bios_rand(&random));
  }
 }
 const char *formats[]={"%d","%d/%d","%x %08x","[%.2d]","[%d] %d","0%c","%ld %lu","%hd %hu","%+08d % d","%*d","%.*d"};
 const u32 values[][2]={{0x80000000,0},{0xffffffff,0x7fffffff},{0x81234567,0xffffffff},{1,0},{8,4},{'3',0},{0x80000000,0xffffffff},{0x00018001,0x12345678},{0xffffffff,2},{(u32)-8,15},{4,9}};
 for(unsigned i=0;i<sizeof formats/sizeof *formats;++i){char result[256];memset(result,0x37,sizeof result);u32 returned;
  returned=ship_bios_sprintf(result,formats[i],values[i][0],values[i][1]);
  word(out,returned);assert(fwrite(result,sizeof result,1,out)==1);
 }
 for(unsigned direction=0;direction<2;++direction){u8 bytes[32];for(unsigned i=0;i<32;++i)bytes[i]=i;u32 offset=direction?0:3;
  assert(ship_bios_memcpy(bytes+offset,bytes+3-offset,20)==bytes+offset);
  assert(fwrite(bytes,sizeof bytes,1,out)==1);
 }
}
static void projection_cases(FILE *out)
{
 u32 random=0x37ca82d1;
 for(unsigned i=0;i<1024;++i){
  s32 p[6];
  for(unsigned j=0;j<6;++j){random=random*1664525u+1013904223u;p[j]=(s16)(random>>8);}
  /* Nonzero signed divisors; the first eight cases retain boundary operands. */
  if(i<8){p[0]=(i&1)?-32768:32767;p[1]=(i&2)?-32768:32767;
   p[2]=(i&4)?-32768:32767;p[3]=(i&1)?-32768:32767;}
  if(!p[2])p[2]=1;
  if(!p[3])p[3]=1;
  if(!p[4])p[4]=1;
  if((s32)(((u32)p[5]*(u32)p[2])<<8)==INT32_MIN && p[3]*p[4]==-1)p[5]=1;
  /* Bits above bit 15 must not participate in the retail projection width. */
  p[2]=(s32)((random&0xffff0000u)|(u16)p[2]);
  ship_game_projection(&game,p[0],p[1],p[2],p[3],p[4],p[5]);
  word(out,game.aspect);word(out,game.screen);word(out,game.distance);
  word(out,renderer.screen);word(out,renderer.near);word(out,renderer.horizontal);word(out,renderer.vertical);
 }
}
static void index_case(FILE *out,u16 initial){arenas();
 FILE *archive=track_archive;u8 entry[12];
 /* Retail table entry 18: sixteen 21-index material rows, not a generated fixture. */
 assert(fseek(archive,88+18*12,SEEK_SET)==0&&fread(entry,12,1,archive)==1);
 u32 offset=ship_asset_u32(entry),size=ship_asset_u32(entry+4),packed=ship_asset_u32(entry+8);
 assert(size==672&&packed<=4096&&fseek(archive,offset,SEEK_SET)==0);
 assert(ship_heap_alloc_front(temp,8192));
 u8 *toc=(u8 *)temp+256,*source=(u8 *)temp+4096;
 memcpy(toc,entry,12);ship_asset_put32(toc,4096);assert(fread(source,packed,1,archive)==1);
 ship_archive_view(temp,toc,1,0);
 u16 count=initial;s16 (*rows)[21]=ship_texture_indices(&count);word(out,count);word(out,ship_archive.next);assert(fwrite(rows,42,16,out)==16);
}

typedef struct {
    const TrackObject *source;
    unsigned fresh, repeated;
    u32 stamp;
} WatchVisit;

static void watch_draw(WatchVisit *visit, const ShipWorldView *view)
{
    const TrackObject *source = visit->source;
    assert(ship_track_object_stamp(source) == 0xfeed);
    assert(source->view->x == 0 && source->view->y == 0 && source->view->z == 0);
    *visit = (WatchVisit){.source = source, .stamp = view->stamp};
    assert(ship_circuit_object_seen(view->seen, 0));
    for (size_t i = 0; i < view->object_count; ++i) {
        const ShipWorldObject *object = &view->objects[i];
        assert(object->index == 0);
        assert(object->origin[0] == 17 && object->origin[1] == -5 && object->origin[2] == 29);
        if (object->fresh) {
            assert(i == 0);
            ++visit->fresh;
        } else ++visit->repeated;
    }
}

static void driving_draw(TrackObject **objects, const ShipWorldView *view)
{
    assert(!view->seen && view->object_count == 3);
    /* The last pose and tag are already installed at draw entry. */
    for (unsigned i = 0; i < 2; ++i) {
        assert(ship_track_object_stamp(objects[i]) == view->stamp);
        assert(objects[i]->view->x == objects[i]->x);
    }
    assert(view->objects[0].index == 1 && view->objects[0].fresh);
    assert(view->objects[1].index == 0 && view->objects[1].fresh);
    assert(view->objects[2].index == 0 && !view->objects[2].fresh);
    assert(view->objects[0].origin[0] == 42 && view->objects[1].origin[0] == 21);
}

static void watch_visibility_case(void)
{
    TrackPoint points[] = {{0, 0, 256}, {0, 0, 0}};
    TrackFace face = {.flags = 1, .point = {0, 1}};
    u16 forward[] = {(1 << 13) | (2 << 10), 1}, backward[] = {(1 << 13) | (1 << 10) | 2}, driving[] = {0};
    s16 shared[] = {0};
    ViewObject pose = {0};
    TrackObject object = {.view = &pose, .x = 17, .y = -5, .z = 29};
    TrackObject *objects[] = {&object};
    ship_track_object_set_stamp(&object, 0xfeed);
    Section track[4] = {
        {.visibility_lists = {forward, backward, driving}, .visibility_counts = {2, 1, 1},
         .objects = shared, .object_count = 1},
        {.visibility_stamp = 0x1235},
        {.visibility_stamp = 0x7892, .objects = shared, .object_count = 1},
        {.visibility_stamp = 0x567b},
    };
    Circuit circuit = {.faces = &face, .face_count = 1, .points = points, .sections = track, .section_count = 4};
    ViewCamera player = {.section = track}, first = {.section = track}, second = {.section = track, .rot = {2048}};
    ShipGameVisibility players = {.frame = 0xfffffffcu, .directions = {0, 1}};
    ship_game_visibility(&players, &circuit, 1, &player, 0, NULL);
    assert(players.frame == 0 && track[0].visibility_stamp == 1);
    ShipCircuitResources resources = {.circuit = circuit, .objects = objects, .object_count = 1};
    ship_game_visit_world(&resources, &players, &player, NULL, NULL);
    assert(ship_track_object_stamp(&object) == 0xfeed && pose.x == 0); /* selector zero */
    ShipWatchVisibility watch;
    ship_game_watch_visibility(&watch, &circuit, &players, &first, &second);
    assert(ship_game_watch_stamp(&watch, &track[0]) == (watch.view.frame | 1));
    assert(ship_game_watch_stamp(&watch, &track[1]) == (watch.view.frame | 1));
    assert(ship_game_watch_stamp(&watch, &track[2]) == (watch.view.frame | 3));
    assert(ship_game_watch_stamp(&watch, &track[3]) == (watch.view.frame | 2));
    assert(ship_game_watch_stamp(NULL, &track[2]) == 0x7892);
    ShipWorldObject selected[2];
    ShipWorldView world;
    const ShipWorldSink sink = {.storage = selected, .capacity = 2, .repeats = true};
    WatchVisit visit = {.source = &object};
    ship_game_visit_watch_world(&resources, &watch, &first, &sink, &world);
    watch_draw(&visit, &world);
    assert(visit.stamp == watch.view.frame && visit.fresh == 1 && visit.repeated == 1);
    ship_game_visit_watch_world(&resources, &watch, &first, &sink, &world);
    watch_draw(&visit, &world);
    assert(visit.fresh == 0 && visit.repeated == 2);
    ship_game_visit_watch_world(&resources, &watch, &second, &sink, &world);
    watch_draw(&visit, &world);
    assert(visit.stamp == (watch.view.frame | 1) && visit.fresh == 1 && visit.repeated == 0);

    /* A new spectator pass forgets the previous views, even at the same
     * driving frame. Aliased cameras both use the second slot. */
    ship_game_watch_visibility(&watch, &circuit, &players, &first, &first);
    assert(ship_game_watch_stamp(&watch, &track[3]) == 0);
    ship_game_visit_watch_world(&resources, &watch, &first, &sink, &world);
    watch_draw(&visit, &world);
    assert(visit.stamp == (watch.view.frame | 1) && visit.fresh == 1 && visit.repeated == 1);
    ship_game_visit_watch_world(&resources, &watch, &first, &sink, &world);
    watch_draw(&visit, &world);
    assert(visit.fresh == 0 && visit.repeated == 2);
    assert(ship_track_object_stamp(&object) == 0xfeed && object.x == 17 && object.y == -5 && object.z == 29);
    assert(pose.x == 0 && pose.y == 0 && pose.z == 0);
    assert(track[0].visibility_stamp == 1 && track[1].visibility_stamp == 0x1235);
    assert(track[2].visibility_stamp == 0x7892 && track[3].visibility_stamp == 0x567b);
    assert(players.frame == 0 && players.cameras[0] == &player && !players.cameras[1]);
    assert(players.directions[0] == 2 && players.directions[1] == 1);

    /* Even without a sink the second slot wins, installs the pose once
     * and leaves the stamp that gates a repeated visit and owned batches. */
    ship_game_visibility(&players, &circuit, 1, &player, 0, &player);
    ship_game_visit_world(&resources, &players, &player, NULL, NULL);
    assert(ship_track_object_stamp(&object) == (players.frame | 1));
    assert(pose.x == 17 && pose.y == -5 && pose.z == 29);
    object.x = 21;
    ship_game_visit_world(&resources, &players, &player, NULL, NULL);
    assert(pose.x == 17);

    /* Reverse object order within each section; retain the repeat
     * from the later section without treating it as another pose write. */
    ViewObject other_pose = {0};
    TrackObject other = {.view = &other_pose, .x = 42};
    TrackObject *both[] = {&object, &other};
    s16 indices[] = {0, 1};
    track[0].objects = indices;
    track[0].object_count = 2;
    resources.objects = both;
    resources.object_count = 2;
    ShipWorldObject entries[3];
    const ShipWorldSink driving_sink = {.storage = entries, .capacity = 3, .repeats = true};
    ship_game_visibility(&players, &circuit, 1, &player, 0, &player);
    ship_game_visit_world(&resources, &players, &player, &driving_sink, &world);
    driving_draw(both, &world);
    assert(ship_track_object_stamp(&other) == (players.frame | 1));
}

typedef ShipBirdRecord BirdRecord;
/* No call writes the model word; its low half keeps the fill pattern. */
#define BIRD_RECORD_WORD(r) ((u32)(uintptr_t)(r).model)
static void notify_model(const ShipWeaponView *view,const ShipWeapons *weapons,CallbackRecord *record,
                         void (*notify)(CallbackRecord *,const ShipWeapons *))
{
 weapons->output->kind=SHIP_WEAPON_NONE;
 notify(record,weapons);
 ShipWeaponSample sample;
 ship_weapon_sample(&sample,weapons,record,NULL);
 ship_weapon_emit(view,&sample);
}

/* The retail dump interleaves local matrices and the last projection of
 * each node. These fixtures flush at most once before the final draw;
 * repeated preset nodes survive in the unused suffix of a full queue. */
static void capture_projection(FILE *out,const ShipModelQueue *queue,int count,const TransformObject *source)
{
 TransformObject retail=*source;
 for(int i=0;i<64;++i){
  const int slot=(count+i)%64;
  if(queue->nodes[slot] && queue->nodes[slot]->transform==source){
   memcpy(retail.cached_transform,&queue->projected[slot],sizeof retail.cached_transform);
   retail.transform_dirty=0;
  }
 }
 assert(fwrite(&retail,68,1,out)==1);
}

/* kind 0: world and model pipeline; 1: record/gate notify hooks over the
 * model queue; 2: bird draws over the model queue; 3: bird projection
 * with HUD points and draws over the model queue. */
static void world_case(FILE *out,unsigned selector,unsigned kind){
 texture_case(out,selector&1,4);unsigned buffer=selector&1;memset(geometry,0,0x6000);
 TrackPoint *points=(TrackPoint *)geometry;TrackFace *faces=(TrackFace *)(geometry+0x100);
 Circuit *c=(Circuit *)(geometry+0x200);TrackObject *object=(TrackObject *)(geometry+0x300);
 TrackObject **table=(TrackObject **)(geometry+0x400);
 s16 *object_indices=(s16 *)(geometry+0x500);
 u16 (*visibility)[3][2]=(u16 (*)[3][2])(geometry+0x600);s16 (*vertices)[6]=(s16 (*)[6])(geometry+0x700);
 u8 *primitive=geometry+0x800;TransformObject *root=(TransformObject *)(geometry+0x900);
 ObjectHeader *nodes=(ObjectHeader *)(geometry+0x1000);TransformObject *transforms=(TransformObject *)(geometry+0x1200);
 points[0]=(TrackPoint){-128,-128,4096};points[1]=(TrackPoint){128,-128,4096};points[2]=(TrackPoint){-128,128,4096};points[3]=(TrackPoint){128,128,4096};
 for(unsigned i=0;i<2;++i){for(unsigned j=0;j<4;++j)faces[i].point[j]=j;faces[i].flags=1;
  faces[i].tint_bytes[0]=180-i*30;faces[i].tint_bytes[1]=90+i*40;faces[i].tint_bytes[2]=40+i*20;}
 const s16 packed_vertices[2][6]={{-128,-128,4096,4096,128,-128},{-128,128,4096,4096,128,128}};memcpy(vertices,packed_vertices,sizeof packed_vertices);
 primitive[0]=1;primitive[4]=0;primitive[5]=1;primitive[6]=2;primitive[8]=91;primitive[9]=73;primitive[10]=177;
 root->local_m00=root->local_m11=root->local_m22=4096;
 object_indices[0]=0;object_indices[1]=0;
 memset(sections,0,3*sizeof *sections);memset(cameras,0,3*sizeof *cameras);memset(views,0,3*sizeof *views);
 static const s16 angles[8]={0,512,1536,2048,3072,32767,-32768,-513};
 for(unsigned i=0;i<2;++i){
  sections[i].face=i;sections[i].face_count=1;sections[i].object_count=i+1;
  for(unsigned dir=0;dir<3;++dir){visibility[i][dir][0]=(selector<<13)|(dir==0?1:0)|(dir==2?1<<10:0);
   visibility[i][dir][1]=(selector<<13)|i;sections[i].visibility_counts[dir]=dir==1?2:1;
   sections[i].visibility_lists[dir]=visibility[i][dir];
  }
  cameras[i].rot[0]=angles[(selector+i)%8];views[i].x=i*64;
  sections[i].objects=object_indices;cameras[i].object=&views[i];cameras[i].section=&sections[i];views[i].rotation=(MATRIX *)root;
 }
 VariableRecordList *model=&object->list;model->vertex_count=2;model->count=1;
 c->point_count=4;c->face_count=2;c->section_count=2;
 model->table=(VariableRecordTableEntry *)vertices;model->records=(VariableRecord *)primitive;
 object->view=&views[2];table[0]=object;c->points=points;c->faces=faces;c->sections=sections;
 ShipCircuitTriangle triangles[2]={0};ShipCircuitBatch batches[2];
 for(unsigned i=0;i<2;++i){triangles[i].triangle.visible=true;triangles[i].triangle.texture=UINT32_MAX;
  for(unsigned j=0;j<3;++j){triangles[i].triangle.point[j]=(const ShipTrackPoint *)&points[j];triangles[i].triangle.color[j]=(CVECTOR){31,147,201,0};}
  batches[i]=(ShipCircuitBatch){.triangles=&triangles[i],.count=1};}
 ShipCircuitResources resources={.circuit=*c,.objects=table,.object_count=1,.batches=batches};
 game=(ShipGameRenderer){.renderer=&renderer,.circuit=&resources,.banks=banks,.aspect=256,.screen=256,.distance=0};
 ShipGameVisibility views_visible={.frame=0x100+selector*16};
 ShipClipInput clip={0};ShipTrackVertex track[32];ShipTriangleWorkspace triangle;
 renderer=(ShipRenderer){.gte=&gte,.ot=display.ot[buffer],.packets=display.packets[buffer],.quads=render_resources.quad_buffers[buffer],
  .split=render_resources.split_buffers[buffer],.clip=&clip,.track_workspace=track,.triangle_workspace=&triangle,.shared=shared_words,
  .width=512,.height=256,.screen=160,.horizontal=160,.vertical=128,.near=160,.quad_order={{0,1,3,2}},.tri_order={{0,1,2,0}}};
 gte_reset(&gte);Gte *live_gte=&gte;
 ClearOTagR(display.ot[buffer],1074);
 gte_write_ctrl(live_gte,24,256<<16);gte_write_ctrl(live_gte,25,128<<16);gte_write_ctrl(live_gte,26,256);
 gte_write_ctrl(live_gte,27,-4194);gte_write_ctrl(live_gte,28,0x1400000);gte_write_ctrl(live_gte,29,1365);gte_write_ctrl(live_gte,30,1024);
 unsigned alias=selector==5;
 ship_game_visibility(&views_visible,c,0,&cameras[0],1,&cameras[alias?0:1]);
 game.frame=views_visible.frame;
 word(out,game.frame);word(out,views_visible.directions[0]);word(out,views_visible.directions[1]);
 ShipWorldView world;
 ship_game_visit_world(&resources,&views_visible,&cameras[0],&ship_game_world_storage,&world);
 ship_game_draw_world(&game,&world);
 ship_game_visit_world(&resources,&views_visible,&cameras[alias?0:1],&ship_game_world_storage,&world);
 ship_game_draw_world(&game,&world);
 word(out,game.frame);
 word(out,ship_track_object_stamp(object));word(out,sections[0].visibility_stamp);word(out,sections[1].visibility_stamp);assert(fwrite(&views[2].x,4,3,out)==3);
 for(unsigned i=0;i<32;++i){word(out,gte_read_data(live_gte,i));word(out,gte_read_ctrl(live_gte,i));}
 if(kind==0){
 for(unsigned i=0;i<3;++i){nodes[i].list=*model;TransformObject *t=&transforms[i];t->local_m00=t->local_m11=t->local_m22=4096;t->local_tx=i*120;t->local_ty=-(s32)i*64;
  nodes[i].transform=t;t->parent=root;
 }
 ShipModelQueue queue={0};
 for(unsigned i=0;i<3;++i)ship_model_queue_push(&game,&queue,&nodes[i],(u8)i,0x7733aa+i,0);
 TransformObject before[3];memcpy(before,transforms,sizeof before);
 ship_game_render_models(&game,&queue);word(out,queue.count);
 assert(!memcmp(before,transforms,sizeof before));
 for(unsigned i=0;i<3;++i)capture_projection(out,&queue,3,&transforms[i]);
 }else if(kind==1){
 /* Model queue: a selector-dependent preset (up to the full 64), then the
    record/gate notify hooks, so the flush lands at each push position. */
 enum{NODES=6};SceneNodeEntry *entries=(SceneNodeEntry *)(geometry+0x2000);CallbackRecord *records=(CallbackRecord *)(geometry+0x2800);
 for(unsigned i=0;i<NODES;++i){nodes[i].list=*model;TransformObject *t=&transforms[i];t->local_m00=t->local_m11=t->local_m22=4096;t->local_tx=i*120;t->local_ty=-(s32)i*64;
  nodes[i].transform=t;t->parent=root;
 }
 for(unsigned k=0;k<92;++k){unsigned n=k<2?k:2+k%4;
  entries[k].node=&nodes[n];
  entries[k].reserved=k;entries[k].unknown_06=-(s16)k;}
 static const s32 presets[8]={0,64,64,64,61,64,63,2};
 static const s16 record_angles[8]={0,512,-32768,32767,4095,-1,1024,2048};
 static const s16 index_sets[8][4]={{2,3,4,-1},{6,7,8,-32768},{90,91,88,-2},{0,63,64,-1},{86,3,4,-1},{10,91,60,-32768},{2,3,4,-2},{91,7,8,-1}};
 for(unsigned r=0;r<4;++r){CallbackRecord *record=&records[r];record->scene_slot=index_sets[selector][r];
  record->x=(s32)(selector*100+r*37)-300;record->y=-(s32)(selector*53)+r*11;record->z=selector==6&&r==3?0x7fffffff:(s32)(r*400+selector*7);
  record->angle_x=record_angles[(selector+r)%8];record->angle_y=record_angles[(selector+r+3)%8];record->angle_z=record_angles[(selector+r+5)%8];}
 s32 preset=presets[selector];
 ShipModelQueue queue={0};static Position gate;
 const ShipGateHazard hazard={.gate=&gate};
 ShipWeaponOutput output;
 const ShipWeapons notify={.entries=entries,.gate_hazard=&hazard,.output=&output};
 const ShipWeaponView view={.game=&game,.queue=&queue};
 for(s32 j=0;j<preset;++j)ship_model_queue_push(&game,&queue,&nodes[j%NODES],(u8)(j%3),0x7733aa+j,0);
 for(unsigned k=0;k<9;++k)gate.grid[k]=(VECTOR){(s32)(k*1000+selector),-(s32)(k*300),(s32)(k*77-400),0};
 for(unsigned step=0;step<7;++step){
  switch((step+selector)%7){
  case 0:notify_model(&view,&notify,&records[0],ship_record_model_draw);break;
  case 1:notify_model(&view,&notify,&records[1],ship_record_model_pitch_draw);break;
  case 2:notify_model(&view,&notify,&records[1],ship_record_model_first_draw);break;
  case 3:notify_model(&view,&notify,&records[2],ship_gate_hazard_draw);break;
  case 4:notify_model(&view,&notify,&records[3],ship_record_model_draw);break;
  case 5:notify_model(&view,&notify,&records[3],ship_record_model_draw);
         notify_model(&view,&notify,&records[2],ship_record_model_draw);break;
  default:notify_model(&view,&notify,&records[3],ship_record_model_pitch_draw);break;}
  word(out,queue.count);
 }
 for(s32 j=0;j<queue.count;++j){word(out,(u32)(queue.nodes[j]-nodes));word(out,queue.modes[j]);if(queue.modes[j]==1)word(out,queue.colors[j]);}
 const int count=queue.count;
 ship_game_render_models(&game,&queue);word(out,queue.count);
 for(unsigned i=0;i<NODES;++i)capture_projection(out,&queue,count,&transforms[i]);
 }else{
 /* Bird draws (800fa864, identical 800fbeb8 over the other frames): the
    same presets put the 64-entry flush inside each hook in turn, and two
    wing triangles render the copied frame corners (vertices 4..7). */
 enum{NODES=4};
 BirdEntry *birds=(BirdEntry *)(geometry+0x2000);BirdRecord *records=(BirdRecord *)(geometry+0x2800);
 VariableRecordTableEntry (*tables)[8]=(VariableRecordTableEntry (*)[8])(geometry+0x2a00);u8 *wing=geometry+0x2c00;
 ShipBirdFrames *frames=(ShipBirdFrames *)(geometry+0x3000); /* gull 80187d14, bbird 801884a8 */
 assert(NODES*sizeof *birds<=0x800&&NODES*sizeof *records<=0x200&&sizeof *frames==0x400);
 wing[0]=1;wing[4]=4;wing[5]=5;wing[6]=6;wing[8]=200;wing[9]=60;wing[10]=30;
 wing[12]=1;wing[16]=4;wing[17]=6;wing[18]=7;wing[20]=40;wing[21]=170;wing[22]=90;
 for(unsigned f=0;f<2;++f)for(unsigned k=0;k<32;++k){ShipBirdFrame *rows[2]={&frames[f].left[k],&frames[f].right[k]};
  for(unsigned side=0;side<2;++side)for(unsigned h=0;h<4;++h){
   rows[side]->first[h]=(s16)((s32)((k*37+h*91+side*53+f*29+selector*11)%601)-300);
   rows[side]->second[h]=(s16)((s32)((k*71+h*43+side*17+f*61+selector*7)%601)-300);}}
 for(unsigned i=0;i<NODES;++i){ObjectHeader *n=&nodes[i];n->list=*model;n->list.vertex_count=8;n->list.count=2;
  TransformObject *t=&transforms[i];t->local_m00=t->local_m11=t->local_m22=4096;t->local_tx=i*120;t->local_ty=-(s32)i*64;
  for(unsigned v=0;v<8;++v)tables[i][v]=(VariableRecordTableEntry){(s16)(v*40-160),(s16)(i*30-45),(s16)(v*25)};
  n->list.table=tables[i];n->list.records=(VariableRecord *)wing;n->transform=t;t->parent=root;
 }
 static const s16 seeds[8]={0,31,7,16,1,30,12,24},bird_angles[8]={0,512,-32768,32767,4095,-1,1024,2048};
 for(unsigned k=0;k<NODES;++k){BirdEntry *c=&birds[k];memset(c,0x3c+(int)k,sizeof *c);
  c->x=(s32)(k*230+selector*40)-450;c->y=(s32)(selector*35)-120+(s32)k*60;c->z=2400+(s32)(k*900+selector*150);
  c->angle_x=bird_angles[(selector+k)%8];c->angle_y=bird_angles[(selector+k+3)%8];c->angle_z=bird_angles[(selector+k+5)%8];
  memset(&records[k],0x77,sizeof records[k]);records[k].seed=seeds[(selector*3+k)%8];
  c->state=(u8 *)&records[k];records[k].model=&nodes[k];
 }
 static const s32 presets[8]={0,64,64,64,61,64,63,2};
 s32 preset=presets[selector];
 ShipModelQueue queue={0};
 for(s32 j=0;j<preset;++j)ship_model_queue_push(&game,&queue,&nodes[j%NODES],(u8)(j%3),0x7733aa+j,0);
 if(kind==2)for(unsigned step=0;step<7;++step){unsigned k=(step+selector)%NODES,bbird=(step+selector/4)%2;
  ship_bird_draw(&game,&queue,&birds[k],&frames[bbird],k,false);word(out,queue.count);
 }else{
 /* Bird projection (800fc5fc over 800fa110): depths under the near limit,
    under the far limit (a HUD point, from the 32-point cap's edge), past
    both (cleared), at zero behind the camera, with limits at 0, 2^31 and
    2^32-1; flags 2/3 skip birds, which keep a stale near class; near
    birds turn and draw. Selector 6
    is a link mode, 7 drops the last bird. */
 ViewObject *view=(ViewObject *)(geometry+0x2f40);
 view->x=(s32)(selector*40)-150;view->y=-(s32)(selector*25);view->z=(s32)(selector*300)-900;
 /* Limits by selector and bird; active birds meet 2^31 and 2^32-1 on
    both limits. Probed selectors replace theirs. */
 static const u32 near_limits[8][4]={{3000,0xffffffffu,0,0x10000},{0x7fffffffu,3000,0,2000},{0},{0},
  {0x80000000u,0,0,0},{0},{0},{0}},
  far_limits[8][4]={{0,0,0x80000000u,0},{0,6000,0xffffffffu,5000},{0},{0},{0,0,0,0xffffffffu},{0},{0},{0}};
 static const s32 hud_presets[8]={0,30,31,32,29,0,31,28};
 for(unsigned k=0;k<NODES;++k){BirdEntry *c=&birds[k];unsigned bbird=(k+selector)%2;
  c->active=(u8)((selector+k)%5!=0);c->shown=(u8)((selector*3+k)%7!=0?1+k%2:0);c->depth_class=2; /* stale, kept by skipped birds */
  c->near_depth=(s32)near_limits[selector][k];c->far_depth=(s32)far_limits[selector][k];
  c->point_red=(u8)(k*60+selector*9);c->point_green=(u8)(200-k*40);c->point_blue=(u8)(selector*31+k);
  if(k==3&&selector%2)c->z=-(s32)(3000+selector*100);
  c->wing_frames=&frames[bbird];
 }
 /* Selectors 2, 3, 5 and 7 first project each bird (RTPS, as the depths
    are all taken before any draw) and put the limits at depth+{0,1}. */
 if(0xacu>>selector&1)for(unsigned k=0;k<NODES;++k){BirdEntry *c=&birds[k];
  u32 x=(u32)c->x+(u32)view->x,y=(u32)c->y+(u32)view->y,z=(u32)c->z+(u32)view->z;
  gte_write_data(live_gte,0,(x&0xffffu)|y<<16);gte_write_data(live_gte,1,z);gte_execute(live_gte,0x4a180001);
  u32 depth=gte_read_data(live_gte,19);c->near_depth=(s32)(depth+k%2);c->far_depth=(s32)(depth+(k/2)%2);}
 s32 link=selector==6?2:0,count=selector==7?NODES-1:NODES;
 hud.display=&display;ship_hud_points_init(&hud);hud.buffer=(s16)buffer;hud.point_count=hud_presets[selector];
 ShipBirds set={.entries=birds,.count=count,.gte=&gte};
 ShipBirdSamples samples;
 ship_bird_observe(&set,link,view,game.renderer->gte,&samples);
 if(!link)ship_bird_emit(&set,&samples,&hud,&game,&queue);
 word(out,(u32)hud.point_count);word(out,(u32)queue.count);
 for(unsigned k=0;k<NODES;++k){const BirdEntry *c=&birds[k];
  word(out,(u32)c->depth_class);word(out,c->shown);word(out,(u16)c->angle_x);word(out,(u16)c->angle_y);word(out,(u16)c->angle_z);
  word(out,(u16)c->yaw_error);word(out,(u16)c->pitch_error);word(out,(u16)c->roll_rate);}
 }
 for(s32 j=0;j<queue.count;++j){word(out,(u32)(queue.nodes[j]-nodes));word(out,queue.modes[j]);if(queue.modes[j]==1)word(out,queue.colors[j]);}
 const int count=queue.count;
 ship_game_render_models(&game,&queue);word(out,queue.count);
 for(unsigned i=0;i<NODES;++i){capture_projection(out,&queue,count,&transforms[i]);assert(fwrite(tables[i],sizeof tables[i],1,out)==1);}
 }
 for(unsigned i=0;i<32;++i){word(out,gte_read_data(live_gte,i));word(out,gte_read_ctrl(live_gte,i));}
 capture=out;
 DrawOTag(&display.ot[buffer][1073]);DrawSync(0);
 capture=NULL;
}

/* Racer clone notify hooks (80153400/80153a68): ship angles, both timers'
 * low halves, control bit 2, flag 4 against the viewed ship, and the
 * stamped/animated records of two clone nodes. Presets stay below the
 * flush, which the model-queue pipelines cover. */
static unsigned clone_draw_cases(FILE *out,unsigned *retextured)
{
 const unsigned strides[8]={12,24,12,24,20,28,24,36};
 for(unsigned i=0;i<32;++i){QuadTextureResource *texture=&texture_records[i];
  memset(texture,0,sizeof *texture);texture->header.component_0_or_depth=i%3;
  texture->header.component_2_or_clut=0x240+i*7;texture->pixel_x=64*i;texture->pixel_y=(i&1)*256;
 }
 memset(geometry,0,0x6000);
 ObjectHeader *nodes=(ObjectHeader *)(geometry+0x1000);TransformObject *transforms=(TransformObject *)(geometry+0x1200);
 u8 *lists=geometry+0x1400;SceneNodeEntry *entries=(SceneNodeEntry *)(geometry+0x2000);
 CallbackRecord *record=(CallbackRecord *)(geometry+0x2800);Ship *ships=(Ship *)(geometry+0x3000);
 unsigned queued=0,stamped=0;
 const QuadTextureResource *table[32];for(unsigned i=0;i<32;++i)table[i]=&texture_records[i];
 static ShipModelQueue queue;static s32 timers5[15],timers11[15];
 for(unsigned i=0;i<2;++i){
  nodes[i].transform=&transforms[i];nodes[i].list.records=(VariableRecord *)(lists+i*256);
 }
 for(unsigned k=0;k<92;++k){
  entries[k].node=&nodes[k&1];
 }
 for(unsigned scenario=0;scenario<256;++scenario){
  unsigned ship=(scenario*7)%15,viewed=scenario%4==0?ship:(scenario*11)%15,animate=scenario&1;
  for(unsigned i=0;i<2;++i){u8 *records=lists+i*256;memset(records,0xa9,256);nodes[i].list.count=(scenario%13)?8:0;
   unsigned offset=0;for(unsigned kind=0;kind<8;++kind){records[offset]=kind+1;
    if(kind==1 || kind==3){records[offset+16]=scenario*3+i;records[offset+17]=scenario*7;records[offset+18]=scenario*11;}
    offset+=strides[kind];}
   memset(&transforms[i],0x5a,0x44);transforms[i].transform_dirty=0;}
  memset(record,0,sizeof *record);
  static const s16 indices[8]={0,1,53,76,90,91,67,14};
  record->scene_slot=indices[(scenario>>1)%8];record->ship_index=ship;
  record->x=(s32)(scenario*0x01234567u);record->y=-(s32)scenario*97;record->z=(s32)(scenario*0x9e3779b9u);
  memset(&ships[ship],0,sizeof ships[ship]);
  ships[ship].angle[0]=(s16)(scenario*0x1357);ships[ship].angle[1]=(s16)(scenario*0x2468);ships[ship].angle[2]=(s16)(scenario*0x0f0f);
  ships[ship].flags=(scenario&2?4u:0u)|(scenario&8?0xfffffff0u:0u);
  s32 timer5=(scenario>>2)%3==0?0:(s32)(((scenario*0x3001u)<<16)|((scenario*37)%121));
  if((scenario>>2)%3==2)timer5=(s32)((scenario*0x3001u+1)<<16);
  s32 timer11=(scenario>>3)%3==0?0:(s32)(((scenario*0x501u)<<16)|((scenario*13)%120));
  if((scenario>>3)%3==2)timer11=(s32)(((scenario*0x501u)+1)<<16);
  u32 control=(u32)(scenario*0x3967f9d3u);if(scenario&16)control&=~4u;else control|=4u;
  u16 stamp_base=1+scenario%16,animate_base=scenario%16;s32 preset=(s32)(scenario%40);
  timers5[ship]=timer5;timers11[ship]=timer11;queue.count=0;
  for(s32 j=0;j<preset;++j)ship_model_queue_push(NULL,&queue,&nodes[0],2,0,0);
  ShipWeaponOutput output;
  const ShipWeaponView view={.queue=&queue};
  ShipWeapons clone={.ships=ships,.entries=entries,.timers5=timers5,.timers11=timers11,.output=&output,.control=control,
   .stamp_base=stamp_base,.animate_base=animate_base,.textures=table,.texture_count=32,.viewed_ship=(u8)viewed};
  notify_model(&view,&clone,record,animate?ship_racer_clone_animate_draw:ship_racer_clone_stamp_draw);
  s32 count=queue.count;word(out,count);
  if(count>preset){word(out,(u32)(queue.nodes[count-1]-nodes));word(out,queue.modes[count-1]);}
  queued+=count>preset;
  for(unsigned i=0;i<2;++i){assert(fwrite(lists+i*256,256,1,out)==1);assert(fwrite(&transforms[i],0x44,1,out)==1);
   stamped+=lists[i*256+14]!=0xa9 || lists[i*256+15]!=0xa9;}
 }
 *retextured=stamped;return queued;
}

/* Bird leaves (800f8b78/800f8cd4/800f8e2c/800f96d0/800f9b6c/800fa364) on a
 * synthetic 16-section ring with 64 faces and 96 points. Every scenario
 * rebuilds the ring and eight entries, then runs one reset, turn, grid
 * placement, target pick, drift and signal, dumping the touched entries and
 * the random state after each. Section faces start at 2 + 3s with the third
 * flagged, so the target pick's scan and steps stay inside the faces; leader
 * deltas keep a wrapped dot in 1..INT32_MAX, so the drift never divides by
 * zero. */
#define GUEST(p) ((void *)(p))
static void bird_dump(FILE *out,const BirdEntry *e,const Section *sections,const TrackFace *faces,const BirdRecord *records)
{
 word(out,e->species);word(out,e->bird_id);word(out,e->active);word(out,e->shown);word(out,e->update_offscreen);
 word(out,e->placement_mode);word(out,e->movement_kind);word(out,e->movement_kind_pad);word(out,(u32)e->group_id);word(out,e->deactivate_out_of_range);
 word(out,e->deactivation_pad);word(out,(u32)e->depth_class);word(out,(u32)e->near_depth);word(out,(u32)e->far_depth);
 word(out,e->section?(u32)((const Section *)host(e->section)-sections):~0u);
 word(out,e->face?(u32)((const TrackFace *)host(e->face)-faces):~0u);
 word(out,e->state?(u32)((const BirdRecord *)host(e->state)-records):~0u);
 const s32 *blocks[]={&e->x,&e->velocity_x,&e->steering_x,&e->home_x,&e->landing_offset_x,&e->wander_offset_x,&e->heading_x,&e->target_x};
 for(unsigned b=0;b<8;++b)for(unsigned a=0;a<3;++a)word(out,(u32)blocks[b][a]);
 const s16 *halves[]={&e->flight_speed_scale,&e->orbit_phase_or_timer,&e->wander_phase,&e->angle_x,&e->angle_y,&e->angle_z,&e->yaw_error,&e->pitch_error,&e->roll_rate};
 for(unsigned h=0;h<9;++h)word(out,(u16)*halves[h]);
 word(out,e->level_pitch);word(out,e->level_roll);word(out,e->point_red);word(out,e->point_green);word(out,e->point_blue);
 word(out,e->point_color_pad);word(out,(u32)e->unknown_b8);
}
static u32 bird_seed;
#define NEXT() (bird_seed=bird_seed*1103515245u+12345u,bird_seed^(bird_seed>>15))
/* Coordinates within +-4096, +-2^20, or anywhere. */
#define SPREAD() (r=NEXT(),(r%3)==0?(s32)(NEXT()%8193)-4096:(r%3)==1?(s32)(NEXT()%2097153)-1048576:(s32)NEXT())
/* The synthetic circuit shared by the bird cases: 96 points, 64 faces, a
 * 16-section ring without branches, and eight entries with their records.
 * Returns the section-walk mode. */
static s32 bird_world(BirdEntry *entries,Circuit *circuit,TrackPoint *points,TrackFace *faces,Section *ring,BirdRecord *records)
{u32 r;
 memset(geometry,0,0x2100);
 for(unsigned p=0;p<96;++p){points[p].vx=SPREAD();points[p].vy=SPREAD();points[p].vz=SPREAD();}
 for(unsigned f=0;f<64;++f){
  for(unsigned k=0;k<4;++k)faces[f].point[k]=(s16)(NEXT()%96);
  faces[f].flags=(u8)NEXT();}
 for(unsigned s=0;s<16;++s){faces[2+3*s+2].flags|=1;
  ring[s].prev=GUEST(&ring[(s+15)%16]);ring[s].next=GUEST(&ring[(s+1)%16]);ring[s].face=(s16)(2+3*s);
  ring[s].flags=(u8)NEXT();ring[s].route=(s16)s;
  ring[s].branch=NULL; /* native circuits mark no branch with NULL */
 }
 for(unsigned a=0;a<3;++a)ring[0].pos[a]=SPREAD();
 for(unsigned s=1;s<16;++s)for(;;){s32 d[3];
  for(unsigned a=0;a<3;++a){
   if(NEXT()%4==0){s32 big=(s32)(0x20003+NEXT()%64);d[a]=NEXT()&1?big:-big;}
   else d[a]=(s32)(NEXT()%60001)-30000;}
  u32 dot=(u32)d[0]*(u32)d[0]+(u32)d[1]*(u32)d[1]+(u32)d[2]*(u32)d[2];
  if(dot==0||dot>INT32_MAX)continue;
  for(unsigned a=0;a<3;++a)ring[s].pos[a]=(s32)((u32)ring[s-1].pos[a]+(u32)d[a]);
  break;}
 circuit->point_count=96;circuit->face_count=64;circuit->section_count=16;
 circuit->points=GUEST(points);circuit->faces=GUEST(faces);circuit->sections=GUEST(ring);
 for(unsigned i=0;i<8;++i){BirdEntry *e=&entries[i];memset(e,(int)(0x5a^i),sizeof *e);
  e->section=GUEST(&ring[NEXT()%15]);e->face=GUEST(&faces[NEXT()%64]);e->state=GUEST(&records[i]);
  e->group_id=(s16)(NEXT()%3==0?-1:(s32)(NEXT()%8));
  e->retail_frame_callback=e->retail_regroup_callback=e->wing_frames=NULL;
  memset(&records[i],(int)(0xc3^i),sizeof records[i]);}
 return (s32)(NEXT()%3);
}
static unsigned bird_leaf_cases(FILE *out)
{
 memset(geometry,0,0x6000);
 BirdEntry *entries=(BirdEntry *)geometry;Circuit *circuit=(Circuit *)(geometry+0xa00);
 TrackPoint *points=(TrackPoint *)(geometry+0xb00);TrackFace *faces=(TrackFace *)(geometry+0x1000);
 Section *ring=(Section *)(geometry+0x1800);BirdRecord *records=(BirdRecord *)(geometry+0x2000);
 assert(8*sizeof *entries<=0xa00&&sizeof *circuit<=0x100&&96*sizeof *points<=0x500&&64*sizeof *faces<=0x800&&16*sizeof *ring<=0x800);
 bird_seed=0x13579bdfu;u32 state=0x2b5e9d01u;unsigned calls=0;
 ShipBirds birds={.entries=entries,.count=8,.circuit=circuit,.random=&state,.gte=&gte};
 for(unsigned scenario=0;scenario<512;++scenario){u32 r;
  s32 walk_mode=bird_world(entries,circuit,points,faces,ring,records);
  birds.walk_mode=walk_mode;
  /* Reset. */
  s32 index=(s32)(NEXT()%8);
  ship_bird_reset(&birds,index);
  bird_dump(out,&entries[index],ring,faces,records);word(out,state);
  /* Turn: velocity, angles, rates and the 0xb2/0xb3 gates. */
  BirdEntry *e=&entries[NEXT()%8];
  e->steering_x=SPREAD();e->steering_y=SPREAD();e->steering_z=SPREAD();
  e->angle_x=(s16)NEXT();e->angle_y=(s16)NEXT();e->angle_z=(s16)NEXT();e->yaw_error=(s16)NEXT();e->pitch_error=(s16)NEXT();
  e->roll_rate=(s16)NEXT();e->level_pitch=(u8)(NEXT()%4==0?NEXT():0);e->level_roll=(u8)(NEXT()%4==0?NEXT():0);
  /* Every eighth scenario: velocity straight ahead (ratan2 0), so the yaw
   * error is -angle_x at the wrap limits -0x801, -0x800, 0x800 and 0x801. */
  if(scenario%8==0){static const s16 limits[4]={0x801,0x800,-0x800,-0x801};
   e->steering_x=0;e->steering_z=(s32)(NEXT()%100000)+1;e->angle_x=limits[(scenario/8)%4];}
  ship_bird_turn(&birds,e);
  bird_dump(out,e,ring,faces,records);
  /* Grid placement for birds 0..7. */
  index=(s32)(NEXT()%8);VECTOR heading,across;
  heading.vx=SPREAD();heading.vy=SPREAD();heading.vz=SPREAD();heading.pad=(s32)NEXT();
  across.vx=SPREAD();across.vy=SPREAD();across.vz=SPREAD();across.pad=(s32)NEXT();
  ship_bird_grid_place(&birds,index,heading,across);
  bird_dump(out,&entries[index],ring,faces,records);
  /* Target pick: mode 2 half the time. */
  index=(s32)(NEXT()%8);entries[index].placement_mode=(u8)(NEXT()%2?2:NEXT()%5);
  ship_bird_choose_target(&birds,index);
  bird_dump(out,&entries[index],ring,faces,records);word(out,state);
  /* Drift: leaders and followers, kinds 0..2, then the leader's walk. */
  e=&entries[NEXT()%8];e->movement_kind=(u8)(NEXT()%3);e->flight_speed_scale=(s16)(NEXT()%2?NEXT():NEXT()%2048);
  e->x=SPREAD();e->y=SPREAD();e->z=SPREAD();
  for(unsigned i=0;i<8;++i){entries[i].heading_x=SPREAD();entries[i].heading_y=SPREAD();entries[i].heading_z=SPREAD();}
  if(NEXT()%2)e->group_id=-1;
  ship_bird_drift(&birds,e);
  bird_dump(out,e,ring,faces,records);
  /* Signal: ids -1..9, selectors 0..5 with high bits, every entry dumped. */
  s32 id=(s32)(NEXT()%11)-1,selector=(s32)(NEXT()%6);
  if(NEXT()%4==0)selector|=(s32)(NEXT()&~0xffu);
  s32 value=(s32)(NEXT()%3==0?NEXT():NEXT()%512);
  ship_bird_signal(&birds,id,selector,value);
  for(unsigned i=0;i<8;++i){bird_dump(out,&entries[i],ring,faces,records);
   word(out,BIRD_RECORD_WORD(records[i]));word(out,records[i].mode);word(out,(u8)records[i].untouched);word(out,(u16)records[i].seed);}
  word(out,state);calls+=6;
 }
 return calls;
}
/* The n-th draw (from 0) after state s, as 80104aa0 draws; only used to
 * choose states that reach the rare branches. */
static u32 bird_preview(u32 s,unsigned n)
{
 u32 d=0;
 for(unsigned k=0;k<=n;++k){s=(u32)((s32)s>>1)^(s<<3);d=s&0x7fff;}
 return d;
}
/* The first nonzero state from s whose draws meet every {index, mask, want}. */
static u32 bird_force(u32 s,unsigned count,const unsigned rule[][3])
{
 for(u32 tries=0;;++s){
  assert(++tries<1u<<24); /* the rules must be satisfiable */
  if(!s)continue;
  unsigned k=0;
  while(k<count&&(bird_preview(s,rule[k][0])&rule[k][1])==rule[k][2])++k;
  if(k==count)return s;}
}
static void bird_records_dump(FILE *out,const BirdRecord *records)
{
 for(unsigned i=0;i<8;++i){const BirdRecord *r=&records[i];
  word(out,r->mode);word(out,(u8)r->untouched);word(out,(u16)r->seed);word(out,(u16)r->a);word(out,(u16)r->b);word(out,(u16)r->c);}
}
static unsigned bird_motion_cases(FILE *out)
{
 memset(geometry,0,0x6000);
 BirdEntry *entries=(BirdEntry *)geometry;Circuit *circuit=(Circuit *)(geometry+0xa00);
 TrackPoint *points=(TrackPoint *)(geometry+0xb00);TrackFace *faces=(TrackFace *)(geometry+0x1000);
 Section *ring=(Section *)(geometry+0x1800);BirdRecord *records=(BirdRecord *)(geometry+0x2000);
 bird_seed=0x2468ace0u;u32 state=0x0badf00du;unsigned calls=0;
 gte_reset(&gte);Gte *live_gte=&gte;
 ShipBirds birds={.entries=entries,.count=8,.circuit=circuit,.random=&state,.gte=&gte};
 static const s16 counts[6]={1,0,2,-32768,32767,-1};
 for(unsigned scenario=0;scenario<512;++scenario){u32 r;
  s32 walk_mode=bird_world(entries,circuit,points,faces,ring,records);
  birds.walk_mode=walk_mode;
  for(unsigned i=0;i<8;++i){BirdEntry *e=&entries[i];BirdRecord *rec=&records[i];
   e->species=(u8)(NEXT()%3);e->placement_mode=(u8)(NEXT()%4);e->movement_kind=(u8)(NEXT()%3==0?NEXT()%3:0);
   e->bird_id=(u8)(NEXT()%10);
   s32 *blocks[]={&e->x,&e->velocity_x,&e->steering_x,&e->home_x,&e->landing_offset_x,&e->wander_offset_x,&e->heading_x,&e->target_x};
   for(unsigned b=0;b<8;++b)for(unsigned a=0;a<3;++a)blocks[b][a]=SPREAD();
   e->flight_speed_scale=(s16)(NEXT()%2?NEXT():NEXT()%2048);e->orbit_phase_or_timer=(s16)NEXT();e->wander_phase=(s16)NEXT();
   rec->mode=(u8)(NEXT()%7);rec->seed=(s16)(NEXT()%3==0?NEXT():NEXT()%40);
   rec->a=(s16)(NEXT()%4==0?NEXT():NEXT()%2?31:4);
   rec->b=(s16)(NEXT()%3==0?0:NEXT()%4==0?NEXT():1+NEXT()%8);
   rec->c=(s16)(NEXT()%4==0?(s32)NEXT():NEXT()%2?1:-1);}
  /* Mode step: landings at the 4 and 2 limits, countdown extremes, and on
   * even scenarios forced group, mode-1 and mode-4 draws. */
  BirdEntry *e=&entries[NEXT()%8];BirdRecord *rec=&records[e-entries];
  if(NEXT()%3==0){rec->mode=2;
   if(e->placement_mode==2){
    e->x=(s32)((u32)e->target_x+(u32)((s32)(NEXT()%9)-4));
    e->y=(s32)((u32)e->target_y+(u32)((s32)(NEXT()%9)-4));
    e->z=(s32)((u32)e->target_z+(u32)((s32)(NEXT()%9)-4));
   }else{const TrackFace *face=host(e->face);e->y=(s32)((u32)points[face->point[0]].vy+(u32)((s32)(NEXT()%7)-3));}}
  if(rec->mode==3||rec->mode==5)e->orbit_phase_or_timer=NEXT()%2?counts[NEXT()%6]:e->orbit_phase_or_timer;
  if(scenario%2==0){
   if(NEXT()%2){e->group_id=-1;rec->mode=0;}
   /* Each forced draw alternates with a near miss: the same low bits with
    * a higher bit set, which a narrower mask would also accept. */
   /* The next state's bit 0 is the last one's bit 1, so a phase of 3 and a
    * countdown near miss cannot share one state. */
   static const unsigned group[2][3]={{0,0x7f,4},{0,0x7f,0x44}},roam[2][3]={{0,0x3f,4},{0,0x3f,0x24}},
    settle[4][3]={{0,3,1},{1,0x1ff,0},{0,3,3},{1,0x1ff,0x100}};
   unsigned near=(scenario/2)%2;
   if(e->group_id==-1&&rec->mode==0)state=bird_force(state,1,group+near);
   else if(rec->mode==1)state=bird_force(state,1,roam+near);
   else if(rec->mode==4)switch((scenario/2)%4){
    case 0:state=bird_force(state,2,settle);break;
    case 1:state=bird_force(state,1,settle+2);break;
    case 2:state=bird_force(state,1,settle+1);break;
    default:state=bird_force(state,1,settle+3);break;}}
  ship_bird_mode_step(&birds,e,rec);
  for(unsigned i=0;i<8;++i)bird_dump(out,&entries[i],ring,faces,records);
  bird_records_dump(out,records);word(out,state);
  /* Steering: leaders and followers in every mode, the mode-4 height test
   * at the target, and on odd scenarios forced mode-1 and mode-4 draws. */
  e=&entries[NEXT()%8];rec=&records[e-entries];
  if(NEXT()%2)e->group_id=-1;
  if(NEXT()%4==0)e->y=(s32)((u32)e->target_y+(u32)((s32)(NEXT()%3)-1));
  if(scenario%2==1){
   static const unsigned wander[2][3]={{0,0xf,1},{0,0xf,9}},scatter[2][3]={{0,0x1f,4},{4,0x1f,4}},
    near_scatter[1][3]={{0,0x1f,0x14}};
   if(rec->mode==1)state=bird_force(state,1,wander+(scenario/2)%2);
   else if(rec->mode==4)switch((scenario/2)%4){
    case 1:e->placement_mode=1;state=bird_force(state,1,scatter);break;
    case 2:e->placement_mode=0;e->y=e->target_y;state=bird_force(state,1,scatter);break;
    case 3:e->placement_mode=1;e->y=e->target_y;state=bird_force(state,2,scatter);break;
    default:e->placement_mode=1;state=bird_force(state,1,near_scatter);break;}}
  ship_bird_steer(&birds,e,rec);
  bird_dump(out,e,ring,faces,records);word(out,state);
  for(unsigned i=0;i<32;++i){word(out,gte_read_data(live_gte,i));word(out,gte_read_ctrl(live_gte,i));}
  /* Frame callback, alternating the twins 800fc688 and 800fc7b0; every
   * fourth frame closes the wing exactly (seed b, step -1). */
  e=&entries[NEXT()%8];rec=&records[e-entries];
  if(scenario%4==3){rec->b=(s16)(1+NEXT()%8);rec->seed=rec->b;rec->c=-1;}
  ship_bird_frame(&birds,e);
  for(unsigned i=0;i<8;++i)bird_dump(out,&entries[i],ring,faces,records);
  bird_records_dump(out,records);word(out,state);
  for(unsigned i=0;i<32;++i){word(out,gte_read_data(live_gte,i));word(out,gte_read_ctrl(live_gte,i));}
  calls+=3;
 }
 return calls;
}
/* Bird setup leaves (800fab34/800fc048 models, 800f901c placement, the
 * 800fa9f4/800fbd78 re-entry twins). Natively the callback set is the draw
 * frames in 0xc8; the reference checks that 0xc0/0xc4 follow its 0xc8. */
static void bird_model_dump(FILE *out,const ObjectHeader *m,const TransformObject *root)
{
 assert(fwrite(m->list.name,6,1,out)==1);
 word(out,m->list.vertex_count);word(out,(u16)m->list.count);word(out,(u32)m->list.xz_radius);
 const VariableRecordTableEntry *table=host(m->list.table);const u8 *records=host(m->list.records);
 for(unsigned v=0;v<8;++v){word(out,(u16)table[v].component_0_or_depth);word(out,(u16)table[v].component_1_or_tpage);word(out,(u16)table[v].component_2_or_clut);}
 for(unsigned q=0;q<3;++q){const u8 *quad=records+12*q;
  word(out,quad[0]|(u32)quad[1]<<8);word(out,quad[4]|(u32)quad[5]<<8|(u32)quad[6]<<16|(u32)quad[7]<<24);
  word(out,quad[8]|(u32)quad[9]<<8|(u32)quad[10]<<16);}
 const TransformObject *t=host(m->transform);
 word(out,host(t->parent)==root);word(out,(u32)t->unknown_48);word(out,(u32)t->unknown_4c);word(out,m->next==NULL);
 const s16 *matrix=&t->local_m00;for(unsigned k=0;k<9;++k)word(out,(u16)matrix[k]);word(out,(u16)t->transform_dirty);
}
/* Allocations come from the temp arena's rear: dirty it, so fields left
 * unwritten read 0xa5 wherever each layout places them. */
static void bird_dirty(u32 size)
{
 void *dirty=ship_heap_alloc_rear(ship_temp_heap,size);assert(dirty);memset(dirty,0xa5,size);ship_heap_free(ship_temp_heap,(uintptr_t)dirty);
}
static unsigned bird_model_cases(FILE *out)
{
 unsigned calls=0;u32 state=0;bird_seed=0x5eed1234u;
 TransformObject *root=(TransformObject *)(geometry+0x2000);
 ShipBirdFrames *frames[2]={(ShipBirdFrames *)(geometry+0x3000),(ShipBirdFrames *)(geometry+0x3400)};
 Gte *live_gte=&gte;ShipBirds birds={.random=&state,.gte=&gte};
 for(unsigned scenario=0;scenario<16;++scenario){
  arenas();memset(geometry,0,0x6000);gte_reset(live_gte);
  bird_dirty(0x2000);
  for(unsigned f=0;f<2;++f)for(unsigned k=0;k<32;++k)for(unsigned h=0;h<4;++h){
   frames[f]->left[k].first[h]=(s16)(scenario*977+f*331+k*29+h*7);frames[f]->left[k].second[h]=(s16)~(scenario*613+k*41+h);
   frames[f]->right[k].first[h]=(s16)(scenario*53+f*17+k*1031+h*3);frames[f]->right[k].second[h]=(s16)-(s32)(k*97+h*13+f);}
  state=(u32)NEXT();
  for(unsigned k=0;k<4;++k){bool bbird=(scenario+k)%3==0;s32 index=(s32)((scenario+k)%3);
   ObjectHeader *m=bbird?ship_bird_bbird_model(&birds,ship_temp_heap,root,frames[1]):
    ship_bird_gull_model(&birds,ship_temp_heap,root,index,frames[0]);
   bird_model_dump(out,m,root);word(out,state);++calls;}
  for(unsigned f=0;f<2;++f)for(unsigned k=0;k<32;++k)for(unsigned h=0;h<4;++h){
   word(out,(u16)frames[f]->left[k].first[h]);word(out,(u16)frames[f]->left[k].second[h]);
   word(out,(u16)frames[f]->right[k].first[h]);word(out,(u16)frames[f]->right[k].second[h]);}
  for(unsigned i=0;i<32;++i){word(out,gte_read_data(live_gte,i));word(out,gte_read_ctrl(live_gte,i));}
 }
 return calls;
}
/* At the point LOD, beyond the depth cutoff, and beyond proximity with
 * three lifecycles: still flying, frozen, and deactivated by proximity. */
static void bird_scene_cases(void)
{
 arenas();
 Gte g;gte_reset(&g);
 TransformObject root={0};
 ShipBirdFrames frames;
 BirdRecord record={.seed=7,.model=ship_bird_model_build(&g,ship_temp_heap,&root,"SGull",
  (const u8 [2][3]){{40,50,60},{180,190,200}},20,120,&frames)};
 VariableRecordTableEntry body[8];memcpy(body,record.model->list.table,sizeof body);
 const struct {u32 distance,owners,points;} cases[]={
  {SCENE_DRAW_CLASSIC,0,1},{SCENE_DRAW_CLASSIC_FULL,7,0},
  {SCENE_DRAW_ORIGINAL,3,0},{SCENE_DRAW_ALL,7,0}};
 for(unsigned pass=0;pass<sizeof cases/sizeof *cases;++pass){
  BirdEntry flock[5];
  for(unsigned i=0;i<5;++i)flock[i]=(BirdEntry){.active=1,.bird_id=i,.group_id=-1,
   .near_depth=0x3000,.far_depth=0x6000,.depth_class=2,.update_offscreen=i==2||i==4,
   .deactivate_out_of_range=i==4,.z=i==0?0x3000:i==1?0x6000:0x11000,
   .state=(u8 *)&record,.wing_frames=&frames};
  ShipBirds birds={.entries=flock,.count=5,.gte=&g};
  ViewObject view={0};
  ship_bird_proximity(&birds,&view);
  gte_reset(&g);
  gte_reset(&gte);gte.rt[0][0]=gte.rt[1][1]=gte.rt[2][2]=4096;
  ShipHudPackets points={.display=&display};
  ship_hud_points_init(&points);
  ClearOTagR(display.ot[0],1074);
  ShipModelQueue queue={0};
  ship_scene_enable(cases[pass].distance);ship_scene_discard();
  ship_scene_camera(&(ShipSceneCamera){.aspect=256,.screen=256});
  if(ship_scene_classic){
   ship_scene_classic_runs(display.ot[0],SCENE_CLASSIC_EARLY);
   ship_scene_classic_mark(display.ot[0]);
  }
  ShipBirdSamples samples;
  ship_bird_observe(&birds,0,&view,&gte,&samples);
  ship_bird_emit(&birds,&samples,&points,&game,&queue);
  assert(points.point_count==1&&!queue.count&&gte_read_data(&gte,19)==0x6000);
  assert(gte_read_data(&g,19)==0);
  assert(flock[0].shown&&flock[0].depth_class==1&&!flock[1].shown&&!flock[1].depth_class);
  for(unsigned i=2;i<5;++i)assert(!flock[i].shown&&flock[i].active==(i!=4)&&flock[i].depth_class==2);
  assert(!memcmp(body,record.model->list.table,sizeof body));
  if(ship_scene_classic)ship_scene_classic_runs(display.ot[0],SCENE_CLASSIC_FINAL);
  ship_scene_view(&(DRAWENV){0},(u8[3]){0},false,false);
  u32 serial=ship_scene_close(&(DISPENV){0});
  SceneField field;const u8 *records;size_t bytes;bool skipped;char detail[256];
  assert(serial&&ship_scene_take(serial,0,&field,&records,&bytes,&skipped,detail,sizeof detail));
  unsigned owners=0,runs=0;
  for(size_t at=0;at<bytes;){
   const SceneHeader *head=(const void *)(records+at);
   assert(head->bytes&&head->bytes<=bytes-at);
   if(head->type==SCENE_INSTANCE||head->type==SCENE_CLASSIC_INSTANCE){
    const SceneInstance *pose=(const void *)head;
    unsigned i=pose->owner-SCENE_OWNER_BIRD;
    assert(i<3&&!(owners&(1u<<i))&&pose->translation[2]==flock[i].z);
    owners|=1u<<i;
   }
   if(head->type==SCENE_CLASSIC_RUN&&head->flags>>11==SCENE_CLASSIC_FINAL)++runs;
   at+=head->bytes;
  }
  assert(owners==cases[pass].owners&&runs==cases[pass].points);
  ship_scene_enable(0);
 }
}
/* The callback set: 0 none, 1 gulls, 2 bbirds. */
static u32 bird_species(const BirdEntry *e,const ShipBirdFrames *gulls,const ShipBirdFrames *bbirds)
{
 return e->wing_frames==gulls?1:e->wing_frames==bbirds?2:e->wing_frames?3:0;
}
static unsigned bird_place_cases(FILE *out)
{
 memset(geometry,0,0x6000);
 BirdEntry *entries=(BirdEntry *)geometry;Circuit *circuit=(Circuit *)(geometry+0xa00);
 TrackPoint *points=(TrackPoint *)(geometry+0xb00);TrackFace *faces=(TrackFace *)(geometry+0x1000);
 Section *ring=(Section *)(geometry+0x1800);BirdRecord *records=(BirdRecord *)(geometry+0x2000);
 ShipBirdFrames *gulls=(ShipBirdFrames *)(geometry+0x3000),*bbirds=(ShipBirdFrames *)(geometry+0x3400);
 bird_seed=0x0ddba11u;u32 state=0x600dcafeu;unsigned calls=0;
 gte_reset(&gte);Gte *live_gte=&gte;
 ShipBirds birds={.entries=entries,.count=8,.circuit=circuit,.random=&state,.gte=&gte};
 for(unsigned scenario=0;scenario<768;++scenario){
  s32 walk_mode=bird_world(entries,circuit,points,faces,ring,records);
  birds.walk_mode=walk_mode;
  for(unsigned i=0;i<8;++i){BirdEntry *e=&entries[i];u32 roll=NEXT()%8;
   e->placement_mode=(u8)(roll<4?0:roll<6?3:1+NEXT()%6);e->bird_id=(u8)(NEXT()%10);
   e->species=(u8)(NEXT()%2);e->active=e->update_offscreen=e->deactivate_out_of_range=e->movement_kind=(u8)NEXT();}
  if(scenario<512){
   /* Placement: byte 5 of 0, 3 or other, modes 0..5, leader or follower. */
   s32 index=(s32)(NEXT()%8),mode=(s32)(scenario%6),kind=(s32)(NEXT()&0xff);
   s32 leader=NEXT()%5<2?index:(s32)(NEXT()%8);unsigned species=1+scenario/6%2;
   Section *section=&ring[NEXT()%16];
   ship_bird_place(&birds,index,leader,mode,kind,section,species==1?gulls:bbirds);
   bird_dump(out,&entries[index],ring,faces,records);word(out,bird_species(&entries[index],gulls,bbirds));
  }else{
   /* Re-entry: the twins alternate over the event's mode and group. */
   BirdEntry *e=&entries[NEXT()%8];unsigned species=1+scenario%2;
   if(NEXT()%4)e->placement_mode=3;
   if(NEXT()%2)e->bird_id=(u8)(NEXT()%8);
   s32 viewed=(s32)(NEXT()%15);Section *walk=&ring[NEXT()%16];
   e->wing_frames=species==1?gulls:bbirds;(void)viewed;
   ship_bird_regroup(&birds,e,walk);
   for(unsigned i=0;i<8;++i){bird_dump(out,&entries[i],ring,faces,records);word(out,bird_species(&entries[i],gulls,bbirds));}
  }
  word(out,state);
  for(unsigned i=0;i<32;++i){word(out,gte_read_data(live_gte,i));word(out,gte_read_ctrl(live_gte,i));}
  ++calls;
 }
 return calls;
}
/* Bird setup (800f8464 init, 800f85e8 layout, 800fa6fc/800fb0d4 species
 * placement, 800f89b0 restart). Init runs over tracks and link modes, and
 * again before a restart of perturbed birds; the layout also runs directly
 * with any bbird count (route 195, odd groups, any colour mode) or gull
 * count, placed when every setup has a model. Each species route is at two
 * sections. Models and records are compared by slot. */
extern Section *DAT_801d75c8;
extern s32 DAT_801883a4,DAT_80188118,DAT_801883a8[16],DAT_80188224[17];
static ShipBirds setup_birds;
#define SETUP_COUNT setup_birds.count
#define SETUP_BBIRDS setup_birds.bbird_count
#define SETUP_GULLS setup_birds.gull_count
#define SETUP_ENTRIES setup_birds.entries
#define SETUP_BBIRD(i) setup_birds.bbird_models[i]
#define SETUP_GULL(i) setup_birds.gull_models[i]
static void bird_setup_dump(FILE *out,bool placed,const Section *ring,const TrackFace *faces,const TransformObject *root,
                             const BirdSetup *setups,ShipBirdFrames *const frames[2])
{
 s32 count=SETUP_COUNT,bbirds=SETUP_BBIRDS,gulls=SETUP_GULLS;
 word(out,(u32)count);word(out,(u32)bbirds);word(out,(u32)gulls);
 for(s32 i=0;i<count;++i){const BirdSetup *c=&setups[i];
  word(out,c->disabled);word(out,c->count);word(out,c->mode);word(out,(u32)((const Section *)host(c->section)-ring));word(out,c->selector);}
 for(s32 i=0;i<bbirds;++i)bird_model_dump(out,SETUP_BBIRD(i),root);
 for(s32 i=0;i<gulls;++i)bird_model_dump(out,SETUP_GULL(i),root);
 for(unsigned f=0;f<2;++f)for(unsigned k=0;k<32;++k)for(unsigned h=0;h<4;++h){
  word(out,(u16)frames[f]->left[k].first[h]);word(out,(u16)frames[f]->left[k].second[h]);
  word(out,(u16)frames[f]->right[k].first[h]);word(out,(u16)frames[f]->right[k].second[h]);}
 if(!placed)return;
 for(s32 i=0;i<count;++i){const BirdEntry *e=&SETUP_ENTRIES[i];const BirdRecord *r=host(e->state);
  bird_dump(out,e,ring,faces,r);word(out,bird_species(e,frames[0],frames[1]));
  const void *model=r->model;u32 slot=~0u;
  for(s32 m=0;m<bbirds;++m)if(model==SETUP_BBIRD(m))slot=0x100u+(u32)m;
  for(s32 m=0;m<gulls;++m)if(model==SETUP_GULL(m))slot=0x200u+(u32)m;
  word(out,slot);word(out,r->mode);word(out,(u8)r->untouched);word(out,(u16)r->seed);word(out,(u16)r->a);
  word(out,(u16)r->b);word(out,(u16)r->c);}
}
static unsigned bird_setup_cases(FILE *out)
{
 memset(geometry,0,0x6000);
 BirdEntry *scratch=(BirdEntry *)geometry;Circuit *circuit=(Circuit *)(geometry+0xa00);
 TrackPoint *points=(TrackPoint *)(geometry+0xb00);TrackFace *faces=(TrackFace *)(geometry+0x1000);
 Section *ring=(Section *)(geometry+0x1800);BirdRecord *records=(BirdRecord *)(geometry+0x2000);
 TransformObject *root=(TransformObject *)(geometry+0x2800);u8 *setup=geometry+0x2900;
 static const u8 tracks[8]={0,1,2,4,6,18,19,200},species_tracks[3]={1,4,18};
 static const s16 routes[4]={244,195,76,345};
 bird_seed=0x5e7c0de5u;u32 state=0x0b5e55edu;unsigned calls=0;
 Gte *live_gte=&gte;
 ShipBirdFrames *const frames[2]={&setup_birds.gull_frames,&setup_birds.bbird_frames};
 const BirdSetup *setups=setup_birds.setups;(void)setup;
 for(unsigned scenario=0;scenario<192;++scenario){
  arenas();gte_reset(live_gte);bird_dirty(0x8000);
  s32 walk_mode=bird_world(scratch,circuit,points,faces,ring,records);
  for(unsigned f=0;f<2;++f)for(unsigned k=0;k<32;++k)for(unsigned h=0;h<4;++h){
   frames[f]->left[k].first[h]=(s16)(scenario*977+f*331+k*29+h*7);frames[f]->left[k].second[h]=(s16)~(scenario*613+k*41+h);
   frames[f]->right[k].first[h]=(s16)(scenario*53+f*17+k*1031+h*3);frames[f]->right[k].second[h]=(s16)-(s32)(k*97+h*13+f);}
  /* Each route at one or two sections; half the walks start just after a
   * route's section, which with one copy leaves the start's prev its only hit. */
  u32 used=0,copies=1+NEXT()%2;unsigned last[4];
  for(unsigned r=0;r<4*copies;++r){unsigned at=NEXT()%16;while(used>>at&1)at=(at+1)%16;used|=1u<<at;
   ring[at].route=routes[r/copies];last[r/copies]=at;}
  unsigned first=NEXT()%16;if(NEXT()%2)first=(last[NEXT()%4]+1)%16;
  Section *start=&ring[first];s32 viewed=(s32)(NEXT()%15);Section *view=&ring[NEXT()%16];
  state=(u32)NEXT();
  unsigned kind=scenario%4;u8 track=kind==3?species_tracks[scenario/4%3]:tracks[scenario/4%8];
  s32 link=kind==0&&scenario/32%3==2?(s32)(1+NEXT()%3):0,count=0,mode=0;
  if(kind==1){count=(s32)(1+NEXT()%16);mode=NEXT()%2?16:(s32)(NEXT()%32);}
  if(kind==2)count=(s32)(1+NEXT()%17);
  bool placed=kind!=2||count>=16;
  (void)viewed;
  setup_birds.circuit=circuit;setup_birds.random=&state;setup_birds.gte=&gte;setup_birds.walk_mode=walk_mode;
  if(kind==0||kind==3)ship_bird_init(&setup_birds,ship_temp_heap,root,start,view,link,track);
  else{setup_birds.bbird_count=kind==1?count:0;setup_birds.gull_count=kind==2?count:0;
   setup_birds.entries=ship_heap_alloc_rear(ship_temp_heap,(u32)count*sizeof(BirdEntry));assert(setup_birds.entries);
   ship_bird_layout(&setup_birds,ship_temp_heap,root,start,view);
   if(kind==1)ship_bird_place_bbirds(&setup_birds,ship_temp_heap,mode);
   else if(placed)ship_bird_place_gulls(&setup_birds,ship_temp_heap);}
  bird_setup_dump(out,placed,ring,faces,root,setups,frames);word(out,state);++calls;
  if(kind==3){
   /* Restart perturbed birds; colours and setups stay. */
   for(s32 i=0;i<SETUP_COUNT;++i){BirdEntry *e=&SETUP_ENTRIES[i];BirdRecord *r=host(e->state);
    e->x=(s32)NEXT();e->placement_mode=(u8)(NEXT()%6);e->species=(u8)NEXT();e->point_red=(u8)NEXT();e->wander_phase=(s16)NEXT();
    e->section=GUEST(&ring[NEXT()%16]);r->seed=(s16)NEXT();r->mode=(u8)NEXT();r->a=(s16)NEXT();}
   link=NEXT()%4==0?(s32)(1+NEXT()%2):0;state=(u32)NEXT();
   ship_bird_restart(&setup_birds,link);
   bird_setup_dump(out,true,ring,faces,root,setups,frames);word(out,state);++calls;}
  for(unsigned i=0;i<32;++i){word(out,gte_read_data(live_gte,i));word(out,gte_read_ctrl(live_gte,i));}
 }
 return calls;
}
/* Bird update (800fc5bc over 800f9f08: the per-ship wakes, 800f9da0
 * proximity, c4 regroups, c0 frames, drift and damping) and, every fourth
 * scenario, the wake 800fa490 alone. Every bird has a callback set; wake
 * gates lean open, bird sections sit -6..5 from a wake section in 6..9 (so
 * both window ends are hit and missed, and drifts stay on sections 0..14),
 * and each view axis puts a bird at the +-0x8000 edges or anywhere. */
static unsigned bird_update_cases(FILE *out)
{
 memset(geometry,0,0x6000);
 BirdEntry *entries=(BirdEntry *)geometry;Circuit *circuit=(Circuit *)(geometry+0xa00);
 TrackPoint *points=(TrackPoint *)(geometry+0xb00);TrackFace *faces=(TrackFace *)(geometry+0x1000);
 Section *ring=(Section *)(geometry+0x1800);BirdRecord *records=(BirdRecord *)(geometry+0x2000);
 ShipBirdFrames *gulls=(ShipBirdFrames *)(geometry+0x3000),*bbirds=(ShipBirdFrames *)(geometry+0x3400);
 ViewObject *view=(ViewObject *)(geometry+0x3800);Racer *viewer=(Racer *)(geometry+0x3900);
 bird_seed=0x7ac0ffeeu;u32 state=0x51de5eedu;unsigned calls=0;
 gte_reset(&gte);Gte *live_gte=&gte;
 ShipBirds birds={.entries=entries,.circuit=circuit,.random=&state,.gte=&gte};
 static const s32 edges[8]={-0x8001,-0x8000,0x7fff,0x8000,-1,0,0x1234,-0x10001};
 for(unsigned scenario=0;scenario<512;++scenario){u32 r;
  s32 walk_mode=bird_world(entries,circuit,points,faces,ring,records);
  unsigned wake_at=6+NEXT()%4;bool direct=scenario%4==3;
  for(unsigned i=0;i<8;++i){BirdEntry *e=&entries[i];BirdRecord *rec=&records[i];
   e->species=(u8)(NEXT()%4==0?2+NEXT()%2:NEXT()%2);e->active=(u8)(NEXT()%3==0);
   e->shown=(u8)(NEXT()%4==0?0:1+NEXT()%2);e->update_offscreen=(u8)(NEXT()%3==0);
   e->placement_mode=(u8)(NEXT()%4==0?NEXT()%4:1);e->movement_kind=(u8)(NEXT()%3==0?NEXT()%3:0);
   e->deactivate_out_of_range=(u8)(NEXT()%3==0?2:NEXT()%2);e->bird_id=(u8)(NEXT()%10);if(NEXT()%4)e->group_id=-1;
   e->section=GUEST(&ring[wake_at+NEXT()%12-6]);
   s32 *blocks[]={&e->x,&e->velocity_x,&e->steering_x,&e->home_x,&e->landing_offset_x,&e->wander_offset_x,&e->heading_x,&e->target_x};
   for(unsigned b=0;b<8;++b)for(unsigned a=0;a<3;++a)blocks[b][a]=SPREAD();
   e->flight_speed_scale=(s16)(NEXT()%2?NEXT():NEXT()%2048);e->orbit_phase_or_timer=(s16)NEXT();e->wander_phase=(s16)NEXT();
   rec->mode=(u8)(NEXT()%7);rec->seed=(s16)(NEXT()%3==0?NEXT():NEXT()%40);
   rec->a=(s16)(NEXT()%4==0?NEXT():NEXT()%2?31:4);
   rec->b=(s16)(NEXT()%3==0?0:NEXT()%4==0?NEXT():1+NEXT()%8);
   rec->c=(s16)(NEXT()%4==0?(s32)NEXT():NEXT()%2?1:-1);
   unsigned species=1+NEXT()%2;
   e->wing_frames=species==1?gulls:bbirds;
  }
  const BirdEntry *near=&entries[NEXT()%8];
  view->x=NEXT()%4==0?SPREAD():(s32)((u32)edges[NEXT()%8]-(u32)near->x);
  view->y=NEXT()%4==0?SPREAD():(s32)((u32)edges[NEXT()%8]-(u32)near->y);
  view->z=NEXT()%4==0?SPREAD():(s32)((u32)edges[NEXT()%8]-(u32)near->z);
  for(unsigned i=0;i<15;++i){ships[i].section=GUEST(&ring[NEXT()%15]);ships[i].view_mask=(u8)NEXT();
   racers[i].control_type=(u8)(NEXT()%4==0?0:1+NEXT()%3);racers[i].local_view_slot=(u8)(NEXT()%3==0?1:NEXT()%3);}
  memset(viewer,0,sizeof *viewer);viewer->ship_index=(u8)(NEXT()%15);
  s32 viewed=(s32)(NEXT()%15),link=NEXT()%8==0?(s32)(1+NEXT()%2):0,count=NEXT()%16==0?0:8;
  s32 gull_count=NEXT()%5==0?0:(s32)(1+NEXT()%17),bbird_count=NEXT()%2?0:(s32)(1+NEXT()%16);
  Section *wake=&ring[wake_at];
  birds.walk_mode=walk_mode;birds.count=count;birds.gull_count=gull_count;birds.bbird_count=bbird_count;
  if(direct)ship_bird_wake(&birds,wake);
  else ship_bird_update(&birds,link,ships,racers,viewer->ship_index,view,ships[viewed].section);
  for(unsigned i=0;i<8;++i){bird_dump(out,&entries[i],ring,faces,records);word(out,bird_species(&entries[i],gulls,bbirds));}
  bird_records_dump(out,records);word(out,state);
  for(unsigned i=0;i<32;++i){word(out,gte_read_data(live_gte,i));word(out,gte_read_ctrl(live_gte,i));}
  ++calls;
 }
 return calls;
}
#undef SETUP_COUNT
#undef SETUP_BBIRDS
#undef SETUP_GULLS
#undef SETUP_ENTRIES
#undef SETUP_BBIRD
#undef SETUP_GULL
#undef NEXT
#undef SPREAD
#undef GUEST
/* Route markers (80126bf4/801268bc): the draw gate, the section word against
 * the visibility frame and both slot bits, the node parent, and the two
 * billboards' sizes, colours and wrapping midpoint interpolation. Presets
 * stay below the queue flush. */
static unsigned route_marker_cases(FILE *out,unsigned *billboards)
{
 memset(geometry,0,0x6000);
 TransformObject *transforms=(TransformObject *)(geometry+0x1200);Section *sections=(Section *)(geometry+0x3000);
 QuadRecord *quads=(QuadRecord *)(geometry+0x4000);
 u32 seed=0x2468ace1u;unsigned queued=0,inserted=0;
#define NEXT() (seed=seed*1103515245u+12345u,seed^(seed>>15))
 static ShipGameRenderer game;static ShipModelQueue queue;static RouteMarker markers[3];static ObjectHeader nodes[3];
 static ShipBillboards scene;
 for(unsigned i=0;i<3;++i)nodes[i].transform=&transforms[i];
 for(unsigned scenario=0;scenario<516;++scenario){
  /* 512..515: phase 2048 against midpoint gaps of +-(2^20 + 1), whose
   * products wrap, and section words differing only above bit 15. An exact
   * INT_MIN product is left out: the i386 reference gcc folds its negated
   * quotient (see docs/render-modes.md). */
  const bool forced=scenario>=512;
  static const s32 modes[4]={1,0,2,255},game_modes[6]={0,3,8,7,1,8};
  s32 mode=modes[scenario%4],count=(s32)((scenario>>2)%4),game_mode=game_modes[(scenario>>4)%6];
  u8 option=(scenario>>4)%6==4?0:(u8)(NEXT()%3);if((scenario>>4)%6==5)option=0;
  u32 frame=NEXT(),control=NEXT();s32 disabled=scenario%5==3?1:scenario%7==6?2:0;
  if(forced){count=3;game_mode=0;option=1;disabled=0;control=64;}
  u32 ignored=mode==1?2u:1u,slot=mode==1?1u:2u;
  for(unsigned i=0;i<3;++i){
   unsigned pick=(unsigned)NEXT()%7;u32 word=frame|slot;
   if(forced)pick=i==2?6:i;
   if(pick==6)word^=scenario&1?0x10000u:0x80000000u;else if(pick==1)word|=ignored;else if(pick==2)word=frame&~3u;else if(pick==3)word^=4;
   else if(pick==4)word=frame|3u;else if(pick==5)word=NEXT();
   memset(&sections[i],0,sizeof sections[i]);sections[i].visibility_stamp=word;
   memset(&markers[i],0,sizeof markers[i]);
   s32 range=(NEXT()&1)?2001:(s32)0x7fffffff;
   s32 *ends[2]={&markers[i].edge_midpoint.vx,&markers[i].next_midpoint.vx};
   for(unsigned e=0;e<2;++e){s32 *p=ends[e];
    p[0]=(s32)(NEXT()%(u32)range)-range/2;p[1]=(s32)(NEXT()%(u32)range)-range/2;p[2]=(s32)(NEXT()%(u32)range)-range/2;}
   if(forced){markers[i].edge_midpoint.vx=-524288+(s32)scenario;markers[i].next_midpoint.vx=markers[i].edge_midpoint.vx+0x100001;
    markers[i].next_midpoint.vy=(s32)scenario*3;markers[i].edge_midpoint.vy=markers[i].next_midpoint.vy+0x100001;}
   markers[i].edge_midpoint_pad=(s32)NEXT();markers[i].next_midpoint_pad=(s32)NEXT();
   markers[i].state=(s16)NEXT();markers[i].width=(s16)NEXT();
   memset(&transforms[i],0x33,sizeof transforms[i]);transforms[i].parent=NULL;
   markers[i].section=&sections[i];
  }
  s16 loaded=(s16)(NEXT()%8),billboard_count=(s16)(loaded+(s16)(NEXT()%(scenario%9==0?4u:64u)));
  if(scenario%9==0)billboard_count=(s16)(loaded+61+(s16)(NEXT()%3));
  memset(quads,0,128*sizeof *quads);
  for(unsigned k=0;k<128;++k)if(NEXT()%8==0)quads[k].flags=2;
  s32 preset=(s32)(NEXT()%58);
  game.frame=frame;queue.count=0;
  for(s32 j=0;j<preset;++j)ship_model_queue_push(NULL,&queue,&nodes[0],2,0,0);
  scene=(ShipBillboards){.records=quads,.capacity=128,.loaded=loaded,.count=billboard_count,.block_insertion=disabled==1};
  ShipRouteMarkerDraw draw={.billboards=&scene,.parent=&transforms[3],.control=(s32)control,.disabled=disabled,
   .route_option=option,.game_mode=game_mode};
  ship_route_markers_draw(&game,&queue,mode,count,markers,nodes,&draw);
  s32 after=queue.count;word(out,after);
  for(s32 j=preset;j<after;++j){word(out,(u32)(queue.nodes[j]-nodes));word(out,queue.modes[j]);}
  s16 billboard_after=scene.count;
  queued+=(unsigned)(after-preset);
  for(unsigned i=0;i<3;++i){
   TransformObject *parent=transforms[i].parent;
   word(out,parent==NULL?0u:parent==&transforms[3]?1u:2u);}
  word(out,(u16)billboard_after);
  for(s16 k=billboard_count;k<billboard_after;++k){const QuadRecord *q=&quads[k];
   if(!(q->flags&0x8000))continue;
   ++inserted;
   word(out,(u32)k);for(unsigned a=0;a<3;++a)word(out,(u32)q->pos[a]);
   word(out,q->unk0c);word(out,q->unk0e);word(out,q->flags);word(out,(u16)q->unk12);
   word(out,q->unk14);word(out,q->unk15);word(out,q->unk16);word(out,q->unk17);}
 }
#undef NEXT
 *billboards=inserted;return queued;
}

/* Controller-poll consumer: ring take/publish, clock/delay, pad decoding
 * and record normalization, with and without an enclosing critical
 * section. The image mirrors ShipControllerPoll's retail objects. Take
 * leaves through the BIOS ExitCriticalSection syscall, which the reference
 * BIOS HLE returns from without touching SR; the native contract is the
 * hardware's enable, asserted here, while its nesting word is compared. */
typedef struct {
 u8 current[2][40],history[16][2][40];
 s32 read_index,write_index,published,delay,counter,clock;
 s16 calibration[8][8],axes[2][8][4];
} ControllerImage;
static u32 controller_seed=0x2468ace1u;
static u32 controller_random(void){controller_seed^=controller_seed<<13;controller_seed^=controller_seed>>17;controller_seed^=controller_seed<<5;return controller_seed;}
static void controller_bytes(u8 *bytes,unsigned count){for(unsigned i=0;i<count;++i)bytes[i]=(u8)controller_random();}
static void controller_port(u8 record[40])
{
 static const u8 types[]={0x73,0x23,0x41,0x80,0x12};
 controller_bytes(record,40);
 record[0]=controller_random()%4?0:0xff;record[1]=types[controller_random()%5];
 for(unsigned slot=0;slot<4;++slot){
  u8 *sub=record+2+slot*8;
  sub[0]=controller_random()%4?0:0xff;sub[1]=types[controller_random()%4];
 }
}
static ShipControllerPoll controller;
static ShipFrame controller_frame;
static void controller_load(const ControllerImage *image)
{
 _Static_assert(sizeof controller.calibration==sizeof image->calibration,"calibration layout");
 memcpy(controller.current,image->current,sizeof image->current);memcpy(controller.history,image->history,sizeof image->history);
 controller.read_index=image->read_index;controller.write_index=image->write_index;controller.published=image->published;
 controller.delay=image->delay;controller.counter=image->counter;controller.clock=image->clock;
 memcpy(controller.calibration,image->calibration,sizeof image->calibration);memcpy(controller.axes,image->axes,sizeof image->axes);
}
static void controller_dump(FILE *out,ControllerImage *image,unsigned bios_exit)
{
 memcpy(image->current,controller.current,sizeof image->current);memcpy(image->history,controller.history,sizeof image->history);
 image->read_index=controller.read_index;image->write_index=controller.write_index;image->published=controller.published;
 image->delay=controller.delay;image->counter=controller.counter;image->clock=controller.clock;
 memcpy(image->calibration,controller.calibration,sizeof image->calibration);memcpy(image->axes,controller.axes,sizeof image->axes);
 assert(fwrite(image,sizeof *image,1,out)==1);
 word(out,controller_frame.nesting);
 if(bios_exit)assert(ship_psyz_interrupts_enabled());else word(out,ship_psyz_interrupts_enabled());
 controller_frame.nesting=0;if(!ship_psyz_interrupts_enabled())SwExitCriticalSection();
}
static u32 controller_pad(s32 pad)
{
 u8 *data=ship_controller_pad(&controller,pad);
 return data?(u32)(data-controller.current[0]):0xffffffffu;
}
static unsigned controller_cases(FILE *out)
{
 static const s16 defaults[8]={128,6,442,0,128,128,16,292};
 static const u16 codes[]={0x2300,0x4100,0x7300,0x23ff,0x41ff,0x73ff,0x1234,0x0073};
 ControllerImage image;memset(&image,0,sizeof image);
 for(unsigned pad=0;pad<8;++pad)memcpy(image.calibration[pad],defaults,sizeof defaults);
 for(unsigned port=0;port<2;++port)controller_port(image.current[port]);
 controller_load(&image);
 assert(ship_psyz_interrupts_enabled() && !controller_frame.nesting);
 unsigned operations=0;
 for(unsigned step=0;step<600;++step){
  unsigned kind=controller_random()%8;
  if(kind<=1){
   /* Decode a fresh or an already decoded record; settling needs repeats. */
   if(kind==0){
    for(unsigned port=0;port<2;++port)controller_port(image.current[port]);
    if(controller_random()%3==0)for(unsigned pad=0;pad<8;++pad){
     if(controller_random()%2)memcpy(image.calibration[pad],defaults,sizeof defaults);
     else for(unsigned i=0;i<8;++i)image.calibration[pad][i]=(s16)(controller_random()%4?controller_random()%600-100:controller_random());
    }
    controller_load(&image);
   }
   for(unsigned repeat=0;repeat<3;++repeat){
    static const s32 outside[]={-8,-4,-1,8,9,INT32_MIN,INT32_MAX};
    unsigned pick=controller_random()%15;
    word(out,controller_pad(pick<8?(s32)pick:outside[pick-8]));++operations;
   }
   controller_dump(out,&image,0);
   continue;
  }
  if(kind==2){
   u8 record[16],source[8];controller_bytes(record,16);controller_bytes(source,8);
   u16 code=codes[controller_random()%8];source[0]=(u8)code;source[1]=(u8)(code>>8);
   unsigned mode=controller_random()%3;
   const u8 *from=mode==0?NULL:mode==1?source:ship_controller_pad(&controller,(s32)(controller_random()%8));
   ship_controller_record(record,from);
   assert(fwrite(record,16,1,out)==1);++operations;
   controller_dump(out,&image,0);
   continue;
  }
  /* Ring and clock entries, sometimes inside an enclosing critical section. */
  if(controller_random()%4==0)controller_bytes(image.history[0][0],sizeof image.history);
  image.read_index=controller_random()%16;image.write_index=controller_random()%16;
  image.published=controller_random()%3?(s32)(controller_random()%16):image.read_index;
  image.delay=(s32)controller_random();image.counter=(s32)controller_random();image.clock=(s32)controller_random();
  controller_load(&image);
  unsigned nested=controller_random()%4==0;s32 argument=(s32)controller_random();
  if(nested)ship_frame_enter(&controller_frame);
  switch(kind){
  case 3:case 4:word(out,(u32)ship_controller_take(&controller,&controller_frame));break;
  case 5:ship_controller_publish(&controller,&controller_frame);break;
  case 6:word(out,(u32)ship_controller_clock(&controller,&controller_frame));break;
  default:ship_controller_delay(&controller,&controller_frame,argument);break;
  }
  ++operations;
  controller_dump(out,&image,kind==3 || kind==4);
 }
 /* Every raw byte through calibrations whose scaled results land exactly on
  * the +127/128 and -127/-128 clamps and the 255/256 button clamp. */
 static const s16 sweeps[3][8]={{128,6,442,0,128,128,16,292},{100,0,512,10,256,128,0,512},{90,-5,700,-3,300,140,-5,640}};
 for(unsigned sweep=0;sweep<3;++sweep)for(unsigned raw=0;raw<256;++raw){
  for(unsigned pad=0;pad<8;++pad)memcpy(image.calibration[pad],sweeps[sweep],sizeof sweeps[sweep]);
  const u8 stick[8]={0x00,0x73,0,0,(u8)raw,(u8)(raw^0x55),(u8)(255-raw),(u8)(raw/2)};
  const u8 twist[8]={0x00,0x23,0,0,(u8)raw,(u8)raw,(u8)(255-raw),(u8)(raw^0xaa)};
  memcpy(image.current[0],stick,8);memcpy(image.current[1],twist,8);
  controller_load(&image);
  word(out,controller_pad(0));word(out,controller_pad(4));operations+=2;
  controller_dump(out,&image,0);
 }
 /* Calibration writes: every pad index class, signed centres, dead/end
  * bytes across 128 and button ranges whose divisor is never zero. */
 static const u32 pads[]={0,3,4,7,8,9,0x80000000u,0xffffffffu};
 static const u8 edges[]={0,1,6,100,126,127,128,129,200,255};
 for(unsigned step=0;step<400;++step){
  u32 pad=pads[controller_random()%8];s8 center=(s8)controller_random();
  u8 dead=edges[controller_random()%10],end=edges[controller_random()%10];
  if((end<128?end:128)==(dead<128?dead:127))end=dead<128?(u8)(dead+1):(u8)200;
  u8 button_dead=(u8)controller_random(),button_end=(u8)controller_random();
  if(button_end+1==button_dead)++button_end;
  ship_controller_calibrate(&controller,pad,center,dead,end,button_dead,button_end);
  ++operations;controller_dump(out,&image,0);
 }
 return operations;
}

/* String/character/value/time text drawers over the 80105cdc glyph writer.
 * Each call records its result, the polygons emitted, their payloads and the
 * order the head bucket chains them in. */
enum{TEXT_POLYS=48};
static Glyph *text_fonts[4];
static POLY_FT4 *text_polys;
static ShipOrderingTag *text_heads,*text_tail;
static unsigned text_calls;
static const QuadTextureResource *text_table[32];
static ShipTextRenderer text_renderer;
static void text_link(ShipOrderingTag *tag,uintptr_t next,unsigned length){
 tag->tag=next;tag->len=length;
}
static unsigned text_index(const ShipOrderingTag *tag){
 uintptr_t next=tag->tag,base=(uintptr_t)text_polys,tail=(uintptr_t)text_tail;
 if(next==tail)return TEXT_POLYS;
 assert(next>=base&&(next-base)%sizeof(POLY_FT4)==0&&(next-base)/sizeof(POLY_FT4)<TEXT_POLYS);
 return (unsigned)((next-base)/sizeof(POLY_FT4));
}
static void text_reset(unsigned buffer){
 memset(text_polys,0xa5,TEXT_POLYS*sizeof *text_polys);
 for(unsigned i=0;i<2;++i)text_link(&text_heads[i],(uintptr_t)text_tail,1);
 text_renderer.next=text_polys;text_renderer.head=&text_heads[buffer];
 text_link(text_tail,0xffffff,0);
}
static void text_record(FILE *out,unsigned buffer,u32 result){
 unsigned emitted=(unsigned)(text_renderer.next-text_polys);
 assert(emitted<=TEXT_POLYS);word(out,result);word(out,emitted);
 unsigned seen=0;const ShipOrderingTag *at=&text_heads[buffer];
 for(unsigned index;(index=text_index(at))<TEXT_POLYS;at=(const ShipOrderingTag *)&text_polys[index]){
  assert(++seen<=emitted);assert(fputc(index,out)!=EOF);
 }
 assert(seen==emitted&&text_index(&text_heads[buffer^1])==TEXT_POLYS);
 for(unsigned i=0;i<emitted;++i)assert(fwrite(&text_polys[i].r0,36,1,out)==1);
 ++text_calls;
}
static uintptr_t text_string(const char *text){
 return (uintptr_t)text;
}
#define CORNER_SLOTS 0x8008c000u
#define CORNER_TEXTURES 0x8008d000u
static unsigned corner_cases(FILE *out)
{
 static const u32 entries[]={0x8011024c,0x801102b8,0x80110324,0x80110390};
 unsigned operations=0;controller_seed=0x5eed1234u;
 for(unsigned e=0;e<4;++e)for(unsigned n=0;n<64;++n){
  s16 values[8];
  for(unsigned i=0;i<8;++i)values[i]=n<4?(s16)(n==0?i+1:n==1?-1-(s16)i:n==2?INT16_MIN+(s16)i:INT16_MAX-(s16)i):(s16)controller_random();
  ShipHudCorners corners;memcpy(corners,values,sizeof corners);
  void (*const helpers[])(ShipHudCorners)={ship_hud_corners_mirror,ship_hud_corners_flip,ship_hud_corners_rotate,ship_hud_corners_rotate_back};
  helpers[e](corners);memcpy(values,corners,sizeof values);
  for(unsigned i=0;i<8;++i)word(out,(u32)(s32)values[i]);
  ++operations;
 }
 for(unsigned k=0;k<5;++k){
  u8 bytes[16];
  for(unsigned i=0;i<16;++i)bytes[i]=(u8)(k*37+i*11+(i&1?0x80:0));
  QuadTextureResource texture;memset(&texture,0x5a,sizeof texture);memcpy(texture.u_top_left,bytes,16);
  ShipHudCorners corners;ship_hud_corners_load(&texture,corners);
  for(unsigned i=0;i<8;++i)word(out,(u32)(s32)corners[i/2][i%2]);
  ++operations;
 }
 return operations;
}
static unsigned text_cases(FILE *out)
{
 Glyph (*storage)[64]=malloc(4*sizeof *storage);text_polys=malloc(TEXT_POLYS*sizeof *text_polys);
 text_heads=malloc(2*sizeof *text_heads);text_tail=malloc(sizeof *text_tail);
 assert(storage&&text_polys&&text_heads&&text_tail);
 for(unsigned i=0;i<4;++i)text_fonts[i]=storage[i];
 for(unsigned i=0;i<32;++i)text_table[i]=&texture_records[i];
 text_renderer=(ShipTextRenderer){.fonts={text_fonts[0],text_fonts[1],text_fonts[2],text_fonts[3]},.textures=text_table,.texture_base=4};
 for(unsigned font=0;font<4;++font)for(unsigned code=0;code<64;++code)
  text_fonts[font][code]=(Glyph){.u=(s16)(code*17-100+font*31),.v=(s16)(code*13+font*83),.width=(s16)((code*7+font*3)%263-2)};
 for(unsigned i=0;i<32;++i){QuadTextureResource *texture=&texture_records[i];memset(texture,0,sizeof *texture);
  texture->header.component_2_or_clut=(s16)(0x8000+i*129);texture->palette_x=i*33;texture->palette_y=i*67;
  texture->pixel_x=(s16)(i*71-100);texture->pixel_y=(s16)(i*131-200);
 }
 static const char *const strings[]={"","AZ az09 :./+-%[]_=?","Q\x01!\"#$&'()*,<>@\\^`{|}~\x7f\x80","9\x1f RACE 1/3  LAP-2",
  "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"};
 static const s32 modes[]={-2,0,3,5,6,9,11,12,13,14,17,19};
 static const s32 links[][2]={{0,0},{2,0},{2,1},{1,1}};
 static const s32 positions[][2]={{0,0},{32767,-5},{-32769,100}};
 for(unsigned s=0;s<5;++s)for(unsigned m=0;m<12;++m)for(unsigned l=0;l<4;++l){
  uintptr_t text=text_string(strings[s]);
  for(unsigned p=0;p<3;++p){unsigned buffer=(s+m+l+p)&1;text_reset(buffer);
   u32 result=(u32)ship_text_string(&text_renderer,(const u8 *)text,positions[p][0],positions[p][1],modes[m],links[l][0],links[l][1]);
   text_record(out,buffer,result);
  }
  word(out,(u32)ship_text_string_width(&text_renderer,(const u8 *)text,modes[m],links[l][0],links[l][1]));
  ++text_calls;
 }
 static const s32 short_modes[]={0,6,12,14,19};
 for(unsigned c=0;c<=0x80;++c)for(unsigned m=0;m<5;++m)for(unsigned p=0;p<2;++p){unsigned buffer=(c+m)&1;text_reset(buffer);
  u32 result=(u32)ship_text_character(&text_renderer,(u8)c,positions[p+1][0],positions[p+1][1],short_modes[m]);
  text_record(out,buffer,result);
 }
 static const s32 values[]={0,7,-7,12345,-12345,99999,-99999,10000,-10,54321,-1};
 static const s32 widths[]={-1,0,1,2,5,8,12};
 static const s32 value_modes[]={0,5,6,19};
 for(unsigned v=0;v<11;++v)for(unsigned w=0;w<7;++w)for(unsigned m=0;m<4;++m)for(unsigned link=0;link<=2;link+=2){
  unsigned buffer=(v+w+m)&1;text_reset(buffer);
  u32 result=(u32)ship_text_signed(&text_renderer,values[v],-40,9,value_modes[m],widths[w],(s32)link);
  text_record(out,buffer,result);
 }
 static const s32 times[]={-1,INT32_MIN,0,5,99,599,6000,59999,60000,359999,999999,INT32_MAX};
 static const s32 time_modes[]={0,5,6,13};
 static const s32 fractions[]={-1,0,5,6,12};
 for(unsigned t=0;t<12;++t)for(unsigned m=0;m<4;++m)for(unsigned f=0;f<5;++f)for(unsigned link=0;link<=2;link+=2){
  unsigned buffer=(t+m+f)&1;text_reset(buffer);
  u32 result=(u32)ship_text_race_time(&text_renderer,times[t],100,-3,time_modes[m],fractions[f],(s32)link);
  text_record(out,buffer,result);
 }
 free(storage);free(text_polys);free(text_heads);free(text_tail);
 return text_calls;
}

/* 8010f3cc over the 8010eac4 extended glyph writer. Glyph tables keep their
 * retail spacing inside one block, so codes past a table read its neighbour
 * identically in both builds. Runs after text_cases (texture table, guest
 * heads and tail). */
enum{EXT_POLYS=64,EXT_FONT_BASE=0x801cda88,EXT_FONT_GLYPHS=708};
static unsigned extended_index(const ShipOrderingTag *tag,const POLY_FT4 *polys,uintptr_t pool){
 (void)pool;uintptr_t next=tag->tag,base=(uintptr_t)polys,tail=(uintptr_t)text_tail;
 if(next==tail)return EXT_POLYS;
 assert(next>=base&&(next-base)%sizeof(POLY_FT4)==0&&(next-base)/sizeof(POLY_FT4)<EXT_POLYS);
 return (unsigned)((next-base)/sizeof(POLY_FT4));
}
/* Fresh pool packets and empty heads for one extended call. */
static void extended_reset(POLY_FT4 *polys){
 memset(polys,0xa5,EXT_POLYS*sizeof *polys);
 for(unsigned i=0;i<EXT_POLYS;++i){text_link((ShipOrderingTag *)&polys[i],0xffffff,9);polys[i].code=0x2c|(i&1);
  polys[i].r0=(u8)(0x90+i);polys[i].g0=(u8)(0x40+i);polys[i].b0=(u8)(0x10+i);}
 for(unsigned i=0;i<2;++i)text_link(&text_heads[i],(uintptr_t)text_tail,1);
 text_link(text_tail,0xffffff,0);
}
/* Result, packet count, link order through BUFFER's head, then payloads. */
static void extended_record(FILE *out,u32 result,unsigned emitted,const POLY_FT4 *polys,uintptr_t pool,unsigned buffer){
 assert(emitted<=EXT_POLYS);word(out,result);word(out,emitted);
 unsigned seen=0;const ShipOrderingTag *at=&text_heads[buffer];
 for(unsigned index;(index=extended_index(at,polys,pool))<EXT_POLYS;at=(const ShipOrderingTag *)&polys[index]){
  assert(++seen<=emitted);assert(fputc(index,out)!=EOF);
 }
 assert(seen==emitted&&extended_index(&text_heads[buffer^1],polys,pool)==EXT_POLYS);
 for(unsigned i=0;i<emitted;++i)assert(fwrite(&polys[i].r0,36,1,out)==1);
}
static unsigned extended_string_cases(FILE *out)
{
 static const u32 font_addresses[6]={0x801ce518,0x801ce698,0x801cdce0,0x801cda88,0x801cdf38,0x801ce218};
 Glyph *block=malloc(EXT_FONT_GLYPHS*sizeof *block);POLY_FT4 *polys=malloc(EXT_POLYS*sizeof *polys);
 text_heads=malloc(2*sizeof *text_heads);text_tail=malloc(sizeof *text_tail);assert(block&&polys&&text_heads&&text_tail);
 /* Retail tables are not 6-byte multiples apart: place them by byte offset. */
 const Glyph *fonts[6];for(unsigned i=0;i<6;++i)fonts[i]=(const Glyph *)((const u8 *)block+(font_addresses[i]-EXT_FONT_BASE));
 ShipExtendedTextRenderer extended={.base={.fonts={fonts[0],fonts[1],fonts[2],fonts[3]},.textures=text_table,.texture_base=4},
  .font8_side=fonts[4],.font8_special=fonts[5],.font18_textures={0,1,2,3},.font8_textures={5,6,7,8,9,10},
  .side8_textures={11,12},.side9_textures={13,14},.font16_textures={15,16,17,18}};
 const uintptr_t pool=0;
 for(unsigned i=0;i<EXT_FONT_GLYPHS;++i)
  block[i]=(Glyph){.u=(s16)(i*17-100),.v=(s16)(i*13+7),.width=(s16)((i*7)%263-2)};
 static const char *const strings[]={"","!AZ az09 :/-[]^?;.+%_=","\x04\x05\x06\x07 Ab Zz @'",
  "\xe0\xe1\xe2\xe4\xe8\xe9\xea\xeb\xec\xed\xee\xef\xf2\xf3\xf4\xf5\xf9\xfa\xfb\xfc\xe7\xf1\xc0\xc1\xc4\xc8\xc9\xcc\xcd\xd2\xd3\xd6\xd9\xda\xdc\xc7\xd1\xdf\xb0\xa1\xbf",
  "\x80\xff\xc3 LAP 1/3  RACE-2","  A b  \x03","Q.\x05.z_."};
 static const struct{s32 font,colors[9];unsigned count;}styles[]={
  {8,{0,1,5,6,7,8,9,0x200,0x201},9},{9,{6,7,8,9},4},{16,{0,10,11,12,13,-2,0x300,0x301,0x302},9},{18,{0,1,2,3,4},5}};
 static const s32 positions[][2]={{28,190},{-32769,32767},{INT32_MAX-5,-4}};
 static const s32 shades[]={128,51,-1,256};
 unsigned calls=0;
 for(unsigned s=0;s<7;++s)for(unsigned f=0;f<4;++f)for(unsigned c=0;c<styles[f].count;++c)for(unsigned p=0;p<3;++p){
  if(styles[f].font==9&&s==3)continue; /* Font 9 cannot draw accents. */
  unsigned buffer=(s+c+p)&1;s32 color=styles[f].colors[c],shade=shades[(s+f+c+p)%4];
  extended_reset(polys);
  extended.base.next=polys;extended.base.head=&text_heads[buffer];
  u32 result=(u32)ship_text_extended_string(&extended,(const u8 *)strings[s],positions[p][0],positions[p][1],styles[f].font,color,shade);
  unsigned emitted=(unsigned)(extended.base.next-polys);
  extended_record(out,result,emitted,polys,pool,buffer);
  ++calls;
 }
 /* 8010fe24: integers, zero padding and signs over every font family. */
 static const struct{s32 font,mode;}digit_styles[]={{8,0},{8,7},{8,9},{9,8},{16,11},{18,1},{3,0},{8,0x201},{16,0x302}};
 static const s32 integers[]={0,7,-7,99999,-99999,12345,-10,54321,100,-1};
 static const s32 digit_widths[]={-1,0,1,2,5,8,12};
 for(unsigned v=0;v<10;++v)for(unsigned w=0;w<7;++w)for(unsigned f=0;f<9;++f){
  unsigned buffer=(v+w+f)&1;s32 color=shades[(v+f)%4];extended_reset(polys);
  extended.base.next=polys;extended.base.head=&text_heads[buffer];
  ship_text_extended_integer(&extended,integers[v],-40+(s32)w,9,digit_styles[f].font,digit_widths[w],color,digit_styles[f].mode);
  unsigned emitted=(unsigned)(extended.base.next-polys);
  extended_record(out,0,emitted,polys,pool,buffer);++calls;
 }
 /* 8010f988: font/fraction pairs with a mode valid for both, every flag
  * combination and minute/second/fraction boundaries. */
 static const struct{s32 font,fraction,mode;}time_styles[]={
  {8,8,7},{8,0,1},{18,8,2},{16,16,11},{8,18,0},{9,9,8},{18,18,4},{16,8,5},{0,0,0},{8,8,0x201},{16,16,0x302}};
 static const s32 clock_times[]={-1,INT32_MIN,0,5,99,5999,6000,59999,60000,99999,359999,999999,INT32_MAX};
 static const u8 time_flags[]={0,1,2,3,0xfc};
 for(unsigned v=0;v<13;++v)for(unsigned g=0;g<5;++g)for(unsigned f=0;f<11;++f){
  unsigned buffer=(v+g+f)&1;s32 color=shades[(v+g)%4],x=(v&1)?INT32_MAX-30:7;extended_reset(polys);
  extended.base.next=polys;extended.base.head=&text_heads[buffer];
  u32 result=(u32)ship_text_extended_time(&extended,clock_times[v],x,-5,time_styles[f].font,time_styles[f].fraction,time_flags[g],color,time_styles[f].mode);
  unsigned emitted=(unsigned)(extended.base.next-polys);
  extended_record(out,result,emitted,polys,pool,buffer);++calls;
 }
 /* 8010ffa0: every shipped button, both ends of the width span and the four
  * side colors. */
 u8 widths[200];asset_bytes(0x80173de8,widths,sizeof widths);
 static const s32 buttons[]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,-68,23};
 static const char *const labels[]={"","OK","\x05 Ab-c"};
 for(unsigned b=0;b<18;++b)for(unsigned c=6;c<=9;++c)for(unsigned s=0;s<3;++s){
  unsigned buffer=(b+c+s)&1;s32 shade=shades[(b+s)%4],x=(s==2)?INT32_MIN+3:111;extended_reset(polys);
  extended.base.next=polys;extended.base.head=&text_heads[buffer];
  u32 result=(u32)ship_text_extended_button(&extended,widths,(const u8 *)labels[s],x,222,buttons[b],(s32)c,shade);
  unsigned emitted=(unsigned)(extended.base.next-polys);
  extended_record(out,result,emitted,polys,pool,buffer);++calls;
 }
 free(block);free(polys);free(text_heads);free(text_tail);
 return calls;
}
/* 8012714c and 80126e94 over both text writers: one head chain mixes the
 * 80105cdc pool (indices below RESULT_TEXT) and the 8010eac4 pool. Runs
 * after extended_string_cases (selectors, texture table, guest heads). */
enum{RESULT_TEXT=256,RESULT_EXT=512};
#define RESULT_TEXT_POOL 0x80096000u
#define RESULT_STRINGS 0x8008e000u
static unsigned result_index(const ShipOrderingTag *tag,const POLY_FT4 *text,const POLY_FT4 *ext){
 uintptr_t next=tag->tag,tb=(uintptr_t)text,eb=(uintptr_t)ext,tail=(uintptr_t)text_tail;
 if(next==tail)return RESULT_TEXT+RESULT_EXT;
 if(next>=tb&&next<tb+RESULT_TEXT*sizeof(POLY_FT4)){assert((next-tb)%sizeof(POLY_FT4)==0);return (unsigned)((next-tb)/sizeof(POLY_FT4));}
 assert(next>=eb&&(next-eb)%sizeof(POLY_FT4)==0&&(next-eb)/sizeof(POLY_FT4)<RESULT_EXT);
 return RESULT_TEXT+(unsigned)((next-eb)/sizeof(POLY_FT4));
}
static unsigned result_cases(FILE *out)
{
 static const u32 font_addresses[6]={0x801ce518,0x801ce698,0x801cdce0,0x801cda88,0x801cdf38,0x801ce218};
 Glyph *block=malloc(EXT_FONT_GLYPHS*sizeof *block);
 POLY_FT4 *tpolys=malloc(RESULT_TEXT*sizeof *tpolys),*epolys=malloc(RESULT_EXT*sizeof *epolys);
 text_heads=malloc(2*sizeof *text_heads);text_tail=malloc(sizeof *text_tail);assert(block&&tpolys&&epolys&&text_heads&&text_tail);
 const Glyph *fonts[6];for(unsigned i=0;i<6;++i)fonts[i]=(const Glyph *)((const u8 *)block+(font_addresses[i]-EXT_FONT_BASE));
 ShipTextRenderer text={.fonts={fonts[0],fonts[1],fonts[2],fonts[3]},.textures=text_table,.texture_base=4};
 ShipExtendedTextRenderer extended={.base={.fonts={fonts[0],fonts[1],fonts[2],fonts[3]},.textures=text_table,.texture_base=4},
  .font8_side=fonts[4],.font8_special=fonts[5],.font18_textures={0,1,2,3},.font8_textures={5,6,7,8,9,10},
  .side8_textures={11,12},.side9_textures={13,14},.font16_textures={15,16,17,18}};
 const u8 *messages[205]={0};
 for(unsigned i=0;i<EXT_FONT_GLYPHS;++i)
  block[i]=(Glyph){.u=(s16)(i*29-300),.v=(s16)(i*11+5),.width=(s16)((i*5)%97+1)};
 static const struct{unsigned id;const char *text;}message_text[]={
  {3,"OUT"},{4,"WRECK"},{6,"LAP"},{9,"POS"},{11,"TM"},{201,"GO"},{202,"DEAD"},{203,"ELIM"},{204,"FIN"}};
 for(unsigned i=0;i<9;++i){
  messages[message_text[i].id]=(const u8 *)message_text[i].text;
 }
 memset(setup,0,sizeof *setup);memcpy(setup->local_p1_name,"P1 Ab-9",8);memcpy(setup->local_p2_name,"cpu.z:",7);
 static const s32 layouts[2][13]={{28,78,128,320,30,48,66,84,102,120,138,156,174},
  {-5,0,0,INT32_MAX-3,INT32_MAX-2,-7,100,0x7fff,3,5,-32768,9,11}};
 static const s32 lap_times[]={0,-1,4321,59999,INT32_MAX,123456,6000,-6000};
 static const s32 shades[]={128,51,-1,256};
 static const s32 links[][2]={{0,0},{1,0},{2,1},{2,0}};
 static const u8 lap_slots[]={0,5,0xfd,0x7f};
 unsigned calls=0;controller_seed=0x7e5017u;
 for(unsigned n=0;n<396;++n){
  /* 288 single-player summaries (state x player x laps x layout x variant),
   * then 108 column lists (link/population x player x layout). */
  const bool column=n>=288;unsigned k=column?n-288:n;
  s32 state=0,player,link=0,font_override=0,viewed;u8 laps=0;const s32 *layout;
  if(!column){state=(s32)(k%6);player=(s32)(k/6%3)*7;laps=(u8)(k/18%4==3?5:k/18%4);layout=layouts[k/72%2];
   viewed=(player+(s32)(k/144))%15;}
  else{unsigned l=k%4;link=links[l][0];font_override=links[l][1];player=(s32)(k/12%3)*7;layout=layouts[k/36%2];
   viewed=(player+3)%15;laps=(u8)(k%6);}
  s32 shade=shades[n%4],clock=(s32)(n*29%128);
  for(unsigned i=0;i<15;++i){Racer *r=&racers[i];u32 bits=controller_random();
   r->control_type=(u8)(bits%5==0);r->participant_enabled=(u8)(bits/5%7==0?2:bits/5%7==1?0:1);
   r->held_pad_kind=(u16)(bits>>8&3?0x100>>(bits>>10&8):0);r->destroyed=(u8)(bits>>12)%7;r->place=(u8)(bits>>16);
   for(unsigned j=0;j<8;++j)r->lap_best_marks[j]=(u8)((bits>>(20+j)&1)*(j+1));
   Ship *s=&ships[i];s->race_time=lap_times[(i+n)%8]+(s32)(bits>>24);s->lap_number=(s8)((bits>>4)%5==0?0:(s8)(bits>>3));
   for(unsigned j=0;j<5;++j)s->lap_times[j]=lap_times[(i+j+n/3)%8]+(s32)(j*977);}
  racers[player].destroyed=(u8)(column?racers[player].destroyed:state);
  racers[viewed].held_pad_kind=(u16)(column&&link==0?0:1+(n&1)*0x7fff);
  if(column&&k%12>=8)for(unsigned i=0;i<15;++i){racers[i].control_type=0;racers[i].participant_enabled=1;racers[i].held_pad_kind=1;}
  ((u8 *)block)[0x801ce98c+(s8)lap_slots[n%4]-EXT_FONT_BASE]=laps;setup->speed_class=lap_slots[n%4];
  unsigned buffer=n&1;
  memset(tpolys,0xa5,RESULT_TEXT*sizeof *tpolys);memset(epolys,0xa5,RESULT_EXT*sizeof *epolys);
  for(unsigned i=0;i<RESULT_EXT;++i){text_link((ShipOrderingTag *)&epolys[i],0xffffff,9);epolys[i].code=0x2c|(i&1);
   epolys[i].r0=(u8)(0x90+i);epolys[i].g0=(u8)(0x40+i);epolys[i].b0=(u8)(0x10+i);}
  for(unsigned i=0;i<2;++i)text_link(&text_heads[i],(uintptr_t)text_tail,1);
  text_link(text_tail,0xffffff,0);
  text.next=tpolys;text.head=&text_heads[buffer];extended.base.next=epolys;extended.base.head=&text_heads[buffer];
  const ShipRaceResult ctx={.menu={.text=&text,.messages=messages,.columns=layout,.rows=layout+4,.link_mode=link,.font_override=font_override},
   .extended=&extended,.best_mark=(const u8 *)"P",.cursor=(const u8 *)"_",.shade=shade,.clock=clock};
  ship_race_result(&ctx,setup,ships,racers,&racers[viewed],player,laps);
  unsigned text_emitted=(unsigned)(text.next-tpolys),ext_emitted=(unsigned)(extended.base.next-epolys);
  assert(text_emitted<=RESULT_TEXT&&ext_emitted<=RESULT_EXT);word(out,text_emitted);word(out,ext_emitted);
  unsigned seen=0;const ShipOrderingTag *at=&text_heads[buffer];
  for(unsigned index;(index=result_index(at,tpolys,epolys))<RESULT_TEXT+RESULT_EXT;
      at=(const ShipOrderingTag *)(index<RESULT_TEXT?&tpolys[index]:&epolys[index-RESULT_TEXT])){
   assert(++seen<=text_emitted+ext_emitted);u16 entry=(u16)index;assert(fwrite(&entry,2,1,out)==1);
  }
  assert(seen==text_emitted+ext_emitted&&result_index(&text_heads[buffer^1],tpolys,epolys)==RESULT_TEXT+RESULT_EXT);
  for(unsigned i=0;i<text_emitted;++i)assert(fwrite(&tpolys[i].r0,36,1,out)==1);
  for(unsigned i=0;i<ext_emitted;++i)assert(fwrite(&epolys[i].r0,36,1,out)==1);
  ++calls;
 }
 free(block);free(tpolys);free(epolys);free(text_heads);free(text_tail);
 return calls;
}
/* 800fdd48/800fdf74/800fe758 against ship_standings_sort over their score
 * bytes: active masks, ties (BIOS strcmp order, duplicate names), claimed
 * 0xfe scores and stale table slots. */
static unsigned standings_cases(FILE *out)
{
 static const u32 entries[3]={0x800fdd48,0x800fdf74,0x800fe758};
 char shipped[15][9];
 asset_bytes(0x80173424,(u8 *)shipped,sizeof shipped);
 static const char custom[15][9]={"BEN","ben","BEN","\xe9tienne","","A","AB","A\xff","G MCKILL","G MCKILL","zz","Z","\x01","BEN ","PAULO"};
 unsigned calls=0;controller_seed=0x51a4d1u;
 for(unsigned e=0;e<3;++e)for(unsigned n=0;n<120;++n){
  u8 scores[0x24+30];Standing table[15];s32 saved[15];char names[15][9];
  memcpy(names,n%3?custom:shipped,sizeof names);
  if(n%7==6)for(unsigned i=0;i<15;++i)strcpy(names[i],shipped[(i*4)%15]);
  for(unsigned i=0;i<sizeof scores;++i){u32 bits=controller_random();
   scores[i]=(u8)(n%4==0?bits%4:n%4==1?bits%3*0x7f:n%4==2?(bits%5==0?0xfe:bits%9):bits>>8);}
  memset(table,0x58+(int)(n&7),sizeof table);for(unsigned i=0;i<15;++i)saved[i]=(s32)(0xa5a50000u+i);
  u32 mask=n%10==0?0x7fffu:n%10==1?0:n%10==2?1u<<(n/10%15):controller_random()&0x7fff;
  for(unsigned i=0;i<15;++i)ships[i].grid_participant=(u8)(mask>>i&1?1+(i&3)*60:0);
  u8 *score_bytes=e==2?scores:scores+0x24+(e==0?15:0);
  ship_standings_sort(table,saved,score_bytes,ships,(const char (*)[9])names);
  (void)entries;
  assert(fwrite(table,sizeof table,1,out)==1&&fwrite(saved,sizeof saved,1,out)==1&&fwrite(scores,sizeof scores,1,out)==1);
  ++calls;
 }
 return calls;
}
/* 801024c8/80102384/800fe194 against ship_standings_list/_round/
 * _championship: pages of the standings table, the next-round and winner
 * lines, best-result replacement (full points, ties on time) and the tied
 * leader flags, including the class 2/3 flags inside the best results. */
#define SCREEN_PROFILE 0x80188a10u
static unsigned standings_screen_cases(FILE *out)
{
 static const u32 font_addresses[4]={0x801ce518,0x801ce698,0x801cdce0,0x801cda88};
 static const u32 entries[3]={0x801024c8,0x80102384,0x800fe194};
 const size_t flags_size=sizeof(PlayerProfile)-offsetof(PlayerProfile,trial_unlocks);
 Glyph *block=malloc(EXT_FONT_GLYPHS*sizeof *block);POLY_FT4 *tpolys=malloc(RESULT_TEXT*sizeof *tpolys);
 text_heads=malloc(2*sizeof *text_heads);text_tail=malloc(sizeof *text_tail);assert(block&&tpolys&&text_heads&&text_tail);
 const Glyph *fonts[4];for(unsigned i=0;i<4;++i)fonts[i]=(const Glyph *)((const u8 *)block+(font_addresses[i]-EXT_FONT_BASE));
 ShipTextRenderer text={.fonts={fonts[0],fonts[1],fonts[2],fonts[3]},.textures=text_table,.texture_base=4};
 static const u8 *messages[308];static char tracks[4][8][64];asset_bytes(0x801749f8,(u8 *)tracks,sizeof tracks);
 static PlayerProfile profile;static u8 league[0xa8];static Standing table[15];
 u8 *flags=malloc(flags_size);assert(flags);
 for(unsigned i=0;i<EXT_FONT_GLYPHS;++i)
  block[i]=(Glyph){.u=(s16)(i*31-200),.v=(s16)(i*7+3),.width=(s16)((i*3)%61+2)};
 static const struct{unsigned id;const char *text;}message_text[]={{257,"ROUND PTS"},{258,"CHAMP"},{264,"WINNER"},{307,"DRAW"}};
 for(unsigned i=0;i<4;++i){
  messages[message_text[i].id]=(const u8 *)message_text[i].text;
 }
 static const char names[8][9]={"NEIL","ab-9 Z","","G MCKILL","x","LONGNAME","P1","cpu"};
 static const s32 layouts[2][20]={{28,78,128,200,30,48,66,84,102,120,138,156,174,192,210,228,246,264,282,300},
  {-5,0x7fff,INT32_MAX,3,-32768,9,11,0,1,2,3,4,5,6,7,8,9,10,11,12}};
 static const s32 firsts[4]={0,4,8,11};
 unsigned calls=0;controller_seed=0x5c4ee7u;
 for(unsigned n=0;n<432;++n){
  const unsigned e=n%3;const s32 first=firsts[n/3%4],last=first+4;const s32 *layout=layouts[n/12%2];
  const s32 link=(s32)(n/24%3),font_override=(s32)(n/72%2);
  const u8 rounds=(u8)(n/6%4);
  memset(setup,0,sizeof *setup);
  setup->entrant_count=(u8)(n%5<3?(u32)last:2+controller_random()%7);setup->track_group=(u8)(n/9%4);setup->speed_class=(u8)(n/36%4);
  u32 bits=controller_random();
  for(unsigned i=0;i<0xa8;++i)league[i]=(u8)controller_random();
  league[0xa5]=(u8)(bits%5);league[0xa6]=(u8)(bits/5%8);
  s32 points=(s32)((rounds+1)*10);
  for(unsigned i=0;i<15;++i){Standing *s=&table[i];u32 r=controller_random();
   memset(s->name,(int)(0x41+i),sizeof s->name);strcpy(s->name,names[(i+n)%8]);
   if(i>0&&r%3!=0){points-=(s32)(r>>4)%4;}
   s->points=points;s->ship=r%11==0?-1:(s32)(r>>8)%15;
   Racer *rc=&racers[i];rc->control_type=(u8)(r>>12&1?0:(r>>13)%3+1);ships[i].completed_lap_time=(s32)(r>>16)%4+100;}
  if(n%7==3)table[1].points=table[0].points;
  for(size_t i=0;i<flags_size;++i)flags[i]=(u8)controller_random();
  for(unsigned c=0;c<4;++c)for(unsigned s=0;s<4;++s){BestRound *b=(BestRound *)(flags+(offsetof(PlayerProfile,best)-offsetof(PlayerProfile,trial_unlocks))+(c*4+s)*sizeof(BestRound));
   u32 r=controller_random();b->points=(u8)(r%3==0?(u32)(rounds+1)*10:r%3==1?(u32)(rounds+1)*10-(r>>8)%4:0);b->time=(s32)(r>>10)%4+100;}
  unsigned buffer=n&1;
  memset(tpolys,0xa5,RESULT_TEXT*sizeof *tpolys);
  for(unsigned i=0;i<2;++i)text_link(&text_heads[i],(uintptr_t)text_tail,1);
  text_link(text_tail,0xffffff,0);
  memcpy((u8 *)&profile+offsetof(PlayerProfile,trial_unlocks),flags,flags_size);
  text.next=tpolys;text.head=&text_heads[buffer];
  const ShipMenuText menu={.text=&text,.messages=messages,.columns=layout,.rows=layout+4,.link_mode=link,.font_override=font_override};
  if(e==0)ship_standings_list(&menu,table,racers,first,last,2,3,1);
  else if(e==1)ship_standings_round(&menu,table,racers,first,last);
  else ship_standings_championship(&menu,table,racers,ships,setup,league,rounds,(const char (*)[8][64])tracks,&profile,first,last);
  unsigned text_emitted=(unsigned)(text.next-tpolys);
  memcpy(flags,(u8 *)&profile+offsetof(PlayerProfile,trial_unlocks),flags_size);
  (void)entries;
  assert(text_emitted<=RESULT_TEXT);word(out,text_emitted);
  unsigned seen=0;const ShipOrderingTag *at=&text_heads[buffer];
  for(unsigned index;(index=result_index(at,tpolys,tpolys))<RESULT_TEXT+RESULT_EXT;at=(const ShipOrderingTag *)&tpolys[index]){
   assert(index<RESULT_TEXT&&++seen<=text_emitted);u16 entry=(u16)index;assert(fwrite(&entry,2,1,out)==1);
  }
  assert(seen==text_emitted);
  for(unsigned i=0;i<text_emitted;++i)assert(fwrite(&tpolys[i].r0,36,1,out)==1);
  assert(fwrite(flags,flags_size,1,out)==1);
  ++calls;
 }
 free(flags);
 free(block);free(tpolys);free(text_heads);free(text_tail);
 return calls;
}
/* 80117cf4/80117d54/8012c08c/801027cc against the native challenge helpers:
 * every order index, unlock reads across classes 0..3 (classes 2/3 read past
 * challenge_results inside the block), slots 0..8, and name encoding into a
 * separate buffer or each nine-byte field of the code state, including the
 * cleared prefix. */
static unsigned challenge_cases(FILE *out)
{
 unsigned calls=0;controller_seed=0xc0de44u;
 for(int32_t index=0;index<8;++index)for(unsigned e=0;e<2;++e){
  s32 value=e?ship_challenge_craft_order(index):ship_challenge_track_order(index);
  word(out,(u32)value);++calls;
 }
 static PlayerProfile profile;static ChallengeResult challenge;
 u8 *unlocks=(u8 *)&profile+offsetof(PlayerProfile,challenge_results);
 for(unsigned n=0;n<288;++n){
  for(unsigned i=0;i<144;++i)unlocks[i]=(u8)(controller_random()%3==0);
  const u8 class_id=(u8)(n%4),kind=(u8)(n/4%4),slot=(u8)(n/16%9);
  s16 next=0x5a5a,group=(s16)0xa5a5;
  challenge.kind=kind;challenge.slot=slot;
  s32 result=ship_challenge_next_slot(&profile,(int8_t)class_id,&challenge,&next,&group);
  word(out,(u32)result);word(out,(u32)(u16)next);word(out,(u32)(u16)group);++calls;
 }
 static const char samples[][10]={"NEIL     ","e d 19ZZA","neil\0\0\0\0\0","ABCDEFGHI","\xff\x01 ABC 9d","d........","         ","Z9Y8X7W6V","eeeeeeeee"};
 static CodeState state;u8 separate[9],source[9];
 for(unsigned n=0;n<90;++n){
  const unsigned target=n%5;
  CodeState fill;u8 *bytes=(u8 *)&fill;for(unsigned i=0;i<sizeof fill;++i)bytes[i]=(u8)controller_random();
  for(unsigned i=0;i<9;++i)separate[i]=(u8)(0xc0+i);
  if(n<45)memcpy(source,samples[n%9],9);else for(unsigned i=0;i<9;++i)source[i]=(u8)(n&1?0x20+controller_random()%0x40:controller_random());
  state=fill;
  u8 *const targets[5]={separate,state.flags,state.p1_name_indices,state.p2_name_indices,state.edit_indices};
  ship_challenge_encode(&state,source,targets[target]);
  memcpy(&fill,&state,sizeof fill);
  assert(fwrite(&fill,sizeof fill,1,out)==1&&fwrite(separate,9,1,out)==1);++calls;
 }
 return calls;
}
/* 80101328 against ship_records_screen over both text writers: speeds 0..3,
 * every track, medal ranks with game modes 0/1/7 (mode 1 uses the split
 * records and drops the medal), every note combination, long and short
 * message 278, and record times including negative and large values. */
static unsigned records_cases(FILE *out)
{
 static const u32 font_addresses[6]={0x801ce518,0x801ce698,0x801cdce0,0x801cda88,0x801cdf38,0x801ce218};
 const size_t records_size=sizeof(((PlayerProfile *)0)->records);
 Glyph *block=malloc(EXT_FONT_GLYPHS*sizeof *block);
 POLY_FT4 *tpolys=malloc(RESULT_TEXT*sizeof *tpolys),*epolys=malloc(RESULT_EXT*sizeof *epolys);
 text_heads=malloc(2*sizeof *text_heads);text_tail=malloc(sizeof *text_tail);assert(block&&tpolys&&epolys&&text_heads&&text_tail);
 const Glyph *fonts[6];for(unsigned i=0;i<6;++i)fonts[i]=(const Glyph *)((const u8 *)block+(font_addresses[i]-EXT_FONT_BASE));
 ShipTextRenderer text={.fonts={fonts[0],fonts[1],fonts[2],fonts[3]},.textures=text_table,.texture_base=4};
 ShipExtendedTextRenderer extended={.base={.fonts={fonts[0],fonts[1],fonts[2],fonts[3]},.textures=text_table,.texture_base=4},
  .font8_side=fonts[4],.font8_special=fonts[5],.font18_textures={0,1,2,3},.font8_textures={5,6,7,8,9,10},
  .side8_textures={11,12},.side9_textures={13,14},.font16_textures={15,16,17,18}};
 static const u8 *messages[279];static char speed_classes[8][8];asset_bytes(0x801749b8,(u8 *)speed_classes,sizeof speed_classes);
 static PlayerProfile profile;u8 *records=(u8 *)profile.records;static char note_text[2][32];
 for(unsigned i=0;i<EXT_FONT_GLYPHS;++i)
  block[i]=(Glyph){.u=(s16)(i*23-150),.v=(s16)(i*13+1),.width=(s16)((i*7)%83+1)};
 static const char *const award[2]={"AWARD","A LONG TROPHY MESSAGE OF FORTY CHARS..."};
 static const struct{unsigned id;const char *text;}message_text[]={{0x105,"LAP RECORD"},{0x106,"RACE RECORD"}};
 for(unsigned i=0;i<4;++i){
  const unsigned id=i<2?message_text[i].id:278;const char *s=i<2?message_text[i].text:award[i-2];
  if(i<3)messages[id]=(const u8 *)s;
 }
 static const char names[8][9]={"NEIL","ab-9 Z","","G MCKILL","x","LONGNAM8","P1","cpu.:"};
 static const s32 times[]={0,1,4321,59999,6000,-1,INT32_MAX,(s32)0x80000000u,123456,599999};
 static const s32 layouts[2][20]={{28,78,128,200,30,48,66,84,102,120,138,156,174,192,210,228,246,264,282,300},
  {-5,0x7fff,INT32_MAX,3,-32768,9,11,0,1,2,3,4,5,6,7,8,9,10,11,12}};
 static const s32 modes[3]={0,1,7},shades[4]={128,51,-1,256};
 static const char notes_source[2][32]={"NEW RECORD","2ND PLACE, TRY AGAIN!"};
 unsigned calls=0;controller_seed=0x5ec0dau;
 for(unsigned n=0;n<384;++n){
  const s32 speed=(s32)(n%4),game_mode=modes[n/16%3],link=(s32)(n/5%3),font_override=(s32)(n/7%2),shade=shades[n%4];
  const u8 medal=(u8)(n/4%4),note_bits=(u8)(n/48%8),track=(u8)(n*7%22+1);const s32 *layout=layouts[n/11%2];
  memset(setup,0,sizeof *setup);setup->speed_class=(u8)speed;setup->track_id=track;
  for(size_t i=0;i<records_size;i+=sizeof(RecordEntry)){RecordEntry *r=(RecordEntry *)(records+i);u32 bits=controller_random();
   memset(r,(int)(bits&0xff),sizeof *r);memcpy(r->name,names[(bits>>8)%8],sizeof names[0]);
   r->time=(u32)(times[(bits>>11)%10]+(s32)((bits>>16)%100));}
  memcpy(note_text,notes_source,sizeof notes_source);
  unsigned buffer=n&1;
  memset(tpolys,0xa5,RESULT_TEXT*sizeof *tpolys);memset(epolys,0xa5,RESULT_EXT*sizeof *epolys);
  for(unsigned i=0;i<RESULT_EXT;++i){text_link((ShipOrderingTag *)&epolys[i],0xffffff,9);epolys[i].code=0x2c|(i&1);
   epolys[i].r0=(u8)(0x90+i);epolys[i].g0=(u8)(0x40+i);epolys[i].b0=(u8)(0x10+i);}
  for(unsigned i=0;i<2;++i)text_link(&text_heads[i],(uintptr_t)text_tail,1);
  text_link(text_tail,0xffffff,0);
  messages[278]=(const u8 *)award[n/192];
  text.next=tpolys;text.head=&text_heads[buffer];extended.base.next=epolys;extended.base.head=&text_heads[buffer];
  const ShipMenuText menu={.text=&text,.messages=messages,.columns=layout,.rows=layout+4,.link_mode=link,.font_override=font_override};
  const ShipResultNotes notes={.shown=(u8)(note_bits&1),.first=note_bits&2?(const u8 *)note_text[0]:NULL,.second=note_bits&4?(const u8 *)note_text[1]:NULL};
  ship_records_screen(&menu,&extended,shade,setup,game_mode,medal,(const char (*)[8])speed_classes,&profile,&notes);
  unsigned text_emitted=(unsigned)(text.next-tpolys),ext_emitted=(unsigned)(extended.base.next-epolys);
  assert(text_emitted<=RESULT_TEXT&&ext_emitted<=RESULT_EXT);word(out,text_emitted);word(out,ext_emitted);
  unsigned seen=0;const ShipOrderingTag *at=&text_heads[buffer];
  for(unsigned index;(index=result_index(at,tpolys,epolys))<RESULT_TEXT+RESULT_EXT;
      at=(const ShipOrderingTag *)(index<RESULT_TEXT?&tpolys[index]:&epolys[index-RESULT_TEXT])){
   assert(++seen<=text_emitted+ext_emitted);u16 entry=(u16)index;assert(fwrite(&entry,2,1,out)==1);
  }
  assert(seen==text_emitted+ext_emitted&&result_index(&text_heads[buffer^1],tpolys,epolys)==RESULT_TEXT+RESULT_EXT);
  for(unsigned i=0;i<text_emitted;++i)assert(fwrite(&tpolys[i].r0,36,1,out)==1);
  for(unsigned i=0;i<ext_emitted;++i)assert(fwrite(&epolys[i].r0,36,1,out)==1);
  ++calls;
 }
 free(block);free(tpolys);free(epolys);free(text_heads);free(text_tail);
 return calls;
}
/* 801296fc against ship_next_course: tracks 1..30 across classes, speeds and
 * menu classes 0..3 (2/3 read the group flags of the next row), crafts 0..7,
 * advance 0..9, and dense or sparse unlocks with awarded courses. */
static unsigned course_cases(FILE *out)
{
 /* Through the class 2/3 group flags of row 3, which reach challenge_results. */
 const size_t first=offsetof(PlayerProfile,race_awards),size=offsetof(PlayerProfile,challenge_results)+8-first;
 static PlayerProfile profile;u8 *bytes=(u8 *)&profile+first;
 unsigned calls=0;controller_seed=0xc0a75eu;
 for(unsigned n=0;n<640;++n){
  const unsigned density=n/5%4;
  for(size_t i=0;i<size;++i){u32 r=controller_random();
   bytes[i]=(u8)(i<offsetof(PlayerProfile,unlocks)-first?(r%4<density?3:r%4):r%5<density+1?1:(r>>4)%3);}
  memset(setup,0,sizeof *setup);
  setup->track_id=(u8)(n%30+1);setup->speed_class=(u8)(n/30%4);setup->track_group=(u8)(n/7%4);setup->ship_class_pool[0]=(u8)(n/3%8);
  const s32 advance=(s32)(n%2?n/2%10:0);
  ShipCourseMenu menu={.slot=0x1111,.mode=0x2222,.craft=0x3333,.page=0x4444};
  s32 result=ship_next_course(&profile,setup,advance,&menu);
  word(out,(u32)result);word(out,(u32)(u16)menu.slot);word(out,(u32)(u16)menu.mode);word(out,(u32)(u16)menu.craft);word(out,(u32)menu.page);
  ++calls;
 }
 return calls;
}
/* 80116fe8 against ship_challenge_summary: kinds 0..3, mode 2's early
 * return, speed classes 0..7, every class 0..2 track that keeps the name in
 * the 32 shipped entries, ships 0..7, four texture bases, both link modes and
 * buffers, and random places, scores and times. */
static unsigned summary_cases(FILE *out)
{
 static const u32 font_addresses[6]={0x801ce518,0x801ce698,0x801cdce0,0x801cda88,0x801cdf38,0x801ce218};
 static const u16 bases[4]={0,7,13,22};
 Glyph *block=malloc(EXT_FONT_GLYPHS*sizeof *block);
 POLY_FT4 *tpolys=malloc(RESULT_TEXT*sizeof *tpolys),*epolys=malloc(RESULT_EXT*sizeof *epolys);
 text_heads=malloc(2*sizeof *text_heads);text_tail=malloc(sizeof *text_tail);assert(block&&tpolys&&epolys&&text_heads&&text_tail);
 const Glyph *fonts[6];for(unsigned i=0;i<6;++i)fonts[i]=(const Glyph *)((const u8 *)block+(font_addresses[i]-EXT_FONT_BASE));
 ShipTextRenderer text={.fonts={fonts[0],fonts[1],fonts[2],fonts[3]},.textures=text_table,.texture_base=4};
 ShipExtendedTextRenderer extended={.base={.fonts={fonts[0],fonts[1],fonts[2],fonts[3]},.textures=text_table,.texture_base=4},
  .font8_side=fonts[4],.font8_special=fonts[5],.font18_textures={0,1,2,3},.font8_textures={5,6,7,8,9,10},
  .side8_textures={11,12},.side9_textures={13,14},.font16_textures={15,16,17,18}};
 static char speed_classes[8][8],tracks[4][8][64],teams[8][64];
 asset_bytes(0x801749b8,(u8 *)speed_classes,sizeof speed_classes);asset_bytes(0x801749f8,(u8 *)tracks,sizeof tracks);
 asset_bytes(0x80175378,(u8 *)teams,sizeof teams);
 static const s32 layout[20];static const u8 *messages[1];
 ChallengeResult result_storage,*result=&result_storage;
 for(unsigned i=0;i<EXT_FONT_GLYPHS;++i)
  block[i]=(Glyph){.u=(s16)(i*29-170),.v=(s16)(i*11+3),.width=(s16)((i*5)%71+1)};
 unsigned calls=0;controller_seed=0x5c0a7eu;
 for(unsigned n=0;n<256;++n){
  const unsigned kind=n%4,class_id=n/4%3,buffer=n&1;
  const s32 mode=n%17==3?2:(s32)(n/8%3)-1,link=(s32)(n/5%3),font_override=(s32)(n/7%2);
  const u8 selected=(u8)(class_id==0?n*5%33:class_id==1?n%8+1:n*7%23);
  const u16 base=bases[n/9%4];
  u8 *bytes=(u8 *)result;for(size_t i=0;i<sizeof *result;++i)bytes[i]=(u8)controller_random();
  result->kind=(u8)kind;result->track=selected;result->speed_class=(u8)(n/12%8);result->player_ship=(u8)(n/3%8);
  if(n%5==0)for(unsigned i=0;i<3;++i)result->place[i]=(u8)(i+1+n/5%3);
  memset(setup,0,sizeof *setup);setup->track_group=(u8)class_id;
  memset(tpolys,0xa5,RESULT_TEXT*sizeof *tpolys);memset(epolys,0xa5,RESULT_EXT*sizeof *epolys);
  for(unsigned i=0;i<RESULT_EXT;++i){text_link((ShipOrderingTag *)&epolys[i],0xffffff,9);epolys[i].code=0x2c|(i&1);
   epolys[i].r0=(u8)(0x90+i);epolys[i].g0=(u8)(0x40+i);epolys[i].b0=(u8)(0x10+i);}
  for(unsigned i=0;i<2;++i)text_link(&text_heads[i],(uintptr_t)text_tail,1);
  text_link(text_tail,0xffffff,0);
  text.next=tpolys;text.head=&text_heads[buffer];extended.base.next=epolys;extended.base.head=&text_heads[buffer];
  const ShipMenuText menu={.text=&text,.messages=messages,.columns=layout,.rows=layout+4,.link_mode=link,.font_override=font_override};
  s32 value=ship_challenge_summary(&menu,&extended,mode,result,setup,base,(const char (*)[8])speed_classes,
   (const char (*)[8][64])tracks,(const char (*)[64])teams);
  unsigned text_emitted=(unsigned)(text.next-tpolys),ext_emitted=(unsigned)(extended.base.next-epolys);
  assert(text_emitted<=RESULT_TEXT&&ext_emitted<=RESULT_EXT);word(out,(u32)value);word(out,text_emitted);word(out,ext_emitted);
  unsigned seen=0;const ShipOrderingTag *at=&text_heads[buffer];
  for(unsigned index;(index=result_index(at,tpolys,epolys))<RESULT_TEXT+RESULT_EXT;
      at=(const ShipOrderingTag *)(index<RESULT_TEXT?&tpolys[index]:&epolys[index-RESULT_TEXT])){
   assert(++seen<=text_emitted+ext_emitted);u16 entry=(u16)index;assert(fwrite(&entry,2,1,out)==1);
  }
  assert(seen==text_emitted+ext_emitted&&result_index(&text_heads[buffer^1],tpolys,epolys)==RESULT_TEXT+RESULT_EXT);
  for(unsigned i=0;i<text_emitted;++i)assert(fwrite(&tpolys[i].r0,36,1,out)==1);
  for(unsigned i=0;i<ext_emitted;++i)assert(fwrite(&epolys[i].r0,36,1,out)==1);
  ++calls;
 }
 free(block);free(tpolys);free(epolys);free(text_heads);free(text_tail);
 return calls;
}
/* 800fe978 against ship_challenge_report: kinds 0..3 and an unlisted kind,
 * every note combination shown and hidden, players across places, ships and
 * masked scores, random targets and times reaching every grade, long and
 * short messages, link modes, font overrides, shades and buffers. */
static unsigned report_cases(FILE *out)
{
 static const u32 font_addresses[6]={0x801ce518,0x801ce698,0x801cdce0,0x801cda88,0x801cdf38,0x801ce218};
 static const unsigned ids[5]={0x110,0x111,0x112,0x117,10};
 static const char *const short_text[5]={"POSITION","RATING","TRY AGAIN","TIME","SCORE"};
 static char long_text[5][256];
 /* Longest that fits retail's buffer; spaces emit no glyph, keeping the pools small. */
 for(unsigned i=0;i<5;++i){const unsigned length=i==2?255:252;memset(long_text[i],' ',length);long_text[i][0]=(char)('A'+i);long_text[i][length-1]='Z';long_text[i][length]=0;}
 Glyph *block=malloc(EXT_FONT_GLYPHS*sizeof *block);
 POLY_FT4 *tpolys=malloc(RESULT_TEXT*sizeof *tpolys),*epolys=malloc(RESULT_EXT*sizeof *epolys);
 text_heads=malloc(2*sizeof *text_heads);text_tail=malloc(sizeof *text_tail);assert(block&&tpolys&&epolys&&text_heads&&text_tail);
 const Glyph *fonts[6];for(unsigned i=0;i<6;++i)fonts[i]=(const Glyph *)((const u8 *)block+(font_addresses[i]-EXT_FONT_BASE));
 ShipTextRenderer text={.fonts={fonts[0],fonts[1],fonts[2],fonts[3]},.textures=text_table,.texture_base=4};
 ShipExtendedTextRenderer extended={.base={.fonts={fonts[0],fonts[1],fonts[2],fonts[3]},.textures=text_table,.texture_base=4},
  .font8_side=fonts[4],.font8_special=fonts[5],.font18_textures={0,1,2,3},.font8_textures={5,6,7,8,9,10},
  .side8_textures={11,12},.side9_textures={13,14},.font16_textures={15,16,17,18}};
 static const u8 *messages[0x118];static char note_text[4][32];static u32 scores[15];
 ChallengeResult result_storage,*result=&result_storage;
 for(unsigned i=0;i<EXT_FONT_GLYPHS;++i)
  block[i]=(Glyph){.u=(s16)(i*19-90),.v=(s16)(i*7+5),.width=(s16)((i*3)%61+1)};
 static const char notes_source[4][32]={"NEW RECORD","2ND PLACE, TRY AGAIN!","BONUS TRACK","CHALLENGE COMPLETE"};
 static const s32 shades[4]={128,51,-1,256};
 unsigned calls=0;controller_seed=0x2e9047u;
 for(unsigned n=0;n<320;++n){
  const unsigned kind=n%5,note_bits=n/10%16,buffer=n&1,player_index=n%4;
  const s32 link=(s32)(n/3%3),font_override=(s32)(n/7%2),shade=shades[n/11%4],column=(s32)(n*13%300)-20;
  u8 *bytes=(u8 *)result;for(size_t i=0;i<sizeof *result;++i)bytes[i]=(u8)controller_random();
  result->kind=(u8)kind;
  if(n%3==0)for(unsigned i=0;i<3;++i){result->place[i]=(u8)(i*3+1);result->score[i]=(u8)(90-i*30);result->time[i]=(u16)(6000+i*1500);}
  /* Five digits at most: a sixth is drawn from an unwritten retail stack slot. */
  for(unsigned i=0;i<15;++i){u32 r=controller_random();scores[i]=(n%2?r%100000:r%130)|(r&0x8000u);}
  Racer *player=&racers[player_index];player->place=(u8)(controller_random()%17);player->ship_index=(u8)(n/5%15);
  result->result=(u16)(n%4==0?controller_random()%9000+4000:controller_random());
  if(n%9==0)result->result=result->time[n/9%3];
  const unsigned long_mask=n/16%32;
  for(unsigned i=0;i<5;++i)messages[ids[i]]=(const u8 *)(long_mask>>i&1?long_text[i]:short_text[i]);
  memcpy(note_text,notes_source,sizeof notes_source);
  memset(tpolys,0xa5,RESULT_TEXT*sizeof *tpolys);memset(epolys,0xa5,RESULT_EXT*sizeof *epolys);
  for(unsigned i=0;i<RESULT_EXT;++i){text_link((ShipOrderingTag *)&epolys[i],0xffffff,9);epolys[i].code=0x2c|(i&1);
   epolys[i].r0=(u8)(0x90+i);epolys[i].g0=(u8)(0x40+i);epolys[i].b0=(u8)(0x10+i);}
  for(unsigned i=0;i<2;++i)text_link(&text_heads[i],(uintptr_t)text_tail,1);
  text_link(text_tail,0xffffff,0);
  text.next=tpolys;text.head=&text_heads[buffer];extended.base.next=epolys;extended.base.head=&text_heads[buffer];
  const s32 layout[20]={column};
  const ShipMenuText menu={.text=&text,.messages=messages,.columns=layout,.rows=layout+4,.link_mode=link,.font_override=font_override};
  const ShipResultNotes notes={.shown=(u8)(n/5%2),.first=note_bits&1?(const u8 *)note_text[0]:NULL,.second=note_bits&2?(const u8 *)note_text[1]:NULL,
   .third=note_bits&4?(const u8 *)note_text[2]:NULL,.fourth=note_bits&8?(const u8 *)note_text[3]:NULL};
  ship_challenge_report(&menu,&extended,shade,result,player,scores,&notes);
  unsigned text_emitted=(unsigned)(text.next-tpolys),ext_emitted=(unsigned)(extended.base.next-epolys);
  assert(text_emitted<=RESULT_TEXT&&ext_emitted<=RESULT_EXT);word(out,text_emitted);word(out,ext_emitted);
  unsigned seen=0;const ShipOrderingTag *at=&text_heads[buffer];
  for(unsigned index;(index=result_index(at,tpolys,epolys))<RESULT_TEXT+RESULT_EXT;
      at=(const ShipOrderingTag *)(index<RESULT_TEXT?&tpolys[index]:&epolys[index-RESULT_TEXT])){
   assert(++seen<=text_emitted+ext_emitted);u16 entry=(u16)index;assert(fwrite(&entry,2,1,out)==1);
  }
  assert(seen==text_emitted+ext_emitted&&result_index(&text_heads[buffer^1],tpolys,epolys)==RESULT_TEXT+RESULT_EXT);
  for(unsigned i=0;i<text_emitted;++i)assert(fwrite(&tpolys[i].r0,36,1,out)==1);
  for(unsigned i=0;i<ext_emitted;++i)assert(fwrite(&epolys[i].r0,36,1,out)==1);
  ++calls;
 }
 free(block);free(tpolys);free(epolys);free(text_heads);free(text_tail);
 return calls;
}
/* Weapon record dispatchers 8015b2b8/8015b338, appended after the last world
 * pipelines: 30 records with signed lives, callbacks A/B and notifies
 * none/C/D. A rewrites the life of the record seven ahead (so the loop must
 * reread it), B expires its own record, C marks its record and D disables the
 * next one. The hook log, every life and mark, and the HUD flash that ends the
 * notify pass are captured. Reference hooks are native fixtures at guest PCs. */
enum{DISPATCH_RECORDS=0x80089000,DISPATCH_ENTRIES=0x8006f000,DISPATCH_HOOK=0x80008000};
static unsigned dispatch_log[512][2],dispatch_logged;
static void dispatch_effect(CallbackRecord *records,unsigned i,unsigned kind){
 assert(i<30&&dispatch_logged<512);dispatch_log[dispatch_logged][0]=kind;dispatch_log[dispatch_logged][1]=i;const unsigned t=dispatch_logged++;
 if(kind==1){records[(i+7)%30].active=(s16[]){0,3,-2,0x7fff,1}[t%5];records[i].floor_distance_or_wave_steps++;}
 else if(kind==2)records[i].active=0;
 else if(kind==3)records[i].floor_distance_or_wave_steps+=0x10;
 else records[(i+1)%30].active=-1;
}
static CallbackRecord dispatch_records[30];
static ShipWeapons dispatch_weapons;
static void dispatch_native(CallbackRecord *r,const ShipWeapons *w,unsigned kind){
 assert(w->records==dispatch_records&&w->ships==dispatch_weapons.ships&&
        w->entries==dispatch_weapons.entries&&r>=dispatch_records&&r<dispatch_records+30);
 dispatch_effect(dispatch_records,(unsigned)(r-dispatch_records),kind);}
static void dispatch_a(CallbackRecord *r,const ShipWeapons *w){dispatch_native(r,w,1);}
static void dispatch_b(CallbackRecord *r,const ShipWeapons *w){dispatch_native(r,w,2);}
static void dispatch_c(CallbackRecord *r,const ShipWeapons *w){dispatch_native(r,w,3);}
static void dispatch_d(CallbackRecord *r,const ShipWeapons *w){dispatch_native(r,w,4);}
static unsigned weapon_dispatch_cases(FILE *out,unsigned *notified){
 CallbackRecord *records=dispatch_records;
 void (*const callbacks[])(CallbackRecord *,const ShipWeapons *)={dispatch_a,dispatch_b};
 void (*const notifies[])(CallbackRecord *,const ShipWeapons *)={NULL,dispatch_c,dispatch_d};
 dispatch_weapons=(ShipWeapons){.records=records,.ships=ships,.entries=(SceneNodeEntry *)geometry};
 static const s16 lives[]={-32768,-1,0,1,2,0x7fff,1,5};
 u32 state=0x2468ace1u;unsigned calls=0;*notified=0;
 for(unsigned n=0;n<48;++n){
  unsigned callback_kind[30],notify_kind[30];
  memset(records,0x5a,30*sizeof *records);
  for(unsigned i=0;i<30;++i){
   state=state*1103515245u+12345u;records[i].active=lives[(state>>16)%8];records[i].floor_distance_or_wave_steps=(s16)(state>>8);
   state=state*1103515245u+12345u;callback_kind[i]=1+(state>>16)%2;notify_kind[i]=(state>>20)%3;
   records[i].callback=callbacks[callback_kind[i]-1];records[i].notify=notifies[notify_kind[i]];
  }
  CallbackRecord before[30];memcpy(before,records,sizeof before);
  dispatch_logged=0;
  ship_weapon_callbacks(&dispatch_weapons);
  const unsigned callback_logged=dispatch_logged;
  const unsigned buffer=n&1;const s16 amounts[6]={-1,0,15,16,17,32767};
  Racer *viewer=&racers[n%4];const unsigned viewed=viewer->ship_index;assert(viewed<4);
  hud.buffer=buffer;
  ShipHudFlash flash={.force_flash=n%3==0,.flash_rgb={-30,100,250}};
  for(unsigned i=0;i<15;++i)flash.amounts[i]=i*13-10;
  flash.amounts[viewed]=amounts[n%6];
  ClearOTagR(display.ot[buffer],1074);
  static ShipWeaponOutput output;
  dispatch_weapons.output=&output;
  unsigned next=0;
  const CallbackRecord *record;
  while((record=ship_weapon_notify_next(&dispatch_weapons,&next))){
   assert(record==&records[dispatch_log[dispatch_logged-1][1]]);
   assert(output.kind==SHIP_WEAPON_NONE);
  }
  const int32_t index=ship_hud_flash_advance(&flash,viewed);
  ship_hud_flash_emit(&hud,&flash,index);
  word(out,hud.point_count);word(out,flash.force_flash);assert(fwrite(flash.amounts,2,15,out)==15);
  capture=out;
  DrawOTag(&display.ot[buffer][1073]);DrawSync(0);
  capture=NULL;
  word(out,n);word(out,callback_logged);word(out,dispatch_logged);
  for(unsigned k=0;k<dispatch_logged;++k){word(out,dispatch_log[k][0]);word(out,dispatch_log[k][1]);}
  for(unsigned i=0;i<30;++i){
   word(out,(u16)records[i].active|(u32)(u16)records[i].floor_distance_or_wave_steps<<16);
   CallbackRecord a=records[i];a.active=before[i].active;a.floor_distance_or_wave_steps=before[i].floor_distance_or_wave_steps;
   assert(callback_records_equal(&a,&before[i]));
  }
  calls+=callback_logged;*notified+=dispatch_logged-callback_logged;
 }
 return calls;
}
static void overlay_cases(FILE *out)
{
 const s32 values[]={-1,0,1,31,32,33,127,254,255,256,300,INT32_MAX};
 const s32 steps[]={INT32_MIN,-300,-32,-1,0,1,32,300,INT32_MAX};
 for(unsigned kind=0;kind<2;++kind)for(unsigned v=0;v<sizeof values/sizeof *values;++v)
 for(unsigned s=0;s<sizeof steps/sizeof *steps;++s){
  unsigned buffer=(v+s)%2;
  ShipScreenOverlay state={.value=values[v],.step=steps[s],.peaked=7};
  ClearOTagR(display.ot[buffer],1074);renderer.ot=display.ot[buffer];renderer.packets=display.packets[buffer];
  if(kind){
   ShipScreenOverlay before=state;
   ship_screen_fade_advance(&state);ship_screen_fade(&renderer,&before,state.value,s%2);
  }else{
   ship_screen_dim(&renderer,state.value,s%2);ship_screen_dim_advance(&state);
  }
  word(out,state.value);word(out,state.step);word(out,state.peaked);
  capture=out;
  DrawOTag(&display.ot[buffer][1073]);DrawSync(0);
  capture=NULL;
 }
 puts("fullscreen overlays: 216 retail/native state and ordered GP0 cases");
}

/* 8010d808 frame/lap update over 15 ships/racers, a 16-section ring, lap
 * positions, route markers and ranking order. Every eighth case disables
 * timing and widens laps so lap marks reach the aliased f34c/lap_mark_flash_timer
 * bytes; others reach lap-time slots through the aliased Ship words. */
static u32 timing_seed;
static u32 timing_random(void){timing_seed^=timing_seed<<13;timing_seed^=timing_seed>>17;timing_seed^=timing_seed<<5;return timing_seed;}
#define TR(n) (timing_random()%(u32)(n))
#define GUEST(p) ((void *)(p))
static void timing_player(void){abort();}
static void timing_rescue(void){abort();}
static void timing_ai(void){abort();}
static void timing_other(void){abort();}
static unsigned timing_cases(FILE *out)
{
 enum { RING=16, MARKERS=4 };
 static const s16 per_lap[]={100,64,1,0,-100,32767};
 static const s32 counts[]={-1,0,1,MARKERS};
 static const u8 rankings[]={0,1,3,15},phases[]={0,1,6,7};
 memset(geometry,0,0x6000);
 Section *ring=(Section *)geometry;SectionMarker *markers=(SectionMarker *)(geometry+0x1000);
 timing_seed=0x51ed2701u;unsigned calls=0,crossings=0,marks=0;
 static CountdownState countdown;static LapSlot positions[RING];static s16 order[15];
 static s32 targets[15],displays[15],timers[15],wrecks[15];static u8 tallies[0x24],lap_table[4];
 void (*const handlers[4])()={timing_player,timing_rescue,timing_ai,timing_other};
 Gte *live_gte=&gte;CountdownState *state=&countdown;
 s32 *energy_target=targets,*energy_display=displays,*timer=timers,*wreck=wrecks;u8 *tally=tallies,*laps_by=lap_table;
 for(unsigned scenario=0;scenario<384;++scenario){
  const unsigned wide=scenario%8==7;
  const u8 laps=wide?12:(u8)TR(8);const u8 lap_index=(u8)TR(4);
  const s16 lap_length=per_lap[TR(6)];const s32 marker_count=counts[TR(4)];
  const u8 ranking=rankings[TR(4)];const s32 phase=phases[TR(4)];
  for(unsigned k=0;k<4;++k)laps_by[k]=(u8)timing_random();
  laps_by[lap_index]=laps;setup->speed_class=lap_index;setup->entrant_count=ranking;
  memset(state,0,sizeof *state);state->started=wide?0:(u8)TR(2);state->halt=(u8)TR(3);state->run_on=(u8)TR(2);
  const s32 poll=TR(4)?(s32)timing_random():(s32)TR(1000);
  const s32 clock=poll/10;
  const s32 previous=TR(4)?(s32)timing_random():0,ticks=TR(3)?(s32)TR(100000):(TR(2)?-1:INT32_MIN);
  const s32 delta=(s32)timing_random(),auxiliary=(s32)timing_random();
  const s32 pulse=TR(3)?(s32)((u32)clock-19u-TR(4)):(s32)timing_random();
  const s32 scale=TR(5)?(s32)TR(64):INT32_MAX;
  const s32 viewed=(s32)TR(15),selected=TR(3)?(s32)TR(15):99;
  const u16 disabled=(u16)TR(16);
  for(unsigned i=0;i<15;++i){
   energy_target[i]=(s32)TR(200)-100;energy_display[i]=TR(4)?(s32)TR(200)-100:energy_target[i];
   timer[i]=(s32[]){-1,0,1,5}[TR(4)];wreck[i]=(s32)TR(7);order[i]=(s16)TR(15);
  }
  for(unsigned i=0;i<0x24;++i)tally[i]=(u8)timing_random();
  for(unsigned j=0;j<RING;++j){
   Section *s=&ring[j];memset(s,0x3c,sizeof *s);
   s->next=GUEST(&ring[(j+1)%RING]);s->pos[0]=(s32)(j*1000u);s->pos[1]=(s32)TR(64);s->pos[2]=(s32)(j*500u)-4000;s->route=(s16)j;
   positions[j].pos=TR(8)?(s16)((s32)TR(200)-50):(s16)timing_random();
  }
  for(unsigned j=0;j<MARKERS;++j){markers[j].section=GUEST(&ring[TR(RING)]);markers[j].flags=(s16)j;markers[j].angle=(s16)~j;
   markers[j].respawn_timer=(s32)timing_random();markers[j].ship_exclusion_mask=(s32)timing_random();}
  for(unsigned i=0;i<15;++i){
   Ship *ship=&ships[i];Racer *racer=&racers[i];
   memset(ship,(int)(0x40+i),sizeof *ship);
   const unsigned section=TR(RING);ship->section=GUEST(&ring[section]);
   ship->flags_ec=(TR(4)?0:0x8000u)|(TR(2)?0x4000u:0)|0x10000u;
   ship->pos.vx=(s32)(section*1000u)+(s32)TR(8192)-4096;ship->pos.vy=(s32)TR(256);ship->pos.vz=(s32)(section*500u)-4000+(s32)TR(8192)-4096;
   const s16 here=positions[section].pos,half=(s16)(lap_length>>1);
   ship->previous_lap_position=(s16[]){here,(s16)(here+half+1),(s16)(here-half-1),(s16)timing_random()}[TR(4)];
   ship->backward_crossing_debt=(u8[]){0,0,1,255,2}[TR(5)];
   if(!wide)ship->lap_number=(s8)TR(laps+3u);
   else if(ship->backward_crossing_debt==0)ship->lap_number=(s8)TR(10);
   else ship->lap_number=(s8)((s32)TR(16)-2);
   ship->race_progress=(s32)timing_random();for(unsigned k=0;k<5;++k)ship->lap_times[k]=(s32)timing_random();
   ship->completed_lap_time=(s32)timing_random();ship->timer=(s32)timing_random();ship->race_time=(s32)timing_random();ship->phase0=(s32)timing_random();
   ship->autopilot_time_left=(s16)((s32)TR(3)-1);
   ship->handler=handlers[TR(4)];
   racer->control_type=(u8[]){0,0,1,2}[TR(4)];racer->destroyed=(u8[]){0,0,0,1,5}[TR(5)];racer->ship_index=(u8)TR(15);
   racer->place=(u8)timing_random();racer->f34c=TR(3)?1:0;
   for(unsigned k=0;k<8;++k)racer->lap_best_marks[k]=(u8)timing_random();
   racer->lap_mark_flash_timer=(s32)timing_random();racer->final_lap_flash_timer=(s32)timing_random();racer->lap_banner_timer=(s16)timing_random();
   racer->pickup_blink_timer=(s32[]){-1,0,1,5}[TR(4)];racer->checkpoint_time_remaining=(s16[]){-1,0,1,100,32767}[TR(5)];
  }
  gte_reset(live_gte);
  for(unsigned i=0;i<32;++i){gte_write_data(live_gte,i,timing_random());gte_write_ctrl(live_gte,i,timing_random());}
  s8 laps_before[15];for(unsigned i=0;i<15;++i)laps_before[i]=ships[i].lap_number;
  controller.clock=poll;
  ShipRaceTiming context={.gte=live_gte,.countdown=state,.racers=racers,
   .positions=positions,.position_count=RING,.markers=markers,.order=order,.wrecks=wreck,.energy_target=energy_target,
   .energy_display=energy_display,.timers=timer,.tallies=tally,.player_handler=timing_player,.rescue_handler=timing_rescue,
   .ai_handler=timing_ai,.clock=(s32)timing_random(),.previous_clock=previous,.ticks=ticks,.delta=delta,.auxiliary_clock=auxiliary,
   .pulse_clock=pulse,.speed_scale=scale,.viewed=viewed,.selected=selected,.phase=phase,.positions_per_lap=lap_length,
   .last_place=(s16)timing_random(),.disabled_count=disabled,.ranking_count=ranking,.laps=laps};
  ship_race_timing(ships,&context,marker_count,ship_controller_clock(&controller,&controller_frame));
  word(out,(u32)context.clock);word(out,(u32)context.previous_clock);word(out,(u32)context.ticks);word(out,(u32)context.delta);
  word(out,(u32)context.auxiliary_clock);word(out,(u32)context.pulse_clock);word(out,(u32)(u16)context.last_place);
  word(out,controller_frame.nesting);word(out,ship_psyz_interrupts_enabled());
  assert(fwrite(energy_display,4,15,out)==15&&fwrite(timer,4,15,out)==15&&fwrite(tally,1,0x24,out)==0x24);
  for(unsigned j=0;j<MARKERS;++j){word(out,(u32)markers[j].ship_exclusion_mask);word(out,(u32)markers[j].respawn_timer);
   assert(markers[j].flags==(s16)j&&markers[j].angle==(s16)~j);}
  for(unsigned i=0;i<15;++i){
   const Ship *ship=&ships[i];const Racer *racer=&racers[i];
   word(out,ship->flags_ec);word(out,(u32)ship->race_progress);for(unsigned k=0;k<5;++k)word(out,(u32)ship->lap_times[k]);
   word(out,(u32)ship->completed_lap_time);word(out,(u32)ship->timer);word(out,(u32)ship->race_time);word(out,(u32)ship->phase0);
   word(out,(u32)(u16)ship->previous_lap_position|(u32)(u8)ship->lap_number<<16|(u32)ship->backward_crossing_debt<<24);
   word(out,racer->place|(u32)(u16)racer->checkpoint_time_remaining<<16);word(out,racer->f34c);assert(fwrite(racer->lap_best_marks,1,8,out)==8);
   word(out,(u32)racer->lap_mark_flash_timer);word(out,(u32)racer->final_lap_flash_timer);word(out,(u32)(u16)racer->lap_banner_timer);word(out,(u32)racer->pickup_blink_timer);
   const u32 high=(u32)racer->lap_mark_flash_timer;
   crossings+=ship->lap_number!=laps_before[i];marks+=wide&&(high==1||high==0x178||high==0x10078||high==0x1000078);
  }
  for(unsigned i=0;i<32;++i){word(out,gte_read_data(live_gte,i));word(out,gte_read_ctrl(live_gte,i));}
  ++calls;
 }
 printf("race timing: %u retail/native frame-lap updates, %u lap increments, %u aliased high lap marks\n",calls,crossings,marks);
 return calls;
}

/* 800e735c event clock, 80124a58 face glow, 80119a50 challenge start and
 * 8013488c pause gate over randomized live owners. */
static void race_rules_cases(FILE *out)
{
 enum { RING=8, FACES=4 };
 memset(geometry,0,0x6000);
 Section *ring=(Section *)geometry;TrackFace *faces=(TrackFace *)(geometry+0x1000);
 Circuit *circuit=(Circuit *)(geometry+0x2000);u8 *challenge=geometry+0x2100;
 timing_seed=0x2ace5u;unsigned calls=0;
 static TrackFace *glow[128];static FaceSlot bonuses[4][6];static CountdownState countdown;static s32 wrecks[15];
 static ShipEventClock clock;static u8 started;static s32 level,step,origin,phase,mode;
 CountdownState *state=&countdown;FaceSlot (*bonus)[6]=bonuses;s32 *wreck=wrecks;
 s32 *glow_count=&(s32){0};
 circuit->section_count=RING;circuit->face_count=RING*FACES;circuit->faces=GUEST(faces);circuit->sections=GUEST(ring);
 for(unsigned scenario=0;scenario<256;++scenario){
  /* 800e735c */
  const u8 first=(u8)TR(3);const s32 poll=(s32)timing_random();const s32 scale=TR(4)?(s32)TR(64):(s32)timing_random();
  const s32 elapsed=TR(4)?(s32)TR(100000):(s32)timing_random(),previous=TR(3)?(s32)timing_random():0;
  const u8 hold=(u8)TR(3);
  started=first;clock=(ShipEventClock){elapsed,previous,(s32)timing_random(),(s32)timing_random()};
  controller.clock=poll;
  const s32 timer=ship_event_clock(&clock,&started,ship_controller_clock(&controller,&controller_frame),hold==1,scale);
  word(out,started);word(out,(u32)clock.elapsed);word(out,(u32)clock.previous);word(out,(u32)clock.sample);
  word(out,(u32)clock.step);word(out,(u32)timer);word(out,controller_frame.nesting);word(out,ship_psyz_interrupts_enabled());

  /* Section ring: each section's FACES faces end at a flag-1 face. */
  for(unsigned j=0;j<RING;++j){
   Section *s=&ring[j];memset(s,0,sizeof *s);
   s->prev=GUEST(&ring[(j+RING-1)%RING]);s->next=GUEST(&ring[(j+1)%RING]);
   s->face=(s16)(j*FACES);s->route=(s16)TR(6);
  }
  for(unsigned f=0;f<RING*FACES;++f){faces[f].texture_index=(u8)timing_random();faces[f].flags=(u8)(TR(2)?0:0xfe);
   for(unsigned k=0;k<8;++k)faces[f].tint_bytes[k]=(u8)timing_random();}
  for(unsigned j=0;j<RING;++j)faces[j*FACES+TR(FACES-1)].flags|=1;

  /* 80124a58 */
  static const s32 levels[]={0x60,0x61,0xfc,0xff,0x80};
  const s32 count=(s32)TR(9);for(s32 i=0;i<count;++i)glow[i]=GUEST(&faces[TR(RING*FACES)]);
  const s32 glow_level=levels[TR(5)],glow_step=(s32[]){8,-8,0x100,-0x100,0}[TR(5)];
  *glow_count=count;
  level=glow_level;step=glow_step;ship_face_glow_pulse(glow,count,&level,&step);word(out,(u32)level);word(out,(u32)step);
  assert(fwrite(faces,sizeof *faces,RING*FACES,out)==RING*FACES);

  /* 80119a50 */
  for(unsigned c=0;c<4;++c)for(unsigned i=0;i<6;++i)
   bonus[c][i]=(FaceSlot){(s16)TR(6),(s16)((s32)TR(400)-100),(s16)timing_random()};
  for(unsigned i=0;i<15;++i){racers[i].checkpoint_time_remaining=(s16)timing_random();for(unsigned k=0;k<3;++k)racers[i].checkpoint_bonus_last_laps[k]=(s16)timing_random();}
  challenge[8]=(u8)TR(4);challenge[0x85]=(u8)TR(9);setup->track_id=(u8)(1+TR(22));
  const s32 start_origin=(s32)TR(6),start_phase=(s32)TR(3);const unsigned start=TR(RING);
  origin=start_origin;phase=start_phase;
  ship_challenge_start(&(ShipChallengeStart){.racers=racers,.circuit=circuit,.start=&ring[start],.bonuses=bonus,
   .origin_route=origin,.phase=phase,.challenge_class=challenge[8],.entrants=challenge[0x85],.track=setup->track_id});
  for(unsigned i=0;i<15;++i){word(out,(u32)(u16)racers[i].checkpoint_time_remaining);for(unsigned k=0;k<3;++k)word(out,(u32)(u16)racers[i].checkpoint_bonus_last_laps[k]);}
  for(unsigned f=0;f<RING*FACES;++f)word(out,faces[f].texture_index);

  /* 8013488c */
  for(unsigned i=0;i<15;++i){racers[i].destroyed=(u8)(TR(3)?0:1+TR(4));wreck[i]=(s32)TR(8)-1;}
  memset(state,0,sizeof *state);state->halt=(u8)(TR(3)?0:1+TR(3));
  const s32 pause_mode=(s32)TR(4);const unsigned index=TR(15);
  mode=pause_mode;word(out,ship_pause_blocked(racers,wreck,state,mode,(s32)index));
  calls+=4;
 }
 printf("race rules: %u retail/native event-clock, face-glow, challenge-start and pause-gate calls\n",calls);
}

/* 801306e8 over duplicate/self rosters, up to three viewports and offsets
 * around the 3001 range test and both distance thresholds. */
static void view_proximity_cases(FILE *out)
{
 timing_seed=0x9e3779b9u;unsigned calls=0,near=0;
 static s16 order[15];Gte *live_gte=&gte;
 static const s32 ranges[]={1200*8,2898*8,3001*8,0x10000};
 for(unsigned scenario=0;scenario<1024;++scenario){
  const u32 frame=timing_random()&~3u;const s32 mode=(s32)TR(4);const unsigned viewers=TR(4);
  setup->entrant_count=(u8)TR(16);
  for(unsigned i=0;i<15;++i)order[i]=(s16)(scenario%5==0?i:TR(15));
  for(unsigned k=0;k<3;++k){
   memset(&sections[k],0,sizeof *sections);
   sections[k].visibility_stamp=TR(4)?frame|TR(4):timing_random();
  }
  const s32 base[3]={(s32)timing_random()>>8,(s32)timing_random()>>10,(s32)timing_random()>>8};
  for(unsigned j=0;j<15;++j){
   racers[j].control_type=(u8)TR(3);racers[j].local_view_slot=(u8)(j<4?TR(4):0);
   memset(&views[j],0,sizeof *views);
   views[j].x=-base[0]+(s32)TR(64);views[j].y=-base[1]-(s32)TR(64);views[j].z=-base[2]+(s32)TR(64);
   cameras[j].object=GUEST(&views[j]);racers[j].camera=GUEST(&cameras[j]);
  }
  for(unsigned i=0;i<15;++i){
   Ship *s=&ships[i];const s32 range=ranges[TR(4)];
   s->pos.vx=base[0]+(s32)TR(2*range)-range;s->pos.vy=base[1]+(s32)TR(2*range)-range;s->pos.vz=base[2]+(s32)TR(2*range)-range;
   if(scenario%7==3)s->pos.vz=(s32)timing_random();
   if(scenario%3==1){
    /* Camera offsets >> 3 at the range test and both distance thresholds. */
    static const s16 edges[][3]={{2900,0,0},{2897,125,42},{1200,0,0},{1193,93,90},
     {0,3000,0},{0,3001,0},{3000,0,0},{3001,0,0},{0,0,3001}};
    const s16 *e=edges[(i+scenario/3)%9];const s32 sign=TR(2)?-1:1;
    s->pos.vx=sign*e[0]*8+(s32)TR(8)-views[0].x;s->pos.vy=e[1]*8+(s32)TR(8)-views[0].y;
    s->pos.vz=sign*e[2]*8+(s32)TR(8)-views[0].z;
   }
   s->flags=timing_random()&(TR(2)?0x18204u:~0u);s->flags_ec=timing_random()&(TR(2)?0x8080u:~0u);
   s->camera_distance_sq=(s32)timing_random();s->view_mask=(u8)timing_random();
   s->section=GUEST(&sections[TR(3)]);
  }
  gte_reset(live_gte);
  ship_view_proximity(&(ShipViewProximity){.ships=ships,.racers=racers,.order=order,.count=setup->entrant_count,
   .viewers=viewers,.frame=frame,.mode=mode},&gte);
  for(unsigned i=0;i<15;++i){
   word(out,ships[i].flags);word(out,ships[i].flags_ec);word(out,(u32)ships[i].camera_distance_sq);word(out,ships[i].view_mask);
   near+=(ships[i].flags&0x8000)!=0;
  }
  for(unsigned i=0;i<32;++i){word(out,gte_read_data(live_gte,i));word(out,gte_read_ctrl(live_gte,i));}
  ++calls;
 }
 printf("view proximity: %u retail/native calls, %u near ship results\n",calls,near);
}
#undef TR
#undef GUEST

/* Controller mapping 8011a9d4/8011aba8/8011ac04/8011b884 over scrambled rows (button
 * masks, every axis selector at and above 0x8ff0), all pad kinds, unknown
 * types, both players and latch counts 0..15. */
static void control_racer_dump(FILE *out,const Racer *r)
{
 word(out,r->visibility_override);word(out,r->flags_0c);word(out,r->pressed_control_flags);word(out,r->previous_control_flags);
 word(out,r->control_kind|(u32)r->target_19<<8|(u32)r->target_1a<<16|(u32)r->pitch_axis<<24);word(out,r->recording_suppressed_actions);
 assert(fwrite(r->pad_sample,1,10,out)==10);
 word(out,r->held_pad_buttons|(u32)r->previous_pad_buttons<<16);word(out,r->pressed_pad_buttons|(u32)r->held_pad_kind<<16);word(out,(u16)r->missing_pad_timer);
}
static unsigned control_cases(FILE *out)
{
 u32 seed=0x0c0ffee5u;
#define CR() (seed^=seed<<13,seed^=seed>>17,seed^=seed<<5,seed)
 static ShipControlMap map;u16 (*rows[8])[3];for(unsigned a=0;a<8;++a)rows[a]=map.action[a];
 unsigned calls=0;
 for(unsigned a=0;a<8;++a)for(unsigned p=0;p<2;++p)for(unsigned m=0;m<3;++m)rows[a][p][m]=(u16)CR();
 ship_control_map_defaults(&map);
 for(unsigned a=0;a<8;++a)assert(fwrite(rows[a],2,6,out)==6);++calls;
 static const u16 types[]={0x4100,0x2300,0x7300,0x0000,0x1234,0x2301,0x7200,0xffff};
 for(unsigned n=0;n<1536;++n){
  if(n%3==0)for(unsigned a=0;a<8;++a)for(unsigned p=0;p<2;++p)for(unsigned m=0;m<3;++m){
   unsigned pick=CR()%5;
   rows[a][p][m]=pick==0?(u16)(CR()%0x8ff0):pick==1?(u16)(0x8ff0+CR()%16):pick==2?(u16)(1u<<(CR()%16)):pick==3?(u16)CR():(u16)(0xfffcu+CR()%4);
  }
  Racer *r=&racers[CR()%15];const s32 player=(s32)(CR()%2);
  r->visibility_override=CR();r->flags_0c=CR()%4?CR()&0x30000u:CR();r->pressed_control_flags=CR();r->previous_control_flags=CR();
  r->control_kind=(u8)CR();r->target_19=(u8)CR();r->target_1a=(u8)CR();r->pitch_axis=(u8)CR();r->recording_suppressed_actions=CR();
  const u16 type=types[CR()%8];r->pad_sample[0]=(u8)type;r->pad_sample[1]=(u8)(type>>8);
  for(unsigned i=2;i<10;++i)r->pad_sample[i]=(u8)CR();
  if(CR()%4==0)r->pad_sample[2]=r->pad_sample[3]=0xff;
  r->held_pad_buttons=(u16)CR();r->previous_pad_buttons=(u16)CR();r->pressed_pad_buttons=(u16)CR();r->held_pad_kind=(u16)CR();r->missing_pad_timer=(s16)CR();
  ship_control_decode(&map,player,r);
  word(out,(u32)player);control_racer_dump(out,r);++calls;
 }
 static CountdownState countdown_state;CountdownState *countdown=&countdown_state;
 for(unsigned n=0;n<1024;++n){
  Racer *r=&racers[CR()%15];
  const u16 type=types[CR()%8];r->pad_sample[0]=(u8)type;r->pad_sample[1]=(u8)(type>>8);
  for(unsigned i=2;i<10;++i)r->pad_sample[i]=(u8)CR();
  if(CR()%4==0)r->pad_sample[2]=r->pad_sample[3]=0xff;
  r->held_pad_buttons=(u16)CR();r->previous_pad_buttons=(u16)CR();r->pressed_pad_buttons=(u16)CR();r->held_pad_kind=(u16)CR();
  countdown->started=(u8)CR();countdown->halt=(u8)CR();countdown->no_pad=(u8)CR();countdown->pause_owner=(u8)CR();
  countdown->run_on=(u8)CR();countdown->halt_changed=(u8)CR();countdown->unknown_07=(u8)CR();
  ship_control_hold(r,countdown);
  control_racer_dump(out,r);assert(fwrite((const u8 *)countdown+1,1,7,out)==7);++calls;
 }
 static const u16 counts[]={0,1,2,7,14,15};
 for(unsigned n=0;n<48;++n){
  for(unsigned i=0;i<15;++i){Racer *r=&racers[i];r->flags_0c=CR();r->previous_control_flags=CR();r->held_pad_buttons=(u16)CR();r->previous_pad_buttons=(u16)CR();r->pressed_pad_buttons=(u16)CR();r->held_pad_kind=(u16)CR();}
  const u16 count=counts[n%6];
  ship_control_latch(racers,count);
  for(unsigned i=0;i<15;++i)control_racer_dump(out,&racers[i]);++calls;
 }
#undef CR
 printf("controller mapping: %u retail/native defaults, decode, hold and latch calls\n",calls);
 return calls;
}
/* 800ff4d8. Full profile/entry and fixed-width ship backing,
 * setup, independent input owners and the complete GTE state are captured.
 * Host-only Ship pointer widening/tail padding are also checked unchanged. */
static unsigned finish_records_cases(FILE *out)
{
 enum { MATRIX=22*4*8, ALIASES=9*8*8, LIMITS=16*10, CASES=MATRIX+ALIASES+LIMITS };
 _Static_assert(sizeof(PlayerProfile)==0x2330&&sizeof(CodeState)==0x3c,"fixed-width record owners");
 _Static_assert(offsetof(Ship,unknown_169)-offsetof(Ship,flags)==0x169-0xe4,"fixed-width ship scalar suffix");
 static const struct {s32 mode;u8 kind;} modes[8]={{1,0},{1,2},{8,2},{8,0},{8,1},{8,3},{0,2},{-1,2}};
 static const u8 pending[8][2]={{0,0},{1,0},{0,1},{1,1},{2,0},{0,0x80},{0xff,3},{7,0xfe}};
 static const struct {s32 current;u32 stored;} limits[16]={
  {0,0},{0,1},{1,0},{123,124},{123,123},{123,122},
  {-1,UINT32_MAX},{-1,UINT32_MAX-1},{INT32_MIN,0x80000001u},{INT32_MIN,0x80000000u},
  {INT32_MIN,0x7fffffffu},{INT32_MAX,0x80000000u},{65534,65535},{65535,65535},
  {65536,65536},{INT32_MAX,UINT32_MAX}};
 static PlayerProfile profile_storage;PlayerProfile *profile=&profile_storage;
 static CodeState entry_storage;CodeState *entry=&entry_storage;
 static ChallengeResult challenge_storage;ChallengeResult *challenge=&challenge_storage;
 u8 lap_storage[4],*laps_by=lap_storage;Gte *live_gte=&gte;
 static PlayerProfile profile_before;
 Ship ships_before[15];RosterEntry setup_before;u8 setup_wire[256],laps_before[4];ChallengeResult challenge_before;
 unsigned calls=0;controller_seed=0x7ec04d8u;
 for(unsigned n=0;n<CASES;++n){
  const unsigned group=n<MATRIX?0:n<MATRIX+ALIASES?1:2;
  const unsigned local=group==0?n:group==1?n-MATRIX:n-MATRIX-ALIASES;
  const unsigned speed=group==0?local/22%4:local%4,track=group==0?local%22:local*7%22;
  const unsigned mode_index=group==0?local/(22*4):local/8%8;
  const unsigned pending_index=group==1?local/8%8:local%8,name_choice=group==1?local%8:local/8%8;
  const s32 index=(s32)(n%15),other=(index+1)%15,third=(index+2)%15;
  const s32 primary=name_choice==0||name_choice==4||name_choice==5||name_choice==7?index:other;
  const s32 secondary=name_choice==1||name_choice==4||name_choice==5||name_choice==6?index:third;
  const s32 tertiary=name_choice==2||name_choice==4||name_choice==6||name_choice==7?index:99;
  const s32 mode=modes[mode_index].mode;const u8 kind=modes[mode_index].kind;
  const u8 laps=(u8)(group==0?n%10:group==1?local/64+1:local%10);
  const unsigned bank=mode==1||(mode==8&&kind==2);
  for(size_t i=0;i<sizeof *profile;++i)((u8 *)profile)[i]=(u8)controller_random();
  for(size_t i=0;i<sizeof *entry;++i)((u8 *)entry)[i]=(u8)controller_random();
  for(size_t i=0;i<sizeof *challenge;++i)((u8 *)challenge)[i]=(u8)controller_random();
  for(unsigned i=0;i<sizeof setup_wire;++i)setup_wire[i]=(u8)controller_random();
  roster_fixture_read(setup,setup_wire);
  for(unsigned i=0;i<4;++i)laps_by[i]=(u8)controller_random();
  setup->track_id=(u8)(track+1);setup->speed_class=(u8)speed;laps_by[speed]=laps;challenge->kind=kind;
  entry->entry.pending[0]=pending[pending_index][0];entry->entry.pending[1]=pending[pending_index][1];
  for(unsigned i=0;i<15;++i){
   memset(&ships[i],(int)(0x31+i),sizeof ships[i]);
   ships[i].handler=NULL;ships[i].section=NULL;ships[i].last_section=NULL;
   for(unsigned j=0;j<5;++j)ships[i].lap_times[j]=70000+(s32)j;
   ships[i].completed_lap_time=70005;ships[i].timer=70006;ships[i].race_time=70007;ships[i].phase0=70008;
  }
  Ship *ship=&ships[index];ship->cls=(u8)(n*73+0x81);
  RecordEntry *total=&profile->records[bank][track][0][speed],*lap=&profile->records[bank][track][1][speed];
  if(group==0){
   ship->race_time=12345;total->time=(u32[]){12344,12345,12346}[n%3];
   ship->lap_times[0]=2345;lap->time=(u32[]){2344,2345,2346}[n/3%3];
  }else if(group==1){
   /* Each of the nine named words is the unique signed minimum. Slot 7
    * is simultaneously the actual total-time owner. */
   const unsigned slot=local/64;const s32 value=local%2?-17:37;
   if(slot<5)ship->lap_times[slot]=value;
   else if(slot==5)ship->completed_lap_time=value;
   else if(slot==6)ship->timer=value;
   else if(slot==7)ship->race_time=value;
   else ship->phase0=value;
   total->time=UINT32_MAX;lap->time=local%2?UINT32_MAX:38;
  }else{
   const s32 value=limits[local/10].current;
   for(unsigned j=0;j<5;++j)ship->lap_times[j]=value;
   ship->completed_lap_time=value;ship->timer=value;ship->race_time=value;ship->phase0=value;
   total->time=limits[local/10].stored;lap->time=limits[local/10].stored;
  }
  gte_reset(live_gte);
  for(unsigned i=0;i<32;++i){gte_write_data(live_gte,i,controller_random());gte_write_ctrl(live_gte,i,controller_random());}
  Gte gte_before;memcpy(&gte_before,live_gte,sizeof gte_before);
  for(unsigned step=0;step<3;++step){
   /* Reuse the resulting pending bits/profile. Equal finishes must not
    * replace time/class/name, but still reselect the entry's packed name.
    * The third finish changes times/class without reinitializing records. */
   char *const names[]={setup->local_p1_name,setup->local_p2_name,setup->remote_p1_name,setup->remote_p2_name};
   for(unsigned choice=0;choice<4;++choice)for(unsigned b=0;b<9;++b)
    names[choice][b]=(char)(n*11+choice*47+b*19+step*61);
   if(step==2){
    for(unsigned j=0;j<5;++j)ship->lap_times[j]=17;
    ship->completed_lap_time=17;ship->timer=17;ship->race_time=23;ship->phase0=17;ship->cls^=0xff;
   }
   memcpy(ships_before,ships,sizeof ships_before);memcpy(&setup_before,setup,sizeof setup_before);
   memcpy(laps_before,laps_by,sizeof laps_before);challenge_before=*challenge;profile_before=*profile;
   const ShipRaceRecords context={.ships=ships,.profile=profile,.entry=entry,.setup=setup,.mode=mode,
    .primary=primary,.secondary=secondary,.third=tertiary,.challenge_kind=challenge->kind,.laps=laps_by[(s8)setup->speed_class]};
   ship_race_records(&context,index);
   assert(memcmp(ships_before,ships,sizeof ships_before)==0&&memcmp(&setup_before,setup,sizeof setup_before)==0);
   assert(memcmp(laps_before,laps_by,sizeof laps_before)==0&&memcmp(&challenge_before,challenge,sizeof *challenge)==0);
   assert(memcmp(&gte_before,live_gte,sizeof gte_before)==0);
   if(step==1)assert(memcmp(&profile_before,profile,sizeof *profile)==0);
   assert(fwrite(profile,sizeof *profile,1,out)==1&&fwrite(entry,sizeof *entry,1,out)==1);
   /* Retail's 0x16c Ship: prefix, three null pointers, scalar suffix.
    * Every host byte including additional ABI padding was checked above. */
   for(unsigned i=0;i<15;++i){
    assert(offsetof(Ship,handler)==0xd8);
    assert(fwrite(&ships[i],0xd8,1,out)==1);word(out,0);word(out,0);word(out,0);
    assert(fwrite(&ships[i].flags,0x16c-0xe4,1,out)==1);
   }
   roster_capture(setup_wire,setup);
   assert(fwrite(setup_wire,sizeof setup_wire,1,out)==1&&fwrite(challenge,sizeof *challenge,1,out)==1&&fwrite(laps_by,4,1,out)==1);
   word(out,(u32)mode);word(out,(u32)primary);word(out,(u32)secondary);word(out,(u32)tertiary);word(out,(u32)index);
   assert(fwrite(live_gte,sizeof *live_gte,1,out)==1);++calls;
  }
 }
 printf("finish records: %u calls (%u track/speed/kind, %u alias/pending/name, %u signed/unsigned-limit sequences)\n",
  calls,MATRIX,ALIASES,LIMITS);
 return calls;
}
/* 801018f0: retain the finish-record stream prefix, then compare the complete
 * real profile owner (including all four overlapping best-record note starts),
 * independent inputs, message backing, relocated note identities and GTE. */
static unsigned progression_awards_cases(FILE *out)
{
 enum { MESSAGES=347, WIDTH=128, CHALLENGES=256, CHAMPIONSHIPS=192, NOOPS=16,
        PERMUTATIONS=2*4*8*8, REWARDS=128, REUSE=64,
        CASES=CHALLENGES+CHAMPIONSHIPS+NOOPS+PERMUTATIONS+REWARDS+REUSE };
 static const u8 grades[]={0,1,2,3,0x80,0xff};
 static const s32 modes[]={0,2,3,4,5,7,9,-1,INT32_MIN,INT32_MAX};
 static u8 messages_before[MESSAGES][WIDTH];
 u8 map[8];u32 order[8];
 static PlayerProfile profile_storage;PlayerProfile *profile=&profile_storage;
 static CodeState entry_storage;CodeState *entry=&entry_storage;
 static u8 message_storage[MESSAGES][WIDTH];u8 (*message_bytes)[WIDTH]=message_storage;
 const u8 *messages[MESSAGES];
 u8 ranges_storage[9],reward_storage[2],special_storage;
 u8 *ranges=ranges_storage,*class_rewards=reward_storage,*special_reward=&special_storage;
 Gte *live_gte=&gte;
 asset_bytes(0x8016dd60,map,sizeof map);asset_bytes(0x8016dd88,order,sizeof order);
 unsigned calls=0;controller_seed=0x18018f0u;
 for(unsigned n=0;n<CASES;++n){
  const unsigned group=n<CHALLENGES?0:n<CHALLENGES+CHAMPIONSHIPS?1:
   n<CHALLENGES+CHAMPIONSHIPS+NOOPS?2:n<CHALLENGES+CHAMPIONSHIPS+NOOPS+PERMUTATIONS?3:
   n<CHALLENGES+CHAMPIONSHIPS+NOOPS+PERMUTATIONS+REWARDS?4:5;
  const unsigned local=n-(group==0?0:group==1?CHALLENGES:group==2?CHALLENGES+CHAMPIONSHIPS:
   group==3?CHALLENGES+CHAMPIONSHIPS+NOOPS:group==4?CHALLENGES+CHAMPIONSHIPS+NOOPS+PERMUTATIONS:
   CHALLENGES+CHAMPIONSHIPS+NOOPS+PERMUTATIONS+REWARDS);
  const s32 mode=group==0?8:group==1?6:group==2?1:modes[local%10];
  u8 *bytes=(u8 *)profile;
  for(size_t i=0;i<sizeof *profile;++i)bytes[i]=(u8)controller_random();
  /* Keep every unreachable byte poisoned while configuring the shared award,
   * unlock and challenge owners, never isolated stand-in flag arrays. */
  memset(bytes+0x1b80,0,0x21b0-0x1b80);
  for(size_t i=0;i<sizeof *entry;++i)((u8 *)entry)[i]=(u8)controller_random();
  entry->medal_index=(u8[]){0,1,2,3,0x80,0xff}[local%6];
  *special_reward=grades[local/3%6];
  class_rewards[0]=grades[local/5%6];class_rewards[1]=grades[local/7%6];
  for(unsigned i=0;i<9;++i)ranges[i]=(u8)controller_random();
  for(unsigned i=0;i<MESSAGES;++i){
   for(unsigned j=0;j<WIDTH;++j)message_bytes[i][j]=(u8)controller_random();
   const unsigned length=i==0x54c/4?47:i==0x560/4?23:i==0x378/4?41:i==0x544/4?57:9;
   for(unsigned j=0;j<length;++j)message_bytes[i][j]=(u8)('A'+(i+j+n)%26);
   message_bytes[i][length]=0;
   messages[i]=message_bytes[i];
  }
  if(group==0){
   for(unsigned cls=0;cls<2;++cls){
    for(unsigned field=0;field<4;++field)for(unsigned i=0;i<8;++i)
     bytes[0x1ee0+cls*32+field*8+i]=grades[(local+i+field+cls)%6];
    /* Include none/either/both new class completions and pre-existing graded
     * completion markers. A nonzero grade is not normalized unless reached. */
    for(unsigned field=0;field<3;++field)
     bytes[0x1ee0+cls*32+field*8+7]=(local&(1u<<cls))?grades[1+local%5]:0;
    bytes[0x1f3b+cls*36]=grades[local/(cls?24:4)%6];
   }
  }else if(group==1){
   for(unsigned field=0;field<3;++field){
    const unsigned variant=(local/8+field)%4;
    ranges[field*3]=(u8)(variant==0?4:variant==1?0:variant==2?2:7);
    ranges[field*3+1]=(u8)(variant==0?3:variant==1?7:variant==2?5:7);
    ranges[field*3+2]=(u8)(variant==0?local%2:variant==1?8:variant==2?4:1);
    for(unsigned cls=0;cls<2;++cls)for(unsigned i=0;i<8;++i)for(unsigned j=0;j<8;++j)
     bytes[0x1f68+cls*256+i*32+field*8+j]=
      j==(local+i+cls)%8?(local%4==0&&i==local/4%8?2:3):grades[(local+i+j)%6];
   }
  }else if(group>=3){
   const unsigned cls=local/(4*8*8)%2,field=local/(8*8)%4,slot=local/8%8,craft=local%8;
   const unsigned track=cls?map[slot]:slot+14;
   for(unsigned speed=0;speed<4;++speed){
    for(unsigned i=0;i<22;++i)bytes[0x1e42+speed*40+i]=grades[(local+i+speed)%6];
    for(unsigned i=0;i<16;++i)bytes[0x1e58+speed*40+i]=grades[(local+i+speed*3)%6];
   }
   bytes[0x1eb8]=bytes[0x1eb9]=grades[local/8%6];
   /* Empty, single, tied-gold, incomplete and complete matrices at every
    * class/speed/track/craft permutation. Full rows of 1/2/nonboolean flags
    * count for notification, but only exact 3 counts for gold progression. */
   const unsigned pattern=local%8;
   if(pattern==2||pattern==6){
    for(unsigned i=0;i<8;++i){
     bytes[0x1e42+field*40+(cls?map[i]:i+14)]=1;
     bytes[0x1e58+field*40+cls*8+i]=1;
    }
   }
   if(pattern>=2){
    const u8 value=(u8[]){3,1,2,0x80,0xff,3}[pattern-2];
    for(unsigned i=0;i<8;++i){const unsigned t=cls?map[i]:i+14;
     for(unsigned j=0;j<8;++j)bytes[0x1b80+t*32+field*8+j]=value;
    }
    if(pattern==7)bytes[0x1b80+track*32+field*8+order[craft]]=0;
   }
   if(pattern==1||pattern==2){
    bytes[0x1b80+track*32+field*8+order[craft]]=3;
    if(pattern==2)bytes[0x1b80+track*32+field*8+order[(craft+1)%8]]=3;
   }
   if(group==4){
    /* Cartesian gating of live special byte, class reward byte, medal and
     * both classes. Full special-speed gold is a real matrix producer state. */
    const unsigned reward_class=local%2;
    memset(bytes+0x1e40,0,0xa0);
    bytes[0x1eb8+reward_class]=1;
    entry->medal_index=(u8)(local/2%4);
    *special_reward=grades[local/32%4];
    class_rewards[0]=class_rewards[1]=grades[local/8%4];
    for(unsigned i=0;i<8;++i){const unsigned t=reward_class?map[i]:i+14;
     bytes[0x1b98+t*32+(i+local)%8]=3;
    }
   }else if(group==5){
    /* Both class completion and highest speed notification are possible in
     * one call. The second/third calls reuse all progression and note data. */
    memset(bytes+0x1e40,0,0xa0);
    for(unsigned c=0;c<2;++c)for(unsigned i=0;i<8;++i){const unsigned t=c?map[i]:i+14;
     bytes[0x1e92+t]=1;bytes[0x1ea8+c*8+i]=1;
     for(unsigned j=0;j<8;++j){
      bytes[0x1b90+t*32+j]=3;
      bytes[0x1b98+t*32+j]=3;
     }
    }
    if(local%4!=0)for(unsigned c=0;c<2;++c)for(unsigned i=0;i<8;++i){const unsigned t=c?map[i]:i+14;
     for(unsigned j=0;j<8;++j)bytes[0x1b80+t*32+local%4*8+j]=grades[1+local%5];
    }
    entry->medal_index=3;*special_reward=0;class_rewards[0]=class_rewards[1]=0;
   }
  }
  memcpy(messages_before,message_bytes,sizeof messages_before);
  u8 ranges_before[9],rewards_before[2];memcpy(ranges_before,ranges,9);memcpy(rewards_before,class_rewards,2);
  gte_reset(live_gte);for(unsigned i=0;i<32;++i){gte_write_data(live_gte,i,controller_random());gte_write_ctrl(live_gte,i,controller_random());}
  Gte gte_before;memcpy(&gte_before,live_gte,sizeof gte_before);
  const u8 initial_shown=grades[local%6];
  ShipResultNotes notes={.shown=initial_shown,.first=local%2?bytes+0x22b7:NULL,
   .second=local%3?bytes+0x22d5:NULL,.third=local%4?bytes+0x22f3:NULL,.fourth=local%5?bytes+0x2311:NULL};
  CodeState entry_before=*entry;
  for(unsigned step=0;step<3;++step){
   const ShipProgressionAwards context={.profile=group==2?NULL:profile,
    .entry=group<3?NULL:entry,.notes=group==1||group==2?NULL:&notes,
    .messages=group==1||group==2?NULL:messages,.class_ranges=group==1?ranges:NULL,
    .special_reward=group<3?NULL:special_reward,.class_rewards=group<3?NULL:class_rewards,.mode=mode};
   ship_progression_awards(&context);
   word(out,notes.shown);
   const u8 *identities[]={notes.first,notes.second,notes.third,notes.fourth};
   for(unsigned i=0;i<4;++i){
    assert(!identities[i]||(identities[i]>=bytes&&identities[i]<bytes+sizeof *profile));
    word(out,identities[i]?SCREEN_PROFILE+(u32)(identities[i]-bytes):0);
   }
   assert(memcmp(&entry_before,entry,sizeof *entry)==0);
   assert(memcmp(messages_before,message_bytes,sizeof messages_before)==0);
   assert(memcmp(ranges_before,ranges,9)==0&&memcmp(rewards_before,class_rewards,2)==0);
   assert(memcmp(&gte_before,live_gte,sizeof gte_before)==0);
   assert(fwrite(profile,sizeof *profile,1,out)==1&&fwrite(entry,sizeof *entry,1,out)==1);
   assert(fwrite(message_bytes,sizeof messages_before,1,out)==1);
   assert(fwrite(ranges,9,1,out)==1&&fwrite(class_rewards,2,1,out)==1);
   word(out,*special_reward);word(out,(u32)mode);assert(fwrite(live_gte,sizeof *live_gte,1,out)==1);++calls;
  }
 }
 printf("progression awards: %u calls (%u challenge, %u championship, %u no-op, %u track/craft permutations, %u reward, %u reused-profile sequences)\n",
  calls,CHALLENGES,CHAMPIONSHIPS,NOOPS,PERMUTATIONS,REWARDS,REUSE);
 return calls;
}
/* Actual scalar owners and their retained neighbors, not separately zeroed
 * stand-ins. Keep the preceding game capture byte-for-byte unchanged. */
static void race_reset_cases(FILE *out)
{
 enum { WINDOW_BYTES=0x180, CHALLENGE_AT=0x80, TALLIES_AT=0xa4,
        PROGRESS_AT=0xc8, SCORE_WORDS=17, CHALLENGES=256, TRACKS=524, ALIASES=32 };
 u8 *window=malloc(WINDOW_BYTES);assert(window);
 u32 score_storage[SCORE_WORDS];u32 *score_words=score_storage;
 u8 settings[256];Gte *live_gte=&gte;
 u8 permutation[8];
 asset_bytes(0x8016dd60,permutation,sizeof permutation);
 u8 expected[WINDOW_BYTES],settings_before[256];u32 expected_scores[SCORE_WORDS];
 controller_seed=0x271c2770u;
 for(unsigned n=0;n<CHALLENGES+TRACKS+ALIASES;++n){
  for(unsigned i=0;i<WINDOW_BYTES;++i)window[i]=(u8)(controller_random()|1);
  for(unsigned i=0;i<SCORE_WORDS;++i)score_words[i]=controller_random()|1u;
  for(unsigned i=0;i<256;++i)settings[i]=(u8)controller_random();
  ChallengeResult *challenge=(ChallengeResult *)(window+CHALLENGE_AT);
  u8 *progress=window+PROGRESS_AT;
  unsigned alias=UINT32_MAX;
  if(n<CHALLENGES){
   challenge->kind=(u8)n;challenge->slot=(u8)(255-n);challenge->result=(u16)(n*257u+1u);
  }else{
   const unsigned at=n-CHALLENGES;
   if(at<512){settings[0x8a]=at<256?0:2;progress[0xa5]=(u8)at;}
   else if(at<520){settings[0x8a]=1;progress[0xa5]=(u8)(at-512);}
   else if(at<TRACKS){
    settings[0x8a]=(u8[]){3,0x7f,0x80,0xff}[at-520];progress[0xa5]=(u8)(at*29);
   }else{
    const unsigned which=at-TRACKS;
    alias=which<15?which:which<30?which+15:which==30?15:29;
    progress[alias]=1;
    progress[0xa5]=which<30?(u8)(which*17+129):3;
   }
  }
  memcpy(expected,window,sizeof expected);memcpy(expected_scores,score_words,sizeof expected_scores);
  memcpy(settings_before,settings,sizeof settings_before);
  gte_reset(live_gte);
  for(unsigned i=0;i<32;++i){gte_write_data(live_gte,i,controller_random());gte_write_ctrl(live_gte,i,controller_random());}
  Gte gte_before;memcpy(&gte_before,live_gte,sizeof gte_before);
  if(n<CHALLENGES){
   memset(expected+CHALLENGE_AT+2,0,15);
   memset(expected+CHALLENGE_AT+offsetof(ChallengeResult,result),0,2);
   memset(expected+TALLIES_AT,0,30);memset(expected_scores+1,0,15*4);
   ship_challenge_reset(challenge,score_words+1,window+TALLIES_AT);
  }else{
   memset(expected+PROGRESS_AT,0,15);memset(expected+PROGRESS_AT+30,0,15);
   const u8 class_byte=alias==UINT32_MAX?settings[0x8a]:expected[PROGRESS_AT+alias];
   const unsigned track=expected[PROGRESS_AT+0xa5];
   expected[PROGRESS_AT+0xa7]=class_byte==0?(u8)(track+14):class_byte==2?(u8)(track+8):
    class_byte==1?permutation[track]:1;
   const RosterEntry roster={.track_group=(int8_t)settings[0x8a]};
   ship_race_progress_reset(progress,alias==UINT32_MAX?&roster.track_group:(const int8_t *)(progress+alias));
  }
  assert(memcmp(expected,window,sizeof expected)==0);
  assert(memcmp(expected_scores,score_words,sizeof expected_scores)==0);
  assert(memcmp(settings_before,settings,sizeof settings_before)==0);
  assert(memcmp(&gte_before,live_gte,sizeof gte_before)==0);
  word(out,n<CHALLENGES?0x8010271c:0x80102770);word(out,alias);
  assert(fwrite(window,WINDOW_BYTES,1,out)==1&&fwrite(score_words,sizeof expected_scores,1,out)==1);
  assert(fwrite(settings,256,1,out)==1&&fwrite(live_gte,sizeof *live_gte,1,out)==1);
 }
 free(window);
 printf("race resets: %u challenge resets, %u progress resets (%u live setup aliases)\n",CHALLENGES,TRACKS+ALIASES,ALIASES);
}
/* Shared vertices make the track reset exercise the real ordered, wrapped
 * deformation writes before clearing the complete weapon/visibility owners. */
static void weapon_lifecycle_cases(FILE *out)
{
 enum { ROWS=33, POINTS=99, FACES=66, WEAPONS=31, ENTRIES=93 };
 Circuit circuit_storage,*track=&circuit_storage;
 TrackPoint point_storage[POINTS],*points=point_storage;
 TrackFace face_storage[FACES],*faces=face_storage;
 Section section_storage[ROWS],*track_sections=section_storage;
 Weapon weapon_storage[WEAPONS],*weapons=weapon_storage;
 SceneNodeEntry entry_storage[ENTRIES],*scene_entries=entry_storage;
 ObjectHeader nodes[ENTRIES];u8 flags[16],*targeted=flags,reservation,*reserved=&reservation;
 Gte *live_gte=&gte;
 const int32_t counts[]={INT32_MIN,-1,0,1,2,7,31,32};
 const int8_t marks[]={INT8_MIN,-1,0,1,2,7,8,20,INT8_MAX};
 Weapon expected_weapons[WEAPONS];SceneNodeEntry expected_entries[ENTRIES];Section expected_sections[ROWS];
 TrackPoint previous_points[POINTS];u8 expected_flags[16];
 controller_seed=0x5b564ca0u;unsigned resets=0,classifications=0;
 for(unsigned pattern=0;pattern<2;++pattern)for(unsigned c=0;c<8;++c)for(unsigned m=0;m<9;++m){
  memset(track,0x57,sizeof *track);track->point_count=POINTS;track->face_count=FACES;track->section_count=counts[c];
  track->points=points;track->faces=faces;track->sections=counts[c]>0?track_sections:NULL;
  Circuit track_before=*track;
  for(unsigned i=0;i<POINTS;++i)points[i]=(TrackPoint){(s32)controller_random(),(s32)(0x7fffff00u+i*19u),(s32)controller_random()};
  memcpy(previous_points,points,sizeof previous_points);
  for(unsigned i=0;i<FACES;++i){
   memset(&faces[i],0x69,sizeof faces[i]);faces[i].flags=(u8)(i%2?0:1);
   for(unsigned k=0;k<4;++k)faces[i].point[k]=(s16)(pattern?(i+k)%6:(i/2*3+k%3));
  }
  TrackFace faces_before[FACES];memcpy(faces_before,faces,sizeof faces_before);
  for(unsigned i=0;i<ROWS;++i){
   track_sections[i]=(Section){.visibility_stamp=controller_random(),.pos={(s32)controller_random(),(s32)controller_random(),(s32)controller_random()},
    .face=(s16)(i*2),.face_count=2,.route=(s16)controller_random(),.flags=(u8)controller_random(),.wave_mark=marks[(i+m)%9]};
   for(unsigned k=0;k<3;++k)track_sections[i].visibility_counts[k]=(s16)controller_random();
   for(unsigned k=0;k<4;++k)track_sections[i].overlap_bounds[k]=(u8)controller_random();
  }
  memcpy(expected_sections,track_sections,sizeof expected_sections);
  for(int32_t i=0;i<counts[c];++i)if(expected_sections[i].wave_mark>0)expected_sections[i].wave_mark=0;
  for(unsigned i=0;i<WEAPONS;++i){
   memset(&weapons[i],(int)(controller_random()|1u),sizeof weapons[i]);
   weapons[i].section=&track_sections[i];
  }
  memcpy(expected_weapons,weapons,sizeof expected_weapons);
  for(unsigned i=0;i<30;++i){expected_weapons[i].life=0;expected_weapons[i].type=0;}
  for(unsigned i=0;i<ENTRIES;++i){
   memset(&scene_entries[i],0x71,sizeof scene_entries[i]);
   scene_entries[i].node=&nodes[i];
  }
  memcpy(expected_entries,scene_entries,sizeof expected_entries);
  for(unsigned i=0;i<92;++i)expected_entries[i].reserved=0;
  for(unsigned i=0;i<16;++i)targeted[i]=(u8)(controller_random()|1u);
  memcpy(expected_flags,targeted,16);memset(expected_flags,0,15);*reserved=(u8)(controller_random()|1u);
  gte_reset(live_gte);for(unsigned i=0;i<32;++i){gte_write_data(live_gte,i,controller_random());gte_write_ctrl(live_gte,i,controller_random());}
  Gte gte_before;memcpy(&gte_before,live_gte,sizeof gte_before);
  CallbackRecord records[WEAPONS];weapon_records_store(records,weapons,WEAPONS);
  ship_track_weapons_reset(track,records,scene_entries,reserved,targeted);
  weapon_records_load(weapons,records,WEAPONS);
  assert(memcmp(&track_before,track,sizeof *track)==0&&memcmp(faces_before,faces,sizeof faces_before)==0);
  assert(memcmp(expected_sections,track_sections,sizeof expected_sections)==0);
  assert(memcmp(expected_weapons,weapons,sizeof expected_weapons)==0&&memcmp(expected_entries,scene_entries,sizeof expected_entries)==0);
  assert(*reserved==0&&memcmp(expected_flags,targeted,16)==0&&memcmp(&gte_before,live_gte,sizeof gte_before)==0);
  for(unsigned i=0;i<POINTS;++i)assert(points[i].vx==previous_points[i].vx&&points[i].vz==previous_points[i].vz);
  word(out,(u32)counts[c]);word(out,pattern);word(out,m);
  assert(fwrite(points,sizeof previous_points,1,out)==1&&fwrite(faces,sizeof faces_before,1,out)==1);
  for(unsigned i=0;i<ROWS;++i){
   word(out,track_sections[i].visibility_stamp);assert(fwrite(track_sections[i].pos,sizeof track_sections[i].pos,1,out)==1);
   assert(fwrite(track_sections[i].visibility_counts,offsetof(Section,wave_mark)+1- offsetof(Section,visibility_counts),1,out)==1);
  }
  for(unsigned i=0;i<WEAPONS;++i){
   assert(fwrite(&weapons[i],offsetof(Weapon,section),1,out)==1);word(out,i);
   assert(fwrite(weapons[i].dir,offsetof(Weapon,retail_hook_bytes)+sizeof weapons[i].retail_hook_bytes- offsetof(Weapon,dir),1,out)==1);
  }
  for(unsigned i=0;i<ENTRIES;++i){word(out,i);word(out,scene_entries[i].reserved);word(out,(u16)scene_entries[i].unknown_06);}
  assert(fwrite(targeted,16,1,out)==1&&fwrite(live_gte,sizeof *live_gte,1,out)==1);word(out,*reserved);++resets;
 }
 /* Every byte type at every live index; unrelated record bytes and full GTE
  * remain untouched, including when the selected life halfword is negative. */
 for(unsigned type=0;type<256;++type){
  for(unsigned i=0;i<30;++i){weapons[i].type=(u8)(type+i);weapons[i].life=(s16[]){INT16_MIN,-1,0,1,INT16_MAX}[i%5];}
  memcpy(expected_weapons,weapons,sizeof expected_weapons);Gte gte_before;memcpy(&gte_before,live_gte,sizeof gte_before);
  for(unsigned i=0;i<30;++i){
   CallbackRecord records[WEAPONS];weapon_records_store(records,weapons,WEAPONS);
   const u32 result=ship_weapon_type_flag((s32)i,records);
   const unsigned selected=weapons[i].type;
   assert(result==(selected==1||selected==2||selected==3||selected==9||selected==10));
   assert(memcmp(expected_weapons,weapons,sizeof expected_weapons)==0&&memcmp(&gte_before,live_gte,sizeof gte_before)==0);
   word(out,i);word(out,selected);word(out,result);++classifications;
  }
 }
 printf("weapon lifecycle: %u track resets, %u type classifications\n",resets,classifications);
}
#ifdef SHIP_LOADING_SCREEN
/* Loading uses this fixture's real display, heap, frame queues and rasterizer.
 * Only the application's voice-completion consumer is fixture-owned: the
 * instruction oracle executes the equivalent MIPS consumer below, including
 * its recursive call to 8014b6fc. No SDK/game callee is replaced. */
#include "sound_state.h"
#include "sound_engine.h"
#include "wipe/spu.h"
enum { LOADING_CONSUMER=0x8008e000u, LOADING_OBSERVATIONS=0x8008f000u,
       LOADING_LABEL=0x8008f100u };
static ShipSoundState loading_sound;
/* Channels and slots in their retail 0x24- and 0x20-byte strides. G stores no
 * channel +0x20 word or slot +0x1d..+0x1f bytes; retail only clears them. */
static void sound_tables_capture(FILE *out,const ShipSoundState *sound)
{
 static const u8 zero[4];
 for(unsigned i=0;i<24;++i){
  assert(fwrite(&sound->channels[i],sizeof sound->channels[i],1,out)==1);
  assert(fwrite(zero,4,1,out)==1);
 }
 for(unsigned i=0;i<24;++i){
  assert(fwrite(&sound->slots[i],offsetof(ShipSoundSlot,pan_second)+1,1,out)==1);
  assert(fwrite(zero,3,1,out)==1);
 }
}
static u32 loading_spu_writes[512][2];
static size_t loading_spu_write_count;
static bool loading_spu_capture;
void __real_spu_write_reg(u32 address,u16 value);
void __wrap_spu_write_reg(u32 address,u16 value)
{
 if(loading_spu_capture){
  assert(loading_spu_write_count<512);
  loading_spu_writes[loading_spu_write_count][0]=address;
  loading_spu_writes[loading_spu_write_count++][1]=value;
 }
 __real_spu_write_reg(address,value);
}
static s32 loading_observations[7];
static unsigned loading_mutation;
static ShipFrame loading_frame;
static ShipResourceRuntime loading_resources;
static ShipFramePresentation loading_presentation;
static ShipLoadingScreen loading_screen;
static CountdownState loading_countdown;
static void loading_completed(void *context,s32 slot)
{
 assert(context==&loading_screen && slot==0);
 ++loading_observations[0];
 loading_observations[1]=loading_screen.active;
 loading_observations[2]=loading_resources.phase;
 assert(loading_screen.active==1);
 ship_loading_screen();
 loading_observations[3]=loading_screen.active;
 loading_observations[4]=loading_resources.phase;
 assert(loading_observations[1]==loading_observations[3] &&
        loading_observations[2]==loading_observations[4]);
 if(loading_mutation==1)loading_resources.phase=24;
 if(loading_mutation==2)loading_resources.loading=0;
}
static void loading_gpu_seed(void)
{
 gpu_set_colour(COLOUR_TRUNCATE);
 gpu_gp0(0x02030201);gpu_gp0(0);gpu_gp0((512u<<16)|1024u);
 /* A 4-bit atlas and its actual sixteen-entry CLUT, outside both framebuffers.
  * Distinct, nonzero texels make omitted glyphs/incorrect UVs visible in VRAM. */
 gpu_gp0(0xa0000000);gpu_gp0(768);gpu_gp0((256u<<16)|64u);
 for(unsigned y=0;y<256;++y)for(unsigned x=0;x<64;x+=2){
  u32 pixels=0;
  for(unsigned nibble=0;nibble<8;++nibble)
   pixels|=(1u+((x*4+nibble+y*3)%15))<<(nibble*4);
  gpu_gp0(pixels);
 }
 gpu_gp0(0xa0000000);gpu_gp0((400u<<16)|960u);gpu_gp0((1u<<16)|16u);
 for(unsigned i=0;i<16;i+=2){
  u16 first=(u16)((i*2)|((31-i)<<5)|((i+7)<<10));
  u16 second=(u16)(((i+1)*2)|((30-i)<<5)|((i+8)<<10));
  gpu_gp0(first|((u32)second<<16));
 }
}
static void loading_sound_prepare(unsigned muted,unsigned reentry)
{
 memset(&loading_sound,0,sizeof loading_sound);
 loading_sound.driver=&ship_sound_spu;
 memset(loading_observations,0,sizeof loading_observations);
 loading_observations[5]=loading_mutation==1?24:-1;
 loading_observations[6]=loading_mutation==2?0:-1;
 loading_sound.reverb.enabled=1;loading_sound.ready=1;
 loading_sound.mute_ticks=5;loading_sound.release_mask=4;
 loading_sound.voice_callbacks_enabled=(u8)reentry;
 for(unsigned i=0;i<2;++i){
  loading_sound.channels[i]=(ShipSoundChannel){.dirty=0x93,.spu_addr=0x2000+i*64,
   .voice_flags=1,.key_on_delay=i?2:0,.vol_left=0x1234,.vol_right=-0x2345,
   .pitch=4096+(s32)i*100,.owner=(s32)i};
  loading_sound.slots[i]=(ShipSoundSlot){.lifetime=i?10:1,
   .flags=i?1:3,.channel0=(s8)i,.channel1=-1};
 }
 spu_reset();
 SpuInit();
 loading_sound.voice_complete=loading_completed;
 loading_sound.voice_complete_context=&loading_screen;
 memset(&loading_countdown,0,sizeof loading_countdown);
 loading_countdown.countdown_phase=(u8)!muted;
 loading_countdown.halt=1;
}
static void loading_sound_capture(FILE *out)
{
 word(out,loading_sound.release_mask);word(out,(u32)loading_sound.mute_ticks);
 sound_tables_capture(out,&loading_sound);
 assert(fwrite(loading_observations,sizeof loading_observations,1,out)==1);
 /* Capture the SDK's complete ordered programming boundary. The reference
  * capture advanced the DSP during PAL waits; this fixture does not.
  * Late ENVX/repeat/key-latch snapshots would compare elapsed DSP duration,
  * not this callback. No registers are masked/reset or
  * replaced: every observed write is forwarded and its exact pair retained. */
 word(out,(u32)loading_spu_write_count);
 assert(fwrite(loading_spu_writes,sizeof loading_spu_writes[0],loading_spu_write_count,out)==loading_spu_write_count);
}
static unsigned loading_cases(FILE *out)
{
 static const u8 label[]="LOAD A1";
 unsigned cases=0;
 display_case(out); /* Existing original/native full display-environment oracle. */
 u8 *arena=malloc(0x300000);assert(arena);
 ship_heap_init(arena,0x300000,main_heap,0x20000);
 loading_frame=(ShipFrame){.renderer=&renderer};assert(ship_frame_bind(&loading_frame)==NULL);
 ship_frame_resize(&loading_frame,(heap_blk *)arena,2);
 Glyph (*fonts)[64]=malloc(4*sizeof *fonts);assert(fonts);
 ShipTextRenderer text={.fonts={fonts[0],fonts[1],fonts[2],fonts[3]},
  .textures=text_table,.texture_base=4};
 loading_presentation=(ShipFramePresentation){.frame=&loading_frame,.display=&display,
  .racers=racers,.racer_count=15,.sound=&loading_sound,.countdown=&loading_countdown};
 OT_TYPE *tables[2]={loading_frame.buffers[0].ot,loading_frame.buffers[1].ot};
 loading_resources=(ShipResourceRuntime){.ordering_tables=tables,.view_count=2};
 u8 statuses[2]={0,0};loading_resources.view_status=statuses;
 loading_screen=(ShipLoadingScreen){.resources=&loading_resources,.presentation=&loading_presentation,
  .text=&text,.label=label,.link_mode=2,.font_override=1};
 assert(ship_loading_bind(&loading_screen)==NULL);
#if UINTPTR_MAX>UINT32_MAX
 assert((uintptr_t)fonts>UINT32_MAX && (uintptr_t)loading_frame.buffers[0].packets>UINT32_MAX);
#endif
 for(unsigned i=0;i<4;++i)text_fonts[i]=fonts[i];
 for(unsigned i=0;i<32;++i)text_table[i]=&texture_records[i];
 for(unsigned font=0;font<4;++font)for(unsigned code=0;code<64;++code)
  text_fonts[font][code]=(Glyph){.u=(s16)(code*3),.v=(s16)(font*32),.width=(s16)(3+code%4)};
 for(unsigned i=0;i<32;++i){
  memset(&texture_records[i],0,sizeof texture_records[i]);
  texture_records[i].palette_x=960;texture_records[i].palette_y=400;
  texture_records[i].pixel_x=768;
 }
 static const s16 phases[]={0,24,48,INT16_MAX,-1,INT16_MIN,7};
 /* 28 ordinary cases, eight nonzero-busy skips, one live phase mutation,
  * one callback-installed resource begin, six direct racer/background draws,
  * and completion changing loading from 1 to 0 before the live wait test. */
 for(unsigned scenario=0;scenario<45;++scenario){
  unsigned page=scenario&1,muted=(scenario>>1)&1,busy=0,begin=0,direct=0;
  s16 phase; s32 loading;
  loading_mutation=0;
  if(scenario<28){phase=phases[scenario/4];loading=(s32)((scenario>>1)&1);}
  else if(scenario<36){phase=(scenario&2)?24:0;loading=(s32)((scenario>>2)&1);busy=(scenario&4)?7:1;}
  else if(scenario==36){phase=0;loading=1;loading_mutation=1;}
  else if(scenario==37){phase=0;loading=1;begin=1;}
  else if(scenario==44){phase=0;loading=1;loading_mutation=2;}
  else {phase=7;loading=(s32)(scenario&1);direct=1;}
  loading_sound_prepare(muted,!busy&&!direct);
  ship_frame_init(&loading_frame);VSyncCallback(ship_frame_vblank);
  for(unsigned i=0;i<2;++i)memset(loading_frame.buffers[i].packets,0xa5,SHIP_FRAME_PACKET_BYTES);
  renderer.packets=loading_frame.buffers[0].packets;renderer.ot=loading_frame.buffers[0].ot;
  text.next=(void *)renderer.packets;text.head=renderer.ot;
  loading_presentation.page=(u16)page;loading_resources.phase=phase;
  loading_resources.loading=begin?0:loading;loading_screen.active=(u8)busy;
  if(begin){ship_resources_begin(&loading_resources,&display,ship_loading_screen);
   assert(loading_resources.callback==ship_loading_screen && loading_resources.loading==1);}
  loading_gpu_seed();
  word(out,scenario);long start=ftell(out);assert(start>=0);capture=out;
  loading_spu_write_count=0;loading_spu_capture=true;
  if(direct){
   s32 index=scenario<40?-1:(s32)((scenario-40)/2);
   static ShipViewport pages[4];
   for(unsigned i=0;i<4;++i)pages[i]=(ShipViewport){.draw=&display.quadrants[i]};
   for(unsigned i=0;i<2;++i){racers[i].drawenv_page_0=&pages[i*2];racers[i].drawenv_page_1=&pages[i*2+1];}
   ship_frame_claim(&loading_frame);ship_frame_color(&loading_frame,31,67,109);
   TILE *tile=(TILE *)renderer.packets;renderer.packets+=sizeof *tile;setTile(tile);
   tile->r0=241;tile->g0=41;tile->b0=73;tile->x0=12;tile->y0=20;tile->w=17;tile->h=11;
   addPrim(&renderer.ot[1072],tile);
   ship_frame_draw(&loading_presentation,index);ship_frame_present(&loading_presentation,&loading_resources.loading);
  }else{
   if(begin)loading_resources.callback();else ship_loading_screen();
  }
  s32 enabled_after_callback=loading_frame.enabled;
  /* Drain real DMA/draw/vblank consumers. Capture no clocks, addresses, SDK
   * stack bytes or ABI-expanded packet padding in the cross-width oracle. */
  DrawSync(0);for(unsigned field=0;field<4;++field)VSync(0);DrawSync(0);
  loading_spu_capture=false;
  capture=NULL;long end=ftell(out);assert(end>=start && (end-start)%4==0);
  word(out,(u32)((end-start)/4));
  bool draws=direct||(!busy&&(phase==0||phase==24));assert((end>start)==draws);
  s32 state[]={loading_resources.phase,loading_screen.active,loading_presentation.page,
   loading_resources.loading,loading_frame.index,loading_frame.head,loading_frame.tail,
   loading_frame.busy,loading_frame.nesting,loading_frame.buffers[0].claimed,loading_frame.buffers[1].claimed};
  s16 expected=busy||direct?phase:loading_mutation==1?25:phase==48?0:(s16)((u16)phase+1u);
  s32 expected_loading=loading_mutation==2?0:loading;
  assert(state[0]==expected && state[1]==(s32)busy);
  assert(state[2]==(s32)(page^(draws&&loading_mutation!=1)));
  assert(state[3]==expected_loading && state[7]==0 && state[8]==0);
  assert(enabled_after_callback==(draws&&expected_loading==0?0:1));
  word(out,(u32)enabled_after_callback);
  assert(fwrite(state,sizeof state,1,out)==1);
  unsigned emitted=0;POLY_FT4 *polygons=NULL;
  if(draws&&!direct){
   polygons=(void *)loading_frame.buffers[loading_frame.index].packets;
   emitted=(unsigned)(((u8 *)text.next-(u8 *)polygons)/sizeof *polygons);
   /* Six non-space label glyphs, plus the actual underscore at phase 24.
    * The live mutation case draws twice; these are its second draw's packets,
    * while the GP0 stream above includes both complete submissions. */
   assert(emitted==6u+(phase==24||loading_mutation==1));
  }
  word(out,emitted);
  for(unsigned i=0;i<emitted;++i)assert(fwrite(&polygons[i].r0,36,1,out)==1);
  loading_sound_capture(out);
  assert(loading_observations[0]==(!busy&&!direct?1:0));
  if(!busy&&!direct){assert(loading_observations[1]==1 && loading_observations[3]==1);
   assert(loading_observations[2]==loading_observations[4]);}
  static u16 pixels[VRAM_W*VRAM_H];static u8 rgb[512*256*3];
  gpu_copy_vram(pixels);
  assert(fwrite(pixels,sizeof pixels,1,out)==1);
  gpu_set_colour(COLOUR_TRUNCATE);gpu_scanout();gpu_copy_display(rgb,512*3);
  assert(fwrite(rgb,sizeof rgb,1,out)==1);++cases;
 }
 ship_frame_reset(&loading_frame);VSyncCallback(NULL);ship_frame_restore_draw(&loading_frame);
 ship_frame_resize(&loading_frame,(heap_blk *)arena,0);
 assert(ship_loading_bind(NULL)==&loading_screen && ship_frame_bind(NULL)==&loading_frame);
 free(fonts);free(arena);ship_heap_init(temp,0x30000,main_heap,0x20000);
 return cases;
}
#include "game_services.inc"
static void startup_cases(FILE *out)
{
 static u8 pixels[32*224*2];
 u8 header[32];rewind(exe);assert(fread(header,sizeof header,1,exe)==1);
 assert(fseek(exe,0x800+0x8003484c-ship_asset_u32(header+0x18),SEEK_SET)==0);
 assert(fread(pixels,sizeof pixels,1,exe)==1);
 arenas();
 ResetGraph(0);
 loading_frame=(ShipFrame){.count=1,.renderer=&renderer};
 loading_frame.buffers[0].ot=display.ot[0];
 assert(ship_frame_bind(&loading_frame)==NULL);
 ship_frame_init(&loading_frame);
 static const s16 blends[]={INT16_MIN,-1,0,1,2,3,INT16_MAX,0x1234};
 for(unsigned scenario=0;scenario<16;++scenario){
  u8 fill=(u8)(scenario*17);memset(main_heap,fill,0x20000);
  ship_heap_reset(main_heap,NULL);
  RECT rectangles[2]={{(s16)(scenario*16),0,320,128},{0,256,320,256}};
  loading_gpu_seed();capture=out;
  ship_movie_clear(rectangles);ship_startup_clear(rectangles);
  ship_startup_palettes(&loading_frame);
  QuadTextureResource *texture=ship_shadow_texture(main_heap,&loading_frame,pixels,blends[scenario%8]);
  DrawSync(0);
  capture=NULL;
  assert((u16)texture->palette_x==(u16)(fill*257u) && texture->palette_y==(u16)(fill*257u));
  assert(texture->palette_width==(u16)(fill*257u) && texture->palette_height==(u16)(fill*257u));
  assert(texture->pixel_x==800 && texture->pixel_y==256 && texture->pixel_width==32 && texture->pixel_height==112);
  assert(fwrite(texture,sizeof *texture,1,out)==1);
  static u16 vram[VRAM_W*VRAM_H];gpu_copy_vram(vram);
  for(unsigned bit=0;bit<4;++bit)for(unsigned i=0;i<16;++i)
   assert(vram[(480+bit)*VRAM_W+800+i]==((i&(1u<<bit))?0x8c63:0));
  for(unsigned i=0;i<32*224;++i)
   assert(vram[(256+i/32)*VRAM_W+800+i%32]==ship_asset_u16(pixels+i*2));
  assert(fwrite(vram,sizeof vram,1,out)==1);
 }
 ship_frame_restore_draw(&loading_frame);assert(ship_frame_bind(NULL)==&loading_frame);
 static ShipSoundSpatial spatial;
 static ShipSoundGeometry sound_geometry;
 static ShipSoundEngine engine;
 Racer *expected=malloc(16*sizeof *expected);assert(expected);
 for(unsigned scenario=0;scenario<32;++scenario){
  arenas();memset(racers,0x31+(int)scenario,16*sizeof *racers);
  memcpy(expected,racers,16*sizeof *racers);
  for(unsigned i=0;i<16;++i)expected[i].held_pad_buttons=expected[i].previous_pad_buttons=expected[i].pressed_pad_buttons=0;
  memset(ships,0,15*sizeof *ships);ships[2].cls=4;ships[9].cls=(scenario&2)?3:4;
  memset(setup,0x5a,sizeof *setup);setup->ship_class_pool[0]=0x17;
  u8 link=(scenario&4)?1:2,active=(u8)((scenario>>3)%3);
  loading_mutation=0;loading_sound_prepare(0,0);
  loading_sound.output_mode=(scenario&1)?2:1;
  for(unsigned i=0;i<128;++i)loading_sound.samples[i]=(ShipSoundSample){.spu_addr=0x2000+i*64,.size=64,.base_pitch=4096};
  memset(&spatial,0x67,sizeof spatial);
  for(unsigned i=0;i<64;++i)spatial.samples[i]=(s32)i;
  u16 texture_count=0xffff,texture_end=(u16)(0x8000+scenario);
  sound_geometry=(ShipSoundGeometry){0};engine=(ShipSoundEngine){.active=active};
  heap_blk *active_heap=temp;
  ShipRaceUnload unload={.temp=temp,.main=main_heap,.active=&active_heap,
   .ships=link==2?ships:NULL,.racers=racers,.setup=link==2?setup:NULL,
   .link_status=link,.primary=2,.secondary=9,.texture_count=&texture_count,.texture_end=&texture_end,
   .sound=&loading_sound,.spatial=&spatial,.geometry=&sound_geometry,.engine=&engine};
  assert(ship_heap_alloc_rear(temp,128));
  loading_spu_write_count=0;loading_spu_capture=true;
  ship_race_unload(&unload);assert(active_heap==main_heap);
  word(out,engine.active);
  loading_spu_capture=false;
  assert(temp->flag==0 && temp->next==NULL && temp->size==0x30000-sizeof *temp);
  assert(texture_count==texture_end && memcmp(expected,racers,16*sizeof *racers)==0);
  assert(setup->ship_class_pool[1]==(link==2 && !(scenario&2)?0x17:0x5a));
  uint8_t wire[256];memset(wire,0x5a,sizeof wire);roster_capture(wire,setup);
  word(out,texture_count);assert(fwrite(wire,sizeof wire,1,out)==1);
  for(unsigned i=0;i<16;++i)racer_head_capture(out,&racers[i],0x34,0x31+(int)scenario);
  assert(fwrite(&spatial,sizeof spatial,1,out)==1);loading_sound_capture(out);
  for(unsigned i=0;i<2;++i){
   word(out,(u16)sound_geometry.tracking[i].changed);word(out,(u16)sound_geometry.tracking[i].camera_mode);
   word(out,sound_geometry.tracking[i].previous_handler!=NULL);
   for(unsigned axis=0;axis<3;++axis)word(out,(u32)sound_geometry.tracking[i].previous_position[axis]);
   word(out,sound_geometry.tracking[i].previous_position_tail);
  }
 }
 free(expected);
 puts("startup/loading: 16 clear/palette/shadow sequences and 32 race unloads");
}
#include "game_startup.inc"
#include "game_frontend_race.inc"
#include "game_pause.inc"
#include "game_race_restart.inc"
#include "game_race_finish.inc"
#include "game_record_name.inc"
#endif
#ifndef SHIP_LOADING_SCREEN
#include "game_markers.inc"
#include "game_prepare.inc"
#include "game_race_awards.inc"
#endif
int main(int argc,char **argv){
#ifdef SHIP_LOADING_SCREEN
 assert(argc==3&&(!strcmp(argv[2],"loading")||!strcmp(argv[2],"restart")||!strcmp(argv[2],"finish")||!strcmp(argv[2],"name")));
#else
 assert(argc==2||(argc==3&&(!strcmp(argv[2],"frames")||!strcmp(argv[2],"markers")||!strcmp(argv[2],"prepare")||!strcmp(argv[2],"awards"))));
#endif
 const char *mode=argc==3?argv[2]:"game";
 const bool full_game=argc==2;
 const bool needs_exe=strcmp(mode,"awards")&&strcmp(mode,"frames")&&strcmp(mode,"finish");
 if(needs_exe){
  const char *required[4]={"files/SCES_028.45"};unsigned wanted=1;
  if(full_game)required[wanted++]="files/WIPEOUTC/TRACKM01.PBP";
#ifdef SHIP_LOADING_SCREEN
  if(!strcmp(mode,"loading"))required[wanted++]="manifest.txt";
#endif
  test_assets_locate(required);
 }
 if(needs_exe&&*test_assets){
  snprintf(executable_path,sizeof executable_path,"%s/files/SCES_028.45",test_assets);
  exe=open_optional_asset(executable_path);
  if(full_game){
   snprintf(track_path,sizeof track_path,"%s/files/WIPEOUTC/TRACKM01.PBP",test_assets);
   track_archive=open_optional_asset(track_path);
  }
#ifdef SHIP_LOADING_SCREEN
  if(!strcmp(mode,"loading")){
   snprintf(manifest_path,sizeof manifest_path,"%s/manifest.txt",test_assets);
   FILE *manifest=open_optional_asset(manifest_path);
   if(manifest){have_manifest=true;assert(fclose(manifest)==0);}
  }
#endif
 }
 bool partial=(needs_exe&&!exe)||(full_game&&!track_archive);
#ifdef SHIP_LOADING_SCREEN
 partial|=*manifest_path&&!have_manifest;
#endif
 initialize();FILE *out=partial?tmpfile():fopen(argv[1],"wb");assert(out);
#ifndef SHIP_LOADING_SCREEN
 if(argc==3&&!strcmp(argv[2],"awards")){
  const unsigned count=race_awards_cases(out);
  finish_capture(out,NULL);
  printf("race awards: %u finish updates; complete profile, entry, note identities and GTE\n",count);
  return 0;
 }
 if(full_game||!strcmp(mode,"prepare"))prepare_cases(out);
 if(!strcmp(mode,"prepare"))return finish_capture(out,exe?NULL:"retail track-path cases");
 if(exe&&(full_game||!strcmp(mode,"markers")))marker_build_cases(out);
 if(!strcmp(mode,"markers"))return finish_capture(out,exe?NULL:"route marker build");
#endif
#ifdef SHIP_LOADING_SCREEN
 if(!strcmp(mode,"name")){
  if(!exe)return finish_capture(out,"record name");
  unsigned count=record_name_cases(out);
  printf("record name: %u visits; editor, pending records, cheats, packet stream and sound\n",count);
  return finish_capture(out,NULL);
 }
 if(!strcmp(mode,"finish")){
  const unsigned count=race_finish_cases(out);
  printf("race finish: %u complete transitions; owners, callbacks, sound and GTE\n",count);
  return finish_capture(out,NULL);
 }
 if(!strcmp(mode,"restart")){
  if(!exe)return finish_capture(out,"race restart");
  unsigned count=race_restart_cases(out);
  printf("race restart: %u complete restarts; game owners and full GTE\n",count);
  return finish_capture(out,NULL);
 }
 if(!strcmp(mode,"loading")){
  startup_service_cases(out);unsigned count=loading_cases(out);
  if(exe){startup_cases(out);startup_asset_cases(out);startup_font_cases(out);}
  frontend_state_cases(out);
  if(exe){frontend_race_cases(out);pause_cases(out);}
  printf("loading screen: %u real callback/frame/text/sound cases; GP0, VRAM, RGB, owner and SPU state captured\n",count);
  return finish_capture(out,partial?(!exe?
   (have_manifest?"executable-backed loading cases":"executable-backed loading cases and disc metadata"):
   "disc metadata cases"):NULL);
 }
#endif
 if(argc==3){
  for(unsigned helpers=0;helpers<2;++helpers)for(unsigned count=1;count<=3;++count)frame_case(out,count,helpers);
  finish_capture(out,NULL);
  puts("frame lifecycle: 108 frame/upload/barrier submissions, including 54 display waits and draw-callback restoration");
  return 0;
 }
 display_case(out);for(unsigned buffer=0;buffer<2;++buffer)for(unsigned count=0;count<=4;++count)texture_case(out,buffer,count);
 for(unsigned viewport=0;viewport<3;++viewport)for(unsigned primary=0;primary<3;++primary)for(unsigned mode=0;mode<2;++mode)for(unsigned participant=0;participant<2;++participant)racer_case(out,viewport,primary,mode,participant);
 watch_visibility_case();
 for(unsigned selector=0;selector<8;++selector)world_case(out,selector,0);
 libc_cases(out);projection_cases(out);
 if(track_archive){index_case(out,0);index_case(out,5);index_case(out,65519);}
 if(exe)progression_cases(out);
 material_cases(out);
 for(unsigned count=1;count<=3;++count)frame_case(out,count,0);
 for(unsigned count=1;count<=3;++count)frame_case(out,count,1);
 unsigned controller_operations=controller_cases(out);
 unsigned text_operations=text_cases(out);
 unsigned corner_operations=corner_cases(out);
 unsigned extended_operations=exe?extended_string_cases(out):0;
 unsigned result_operations=result_cases(out);
 unsigned standings_operations=exe?standings_cases(out):0;
 unsigned screen_operations=exe?standings_screen_cases(out):0;
 unsigned challenge_operations=challenge_cases(out);
 unsigned records_operations=exe?records_cases(out):0;
 unsigned course_operations=course_cases(out);
 unsigned summary_operations=exe?summary_cases(out):0;
 unsigned report_operations=report_cases(out);
 for(unsigned selector=0;selector<8;++selector)world_case(out,selector,1);
 unsigned clone_retextured,clone_queued=clone_draw_cases(out,&clone_retextured);
 unsigned route_billboards,route_queued=route_marker_cases(out,&route_billboards);
 unsigned bird_calls=bird_leaf_cases(out);
 unsigned bird_motion_calls=bird_motion_cases(out);
 for(unsigned selector=0;selector<8;++selector)world_case(out,selector,2);
 bird_scene_cases();
 unsigned bird_model_calls=bird_model_cases(out);
 unsigned bird_place_calls=bird_place_cases(out);
 unsigned bird_setup_calls=bird_setup_cases(out);
 unsigned bird_update_calls=bird_update_cases(out);
 for(unsigned selector=0;selector<8;++selector)world_case(out,selector,3);
 unsigned dispatch_notified,dispatch_calls=weapon_dispatch_cases(out,&dispatch_notified);
 overlay_cases(out);
 timing_cases(out);
 race_rules_cases(out);
 view_proximity_cases(out);
 control_cases(out);
 finish_records_cases(out);
 if(exe){progression_awards_cases(out);race_reset_cases(out);}
 weapon_lifecycle_cases(out);
 if(partial)return finish_capture(out,!exe?
  (track_archive?"executable-backed game cases":"executable-backed game cases and retail texture indices"):
  "retail texture indices");
 assert(fclose(track_archive)==0);
 assert(fclose(out)==0&&fclose(exe)==0);printf("game graphics: display/dither 10 material-bank publications and 36 racer/reset/HUD state/GP0 cases and eight world/model pipelines, eight model-queue notify pipelines plus 1024 viewport projections, packed unlocks, 128 all-kind material updates, libc/RNG and 54 three-buffer frame/upload/barrier submissions plus 54 through the colour/display-wait/draw-restore helpers (54 waits), %u controller-poll operations, %u text-drawer calls, %u HUD corner operations, %u extended text calls, %u race-result calls, %u standings sorts, %u standings screens, %u challenge helpers, %u records screens, %u course selections, %u challenge summaries, %u challenge reports, 256 racer clone draws (%u queued, %u retextured nodes), 516 route marker frames (%u queued, %u billboards), %u bird leaf calls, %u bird motion calls, eight bird draw pipelines, %u bird models, %u bird placements and re-entries, %u bird setups and restarts, %u bird updates and wakes, eight bird projection pipelines, 48 weapon dispatch passes (%u callbacks, %u notifies), pointer=%zu\n",controller_operations,text_operations,corner_operations,extended_operations,result_operations,standings_operations,screen_operations,challenge_operations,records_operations,course_operations,summary_operations,report_operations,clone_queued,clone_retextured,route_queued,route_billboards,bird_calls,bird_motion_calls,bird_model_calls,bird_place_calls,bird_setup_calls,bird_update_calls,dispatch_calls,dispatch_notified,sizeof(void*));return 0;}

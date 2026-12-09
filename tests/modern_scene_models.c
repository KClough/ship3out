/* Actual 801109bc / 800e5ca0 versus native model/texture/event construction. */
#define _POSIX_C_SOURCE 200809L
#include "scene_models.h"
#include "rescue_droid.h"
#include "track_object.h"
#include "frame.h"
#include "event_data.h"
#include <libgpu.h>
#include "resources.h"
#define CURSOR (ship_archive.next)
#include "asset.h"
#include "wipe/gpu.h"
#include "test_assets.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
enum { MAIN_BYTES = 0x8000, WIRE_BYTES = 4096 };
#define LIVE(x) (x)
enum { TEMP_BYTES = 0x200000 };
static ShipTextureStore textures;
static ShipTextureBatch batch;
static ShipAnimationAssets animations;
static ShipSceneModels scene;
/* Retail script24 aliases saved state0; retain that actual owner relationship
 * at native pointer width rather than copying between independent snapshots. */
static EventScript scripts[49];
static ShipAnimationCopy copies[25];
static QuadTextureResource *texture_table[512];
static u8 *images[512];
static ShipModelWireOwner owners[512];
static ObjectHeader *objects[4];
static s16 model_count;
static heap_blk *temp, *main_heap;
static TransformObject *parent;
static u8 *wire, *setup;
static FILE *capture;
static u8 stride[12] = {0,12,24,12,24,20,28,24,36,0,14,14};
static void *host(const void *p) { return (void *)p; }
void __real_gpu_gp0(uint32_t);
void __wrap_gpu_gp0(uint32_t word)
{ if (capture) assert(fwrite(&word,4,1,capture)==1); __real_gpu_gp0(word); }
static u8 *exe_image;
static size_t exe_size;
static void initialize(void)
{
    FILE *file=test_asset_open("files/SCES_028.45");
    assert(fseek(file,0,SEEK_END)==0); exe_size=(size_t)ftell(file); rewind(file);
    exe_image=malloc(exe_size); assert(exe_image&&fread(exe_image,exe_size,1,file)==1&&fclose(file)==0);
    temp=malloc(TEMP_BYTES); main_heap=malloc(MAIN_BYTES); wire=malloc(WIRE_BYTES);
    parent=malloc(sizeof *parent); setup=malloc(6); assert(temp&&main_heap&&wire&&parent&&setup);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)temp>UINT32_MAX && (uintptr_t)parent>UINT32_MAX);
#endif
    ResetGraph(0);
    /* The guest branch's fixture registers the game's queue completion as the
     * draw callback; the native upload barrier waits on the same retirement. */
    static ShipFrame frame = {.head = 1};
    ship_frame_bind(&frame);
    DrawSyncCallback(ship_frame_complete);
}
static void arenas(unsigned mirror, unsigned track)
{
    memset(temp,0,TEMP_BYTES); memset(main_heap,0,MAIN_BYTES); memset(parent,0x23,sizeof *parent);
    memset(setup,0,6); setup[5]=track;
    ship_heap_init(temp,TEMP_BYTES,main_heap,MAIN_BYTES);
    memset(&textures,0,sizeof textures); memset(texture_table,0,sizeof texture_table);
    textures.textures=texture_table; textures.capacity=512; textures.count=7;
    textures.current_a=textures.current_b=-1; textures.mirror=mirror;
    batch=(ShipTextureBatch){.images=images,.capacity=512};
    memset(scripts,0x5c,sizeof scripts);
    for(unsigned i=0;i<25;++i)copies[i]=(ShipAnimationCopy){.state=&scripts[24+i]};
    animations=(ShipAnimationAssets){.scripts=scripts,.capacity=25,.copies=copies,.copy_capacity=25,
        .track_index=track,.recolour={119,200,87}};
    scene=(ShipSceneModels){.textures=&textures,.batch=&batch,.animations=&animations,
        .owners=owners,.owner_capacity=512}; memset(&scene.root,0x5c,sizeof scene.root);
    model_count=0;
    LIVE(texture_palette_cursor_x)=960; LIVE(texture_palette_cursor_y)=480; LIVE(texture_pixels_cursor_x)=512; LIVE(texture_pixels_cursor_y)=0;
}
static void matrix(FILE *out,const MATRIX *m)
{
    for(unsigned i=0;i<3;++i) assert(fwrite(m->m[i],2,3,out)==3);
    assert(fwrite(m->t,4,3,out)==3);
}
static void snapshot_object(FILE *out,ObjectHeader *object,unsigned embedded,unsigned shared_root)
{
    assert(fwrite(&object->list,24,1,out)==1);
    if(embedded) {
        TransformObject *node=host(object->transform); assert(node);
        assert(node->parent==parent);
        assert(fwrite(node,68,1,out)==1&&fwrite(&node->unknown_48,8,1,out)==1);
    } else {
        assert(fwrite(object+1,12,1,out)==1);
        if(shared_root) {
            assert(object->transform==&scene.root);
        }
    }
    assert(fwrite(host(object->list.table),((object->list.vertex_count+2)&~1u)*6,1,out)==1);
    const u8 *record=host(object->list.records);
    for(s32 i=0;i<object->list.count;++i) {
        assert(record[0]<12&&stride[record[0]]); assert(fwrite(record,stride[record[0]],1,out)==1);
        record+=stride[record[0]];
    }
}
static void snapshot_animations(FILE *out,unsigned copies_count,const u8 *source)
{
    s16 count=animations.count,base=animations.texture_base; s32 timer=animations.timer;
    u8 status[2]={event_updates_active,animations.pending}; EventScript *live=scripts;
    assert(animations.copy_count==copies_count);
    assert(fwrite(&count,2,1,out)==1&&fwrite(&base,2,1,out)==1&&fwrite(&timer,4,1,out)==1&&fwrite(status,2,1,out)==1);
    for(s32 i=0;i<count;++i) {
        EventScript *script=&live[i]; ObjectHeader *object=host(script->obj); snapshot_object(out,object,1,0);
        assert(fwrite(&script->flags,1,1,out)==1&&fwrite(&script->unknown_70,4,1,out)==1); matrix(out,&script->base);
        assert(fwrite(script->active,12,1,out)==1&&fwrite(script->pos,12,1,out)==1&&fwrite(script->counter,6,1,out)==1);
        assert(fwrite(script->last,24,1,out)==1&&fwrite(script->pending,6,1,out)==1);
        for(unsigned channel=0;channel<6;++channel) if(script->active[channel]) {
            const u8 *stream=host(script->stream[channel]); u32 offset=(u32)(stream-source);
            assert(fwrite(&offset,4,1,out)==1&&fwrite(stream,script->active[channel],1,out)==1);
        }
    }
    for(unsigned i=0;i<copies_count;++i) {
        EventScript *copy=copies[i].state; assert(copy==&scripts[24+i]);
        assert(fwrite(&copy->last[0],4,1,out)==1); snapshot_object(out,host(copy->obj),1,0);
        matrix(out,&copy->matrix[0]); matrix(out,&copy->matrix[1]); matrix(out,&copy->base);
    }
}
static void real_scene(FILE *out,unsigned mirror,unsigned previous,const char *path,unsigned track,unsigned event_count)
{
    arenas(mirror,track);
    FILE *file=test_asset_open(path);
    assert(fseek(file,0,SEEK_END)==0); u32 bytes=(u32)ftell(file); rewind(file);
    assert(bytes<=TEMP_BYTES);
    assert(fread(temp,bytes,1,file)==1&&fclose(file)==0);
    u32 boundary=(bytes+_Alignof(heap_blk)-1)&~(_Alignof(heap_blk)-1);
    ship_heap_reset(temp,(u8 *)temp+boundary);
    ship_archive_view(temp,(u8 *)temp+0x58,ship_asset_u32((u8 *)temp+0x50),11);
    if(previous) {
        TrackObject *prior=(TrackObject *)wire; memset(prior,0,sizeof *prior+12);
        ObjectHeader *header=(ObjectHeader *)prior; memcpy(header->list.name,"PRIOR",5);
        header->list.table=(VariableRecordTableEntry *)(prior+1); objects[0]=header; model_count=1;
        s16 *points=(s16 *)(prior+1); points[0]=-32768; points[4]=513;
    }
    capture=out;
    ObjectHeader *first=ship_scene_load_models(&scene,objects,4,&model_count,parent);
    s16 count=model_count,texture_count=textures.count; const u8 *source=animations.source;
    u32 owner_count=scene.owner_count; TransformObject *root=&scene.root;
    capture=NULL; assert(count==(s16)(previous+1)&&CURSOR==8);
    assert(fwrite(&count,2,1,out)==1&&fwrite(&texture_count,2,1,out)==1&&fwrite(&owner_count,4,1,out)==1);
    for(s32 i=0;i<count;++i) for(ObjectHeader *object=host((void *)(uintptr_t)objects[i]);object;object=host(object->next)) snapshot_object(out,object,0,1);
    unsigned index=0;
    for(ObjectHeader *object=first;object;object=host(object->next),++index) {
        u32 offset=owners[index].wire_offset; assert(owners[index].object==object);
        assert(fwrite(&offset,4,1,out)==1);
    }
    assert(index==owner_count);
    assert(fwrite(root,68,1,out)==1&&fwrite(&root->unknown_48,8,1,out)==1);
    assert(animations.count==(s16)event_count);
    if(event_count>24){assert(&scripts[24]==copies[0].state);assert(copies[0].state->obj==scripts[24].obj);}
    snapshot_animations(out,event_count,source);
}

static void be16(u8 *p,u16 v) { p[0]=v>>8;p[1]=v; }
static void be32(u8 *p,u32 v) { p[0]=v>>24;p[1]=v>>16;p[2]=v>>8;p[3]=v; }
static unsigned append_object(unsigned at,unsigned second,unsigned balanced)
{
    static const u8 kinds[]={1,2,3,4,5,6,7,8,10,11,8};
    assert(at<=WIRE_BYTES-512); /* Object header, transform, vertices and all records. */
    memcpy(wire+at,"OBJC",4); at+=4;
    u8 *header=wire+at; memcpy(header,second?"SECOND_OBJECT":"CURLYSTART",second?13:10);
    header[16]=1;header[17]=0x59;unsigned count=second?1:10+balanced;be16(header+18,count);
    be32(header+20,0xf1223344);at+=40;
    for(unsigned i=0;i<9;++i) { be16(wire+at+i*2,0x1000-i*0x135);be16(wire+at+32+i*2,0xa120+i*7); }
    be32(wire+at+20,0x80000000);be32(wire+at+24,0x12345678);be32(wire+at+28,0xffff0102);
    be32(wire+at+52,0x7fffffff);be32(wire+at+56,0xc1234567);be32(wire+at+60,0x12345678);
    be16(wire+at+64,0x8123);ship_asset_put32(wire+at+68,0xfedcba98);at+=80;
    for(unsigned i=0;i<6;++i) be16(wire+at+i*2,(u16)(i*913-30000));
    at+=12;
    for(unsigned k=0;k<count;++k) {
        unsigned kind=second?1:kinds[k];u8 *record=wire+at;
        for(unsigned i=0;i<stride[kind];++i)record[i]=i*13+k*7;
        record[0]=kind;record[1]=0x1c|(k&3);
        if(kind==2||kind==4||kind==6||kind==8)be16(record+(kind==6?10:2),k==10?3:2);
        if(kind==10||kind==11)for(unsigned i=2;i<=8;i+=2)be16(record+i,i*519);
        at+=stride[kind];
    }
    return at;
}
static void synthetic_scene(FILE *out,unsigned mirror,unsigned track,unsigned balanced,unsigned child,unsigned keep)
{
    arenas(mirror,track);memset(wire,0,WIRE_BYTES);
    static QuadTextureResource descriptors[32];QuadTextureResource *data=descriptors;
    textures.count=32;textures.current_a=2;textures.current_b=3;
    for(unsigned i=0;i<32;++i) {
        memset(&data[i],0,sizeof data[i]);data[i].header.component_1_or_tpage=i==2?0x120:i==3?0x124:32+i;
        data[i].header.component_2_or_clut=0x1234+i;ship_asset_put16(data[i].u_top_left,0x123+i);
        ship_asset_put16(data[i].v_top_left,0xffec+i);
        texture_table[i]=&data[i];
    }
    unsigned at=append_object(0,0,balanced);
    for(unsigned i=0;i<8;++i) { memcpy(wire+at,"ANIM",4);be32(wire+at+4,4);at+=8;memset(wire+at,17+i,4);at+=4; }
    if(child) {memcpy(wire+at,"CHLDSIBL",8);at+=8;}
    at=append_object(at,1,0);
    for(unsigned i=0;i<2;++i) {memcpy(wire+at,"ANIM",4);be32(wire+at+4,4);at+=8;memset(wire+at,91+i,4);at+=4;}
assert(at<=WIRE_BYTES);
    ship_animations_load(&animations,&textures,ship_temp_heap,wire,NULL,at,parent,0,keep);
    snapshot_animations(out,keep?2:0,wire);
}

/* Rescue droid load 800f0428 with the retail EXE's bank (8003804c) and
 * size-prefixed model (80053010): texture base, unpacked bank uploads and
 * the one-script decode through the shared animation state. */
static const u8 *exe_bytes(u32 address,u32 size)
{
    const u32 load=ship_asset_u32(exe_image+0x18),text=ship_asset_u32(exe_image+0x1c);
    assert(address>=load&&address+size<=load+text); return exe_image+0x800+(address-load);
}
static void droid_load_case(FILE *out,unsigned mirror,unsigned track,s16 count)
{
    arenas(mirror,track);
    const u8 *bank=exe_bytes(0x8003804c,4248),*model=exe_bytes(0x80053010,3512);
    assert(ship_asset_u32(model)==3508);
    capture=out;
    static EventScript script; memset(&script,0x5c,sizeof script);
    textures.count=count; u16 base=0xffff;
    ship_droid_load(&textures,&batch,&animations,&script,bank,model,parent,&base);
    assert(animations.scripts==scripts&&animations.capacity==25);
    s16 texture_count=textures.count,event_count=animations.count,event_base=animations.texture_base;
    s32 timer=animations.timer; u8 status[2]={event_updates_active,animations.pending};
    const u8 *source=animations.source;
    capture=NULL;
    assert(base==(u16)count&&texture_count>count&&event_count==1);
    assert(fwrite(&base,2,1,out)==1&&fwrite(&texture_count,2,1,out)==1&&fwrite(&event_count,2,1,out)==1);
    assert(fwrite(&event_base,2,1,out)==1&&fwrite(&timer,4,1,out)==1&&fwrite(status,2,1,out)==1);
    for(s16 i=count;i<texture_count;++i){
        const QuadTextureResource *t=texture_table[i];
        assert(t&&fwrite(t,sizeof *t,1,out)==1);
    }
    snapshot_object(out,host(script.obj),1,0);
    assert(fwrite(&script.flags,4,1,out)==1&&fwrite(&script.unknown_70,4,1,out)==1); matrix(out,&script.base);
    matrix(out,&script.matrix[0]); matrix(out,&script.matrix[1]);
    assert(fwrite(script.active,12,1,out)==1&&fwrite(script.pos,12,1,out)==1&&fwrite(script.counter,8,1,out)==1);
    assert(fwrite(script.last,24,1,out)==1&&fwrite(script.pending,8,1,out)==1);
    for(unsigned channel=0;channel<6;++channel) if(script.active[channel]) {
        const u8 *stream=host(script.stream[channel]); u32 offset=(u32)(stream-source);
        assert(fwrite(&offset,4,1,out)==1&&fwrite(stream,script.active[channel],1,out)==1);
    }
}
int main(int argc,char **argv)
{
    test_assets_require("check-modern-scene-models",(const char *const[]){"files/SCES_028.45","files/WIPEOUT3/TRACKM01.PBP","files/WIPEOUT3/TRACKS0L.PBP",NULL});
    assert(argc==2); initialize(); FILE *out=fopen(argv[1],"wb"); assert(out);
    for(unsigned mirror=0;mirror<2;++mirror) for(unsigned previous=0;previous<2;++previous){
        real_scene(out,mirror,previous,"files/WIPEOUT3/TRACKM01.PBP",1,9);
        real_scene(out,mirror,previous,"files/WIPEOUT3/TRACKS0L.PBP",15,25);
    }
    for(unsigned mirror=0;mirror<2;++mirror) for(unsigned track=0;track<2;++track)
        for(unsigned balanced=0;balanced<2;++balanced) for(unsigned child=0;child<2;++child)
            for(unsigned keep=0;keep<2;++keep) synthetic_scene(out,mirror,track?6:1,balanced,child,keep);
    unsigned droid_loads=0;
    for(unsigned mirror=0;mirror<2;++mirror) for(unsigned track=0;track<2;++track)
        for(unsigned c=0;c<3;++c,++droid_loads) droid_load_case(out,mirror,track?15:1,(s16[]){7,32,200}[c]);
    assert(fclose(out)==0);
    free(temp);free(main_heap);free(wire);free(parent);free(setup);
    free(exe_image);
    printf("rescue droid load: %u retail-bank/model loads (texture base, uploads, script decode)\n",droid_loads);
    printf("scene models: 8 real loaders including track15 overlapping states plus 32 all-kind/UV/material/channel/child/copy cases, pointer=%zu\n",sizeof(void *));
    return 0;
}

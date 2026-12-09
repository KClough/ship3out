/* Actual 801109bc / 800e5ca0 versus native model/texture/event construction. */
#define _POSIX_C_SOURCE 200809L
#include "scene_models.h"
#include "circuit_resources.h"
#include "billboards.h"
#include "render_resources.h"
#include "track_object.h"
#include "track.h"
#include "face_slot.h"
#include "lap_slot.h"
#include "frame.h"
#include "event_data.h"
#include "test_assets.h"
#include <libgpu.h>
#include "resources.h"
#define CURSOR (ship_archive.next)
#include "asset.h"
#include "wipe/gpu.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define LIVE(x) (x)
enum { TEMP_BYTES = 0x200000 };
static ShipTextureStore textures;
static ShipTextureBatch batch;
static ShipAnimationAssets animations;
static ShipSceneModels scene;
static ShipCircuitResources resources;
static FaceSlot face_slots[24];
static LapSlot lap_slots[512];
static EventScript scripts[16];
static ShipAnimationCopy copies[16];
static EventScript saved_states[16];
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
static void initialize(void)
{
    temp=malloc(TEMP_BYTES); main_heap=malloc(0x200000); wire=malloc(0x10000);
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
    memset(temp,0,TEMP_BYTES);
    memset(main_heap,0,0x200000);
    memset(parent,0x23,sizeof *parent);
    memset(setup,0,6); setup[5]=track;
    ship_heap_init(temp,TEMP_BYTES,main_heap,0x200000);
    memset(&textures,0,sizeof textures); memset(texture_table,0,sizeof texture_table);
    textures.textures=texture_table; textures.capacity=512; textures.count=7;
    textures.current_a=textures.current_b=-1; textures.mirror=mirror;
    batch=(ShipTextureBatch){.images=images,.capacity=512};
    memset(scripts,0x5c,sizeof scripts); memset(saved_states,0x5c,sizeof saved_states);
    for(unsigned i=0;i<16;++i)copies[i]=(ShipAnimationCopy){.state=&saved_states[i]};
    animations=(ShipAnimationAssets){.scripts=scripts,.capacity=16,.copies=copies,.copy_capacity=16,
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
        EventScript *copy=copies[i].state; assert(copy->last[0]==(s32)copies[i].wire_bytes);
        assert(fwrite(&copy->last[0],4,1,out)==1); snapshot_object(out,host(copy->obj),1,0);
        matrix(out,&copy->matrix[0]); matrix(out,&copy->matrix[1]); matrix(out,&copy->base);
    }
}
static void real_scene(FILE *out,unsigned mirror,unsigned previous)
{
    arenas(mirror,1);
    FILE *file=test_asset_open("files/WIPEOUT3/TRACKM01.PBP");
    assert(fseek(file,0,SEEK_END)==0); u32 bytes=(u32)ftell(file); rewind(file);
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
    snapshot_animations(out,9,source);
}


static s32 section_index(Circuit *c,const Section *s) {
 return s?(s32)(s-c->sections):-1;
}
static void word(FILE *out,u32 value){assert(fwrite(&value,4,1,out)==1);}
static void circuit_case(FILE *out,unsigned mirror,unsigned selected) {
 real_scene(out,mirror,0);
 memset(&resources,0,sizeof resources);memset(lap_slots,0x5c,sizeof lap_slots);memset(face_slots,0x5c,sizeof face_slots);
 ship_circuit_load_visibility(&resources);ship_circuit_load_points(&resources,mirror);ship_circuit_load_faces(&resources,mirror);
 ship_circuit_load_sections(&resources,mirror);ship_circuit_load_triangles(&resources);ship_circuit_face_slots(&resources,face_slots,selected);
 ship_circuit_fix_visibility(&resources);ship_circuit_fix_triangles(&resources,&scene,7);
 ship_circuit_objects(&resources,(TrackObject *)objects[0]);
 Circuit *c=&resources.circuit;
 /* Both branches exercise only marker-free route indexing. Gameplay marker
  * construction is not implemented by ship_circuit_number_routes. */
 u8 flags[2048];assert(c->face_count<2048);
 for(s32 i=0;i<c->face_count;++i){flags[i]=c->faces[i].flags;c->faces[i].flags&=1;}
 ship_circuit_number_routes(&resources);
 for(s32 i=0;i<c->face_count;++i)c->faces[i].flags=flags[i];
 ship_circuit_laps(&resources,lap_slots,512,resources.route_count,17);
 FaceSlot *slots=face_slots;LapSlot *laps=lap_slots;
 s32 object_count=resources.object_count;TrackObject **object_table=resources.objects;
 s16 length=resources.lap_length;s32 origin=resources.origin_route;
 word(out,c->point_count);word(out,c->face_count);word(out,c->section_count);
 assert(fwrite(host(c->points),12,c->point_count,out)==(u32)c->point_count&&fwrite(host(c->faces),24,c->face_count,out)==(u32)c->face_count);
 assert(fwrite(slots,6,24,out)==24&&fwrite(laps,sizeof *laps,c->section_count,out)==(u32)c->section_count);word(out,(u16)length);word(out,origin);word(out,object_count);
 TrackObject *first=host((void *)(uintptr_t)objects[0]);
 for(s32 i=0;i<object_count;++i){TrackObject *object=host((void *)(uintptr_t)object_table[i]);assert(object==first);first=host(first->next);}
 for(s32 i=0;i<c->section_count;++i){Section *s=&((Section *)host(c->sections))[i];
 word(out,s->visibility_stamp);word(out,section_index(c,s->branch));word(out,section_index(c,s->prev));word(out,section_index(c,s->next));
 assert(fwrite(s->pos,4,3,out)==3&&fwrite(s->visibility_counts,2,3,out)==3);word(out,s->object_count);word(out,s->face);word(out,s->face_count);word(out,s->route);assert(fwrite(&s->flags,6,1,out)==1);
 assert(fwrite(host(s->objects),2,s->object_count,out)==(u16)s->object_count);
 for(unsigned d=0;d<3;++d)assert(fwrite(host(s->visibility_lists[d]),2,s->visibility_counts[d],out)==(u16)s->visibility_counts[d]);
 ShipCircuitBatch *batch=&resources.batches[i];word(out,batch->count);
 for(u32 j=0;j<batch->count;++j){ShipCircuitTriangle *entry=&batch->triangles[j];ShipRenderTriangle *t=&entry->triangle;word(out,entry->owner_offset);word(out,t->flags);
 for(unsigned k=0;k<3;++k)word(out,t->point[k]-(const ShipTrackPoint *)c->points);
 assert(fwrite(&t->color[0],3,1,out)==1);unsigned kind=t->flags>>6;if(kind&2){assert(fwrite(&t->color[1],3,1,out)==1&&fwrite(&t->color[2],3,1,out)==1);}
 if(kind&1){word(out,t->texture);assert(fwrite(t->uv,2,3,out)==3);}}
 }
}
static void routes_case(FILE *out,unsigned mode,unsigned view) {
 u8 wire[0x800],entries[4*0xe8];Circuit *c=&resources.circuit;
 u8 *table=wire+offsetof(CircuitConfigWire,routes);
 memset(wire,0xcc,0x800);ship_asset_put32(wire+4,view);ship_asset_put32(wire+0x24,0x700/4);
 for(unsigned i=0;i<CIRCUIT_ROUTE_COUNT;++i){u8 *p=table+i*sizeof(CircuitRouteWire);s32 a=i%3==0?-1:(s32)(i*11)%c->section_count,b=i%5==0?-1:(s32)(i*19)%c->section_count;
 ship_asset_put32(p,a);ship_asset_put32(p+4,b);
 ship_asset_put32(p+offsetof(CircuitRouteWire,mode),i%2);
 ship_asset_put32(p+offsetof(CircuitRouteWire,entry_number),i%2?-1:2);
 ship_asset_put32(p+offsetof(CircuitRouteWire,entry_number)+4,1);}
 ship_asset_put16(wire+offsetof(CircuitConfigWire,start_route),17);
 ShipCircuitRoutes routes={.wire=wire,.bytes=sizeof wire,.entries=entries,.entry_count=4};ship_circuit_routes(&routes,c,mode);
 word(out,routes.entry_index?(u32)(routes.entry_index-wire):UINT32_MAX);word(out,routes.entry?(u32)((routes.entry-entries)/0xe8):UINT32_MAX);
 word(out,ship_asset_u32(wire+8));word(out,ship_asset_u32(wire+0x70c));
 for(unsigned i=0;i<CIRCUIT_ROUTE_COUNT;++i){u8 *p=table+i*sizeof(CircuitRouteWire);word(out,ship_asset_u32(p));word(out,ship_asset_u32(p+4));
 for(unsigned j=0;j<2;++j){s32 route=(s32)ship_asset_u32(p+j*4);
 Section *section=routes.routes[i][j];word(out,route<0?UINT32_MAX:(u32)section_index(c,section));
 }}
 /* Native section pointers have separate owners, including the initial pair. */
 for(size_t off=offsetof(CircuitConfigWire,unknown_660);off<offsetof(CircuitConfigWire,start_route);++off)
     assert(wire[off]==0xcc);
 word(out,section_index(c,routes.start));word(out,section_index(c,routes.current));
}

static void billboard_case(FILE *out, const char *archive, u32 count, unsigned mirror)
{
    arenas(mirror,1);
    u8 *base=(u8 *)temp; u32 bytes;
    if(archive) {
        FILE *file=fopen(archive,"rb");assert(file&&fseek(file,0,SEEK_END)==0);
        bytes=ftell(file);rewind(file);assert(bytes<TEMP_BYTES&&fread(base,bytes,1,file)==1&&fclose(file)==0);
    } else {
        bytes=0x100+4+count*28;ship_asset_put32(base+0x50,1);
        ship_asset_put32(base+0x58,0x100);ship_asset_put32(base+0x5c,4+count*28);ship_asset_put32(base+0x60,4+count*28);
        u8 *p=base+0x100;p[0]=count>>24;p[1]=count>>16;p[2]=count>>8;p[3]=count;
        for(u32 i=0;i<count;++i){for(unsigned j=0;j<28;++j)p[4+i*28+j]=(i*17+j*23)&255;
            s32 xyz[3]={(s32)i*30-1000,-(s32)i*70,(s32)i*20+200};
            for(unsigned axis=0;axis<3;++axis)for(unsigned byte=0;byte<4;++byte)
                p[4+i*28+axis*4+byte]=(u32)xyz[axis]>>(24-byte*8);
        }
    }
    u32 boundary=(bytes+_Alignof(heap_blk)-1)&~(_Alignof(heap_blk)-1);
    ship_heap_reset(temp,base+boundary);ship_archive_view(base,base+0x58,ship_asset_u32(base+0x50),archive?12:0);
    ShipBillboards billboards={0};ship_billboards_load(&billboards,&textures);
    QuadRecord *records=billboards.records;s16 loaded=billboards.loaded;
    assert(billboards.capacity>=(size_t)loaded+64);word(out,(u16)billboards.loaded_texture_base);
    word(out,loaded);word(out,CURSOR);
    for(s32 i=0;i<loaded+64;++i)assert(fwrite(&records[i],24,1,out)==1);
    Section *sections=(Section *)wire;TrackObject *object=(TrackObject *)(wire+0x400);
    TrackObject **table=(TrackObject **)(wire+0x1000);
    s16 (*indices)[2]=(s16 (*)[2])(wire+0x1100);
    Circuit *c=(Circuit *)(wire+0x1200);memset(c,0,sizeof *c);memset(sections,0,3*sizeof *sections);
    memset(object,0,6*sizeof *object);
    for(unsigned i=0;i<3;++i){sections[i].object_count=2;indices[i][0]=i*2;indices[i][1]=i*2+1;
        sections[i].pos[0]=i*1300-1300;sections[i].pos[1]=i*400;sections[i].pos[2]=i*500-400;
        sections[i].objects=indices[i];
    }
    for(unsigned i=0;i<6;++i){object[i].x=i*700-1700;object[i].y=i*1600-2000;object[i].z=i*200-300;
        table[i]=&object[i];
    }
    c->sections=sections;c->section_count=3;ShipCircuitResources owners={.circuit=*c,.objects=table,.object_count=6};
    Gte gte={0};ship_billboards_bind(&billboards,&owners,&gte);
    for(s32 i=0;i<loaded;++i){const TrackObject *owner=records[i].owner;assert(owner>=object&&owner<object+6);word(out,owner-object);}
    /* Compare SQR0 register effects, not only which section won. */
    for(unsigned i=9;i<=11;++i){
        word(out,gte_read_data(&gte,i));
    }
    for(unsigned i=25;i<=27;++i){
        word(out,gte_read_data(&gte,i));
    }
    /* Empty loads have no GTE effects; the state above starts identical. */
    for(unsigned i=0;i<64;++i){memset(&records[loaded+i],0,sizeof *records);if(i%9==4)records[loaded+i].flags=2;}
    s32 *position=(s32 *)(wire+0x1800);u8 *rgb=wire+0x1820;rgb[0]=127;rgb[1]=33;rgb[2]=249;
    for(unsigned i=0;i<70;++i){position[0]=i*300-1200;position[1]=i*-800;position[2]=i*70;
        unsigned block=i==3||i==4;
        billboards.block_insertion=block;ship_billboards_insert(&billboards,position,i+1,i+2,i%2?2:0,i*67,i,rgb,0);
    }
    word(out,billboards.count);
    for(unsigned i=0;i<64;++i)assert(fwrite(&records[loaded+i],24,1,out)==1);
}

static void config_case(FILE *out, const char *archive, unsigned mirror)
{
    enum { CONFIG_BYTES = 0xcb0, ENTRY_BYTES = 0x7400, PAYLOAD = CONFIG_BYTES + ENTRY_BYTES };
    arenas(mirror, 1);
    u8 *base = (u8 *)temp;
    u32 bytes, index;
    if (archive) {
        FILE *file = fopen(archive, "rb");
        assert(file && !fseek(file, 0, SEEK_END));
        bytes = ftell(file); rewind(file);
        assert(bytes < TEMP_BYTES && fread(base, bytes, 1, file) == 1 && !fclose(file));
        index = 13;
        assert(ship_asset_u32(base + 0x58 + index * 12 + 4) == PAYLOAD);
    } else {
        bytes = 0x100 + PAYLOAD; index = 0;
        ship_asset_put32(base + 0x58, 0x100);
        ship_asset_put32(base + 0x5c, PAYLOAD);
        ship_asset_put32(base + 0x60, PAYLOAD);
        for (unsigned i = 0; i < PAYLOAD; ++i) base[0x100 + i] = (u8)(i * 37 + i / 17);
        for (unsigned i = 0; i < 128; ++i) {
            ship_asset_put32(base + 0x100 + CONFIG_BYTES + i * 0xe8 + 0x0c,
                              (u32[]){0, 1, UINT32_MAX, 0x80000000}[i % 4]);
            ship_asset_put32(base + 0x100 + CONFIG_BYTES + i * 0xe8 + 0x1c,
                              (u32[]){0x7fffffff, 0x80000001, 0x80000000, 0}[i % 4]);
        }
    }
    u32 boundary = (bytes + _Alignof(heap_blk) - 1) & ~(_Alignof(heap_blk) - 1);
    ship_heap_reset(temp, base + boundary);
    ship_archive_view(base, base + 0x58, ship_asset_u32(base + 0x50), index);
    u8 *config = wire, *entries = wire + CONFIG_BYTES;
    memset(config, 0x5c, CONFIG_BYTES); memset(entries, 0xa5, ENTRY_BYTES);
    ship_asset_put32(config + 0x24, (CONFIG_BYTES - 16) / 4);
    const u8 mirrored = mirror;
    ship_circuit_config_load(config, entries, &mirrored);
    assert(CURSOR == index - 1);
    assert(fwrite(config, CONFIG_BYTES, 1, out) == 1 && fwrite(entries, ENTRY_BYTES, 1, out) == 1);
    word(out, CURSOR);
}

int main(int argc,char **argv){test_assets_require("check-modern-circuit",(const char *const[]){"files/WIPEOUT3/TRACKM01.PBP",
     "files/WIPEOUT3/TRACKS0E.PBP","files/WIPEOUT3/TRACKS05.PBP","files/WIPEOUT3/TRACKM0I.PBP","files/WIPEOUT3/TRACKS08.PBP",
     "files/WIPEOUT3/TRACKS0I.PBP","files/WIPEOUT3/TRACKM0E.PBP","files/WIPEOUT3/TRACKS01.PBP","files/WIPEOUT3/TRACKS02.PBP",NULL});
 assert(argc==2);initialize();FILE *out=fopen(argv[1],"wb");assert(out);
 for(unsigned mirror=0;mirror<2;++mirror)for(unsigned selected=0;selected<4;++selected)circuit_case(out,mirror,selected);
 for(unsigned mode=0;mode<3;++mode)for(unsigned view=0;view<4;++view)routes_case(out,mode,view);
 static const char *archives[]={"TRACKS0E.PBP","TRACKS05.PBP","TRACKM0I.PBP","TRACKS08.PBP","TRACKS0I.PBP","TRACKM0E.PBP"};
 for(unsigned mirror=0;mirror<2;++mirror){for(unsigned n=0;n<6;++n){char path[sizeof test_assets+32];snprintf(path,sizeof path,"%s/files/WIPEOUT3/%s",test_assets,archives[n]);billboard_case(out,path,0,mirror);}
 const u32 counts[]={0,1,511,512,600};for(unsigned n=0;n<5;++n)billboard_case(out,NULL,counts[n],mirror);}
 for(unsigned mirror=0;mirror<2;++mirror){
     config_case(out,NULL,mirror);
     const char *configs[]={"TRACKS01.PBP","TRACKS02.PBP","TRACKM0I.PBP"};
     for(unsigned i=0;i<3;++i){char path[sizeof test_assets+32];snprintf(path,sizeof path,"%s/files/WIPEOUT3/%s",test_assets,configs[i]);config_case(out,path,mirror);}
 }
 assert(fclose(out)==0);printf("circuit resources: eight actual circuit/visibility/owner/face-slot/lap loads, twelve camera routes, 22 billboard cases, eight configuration loads; pointer=%zu\n",sizeof(void*));return 0;}

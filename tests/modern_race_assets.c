/* Complete 8013199c resource sequence against independent retail instructions.
 * Captures actual uploads, retained owners, alias graph and decoded model bytes. */
#define _POSIX_C_SOURCE 200809L
#include "asset.h"
#include "wipe/gpu.h"
#include "race_assets.h"
#include "file_io.h"
#include "test_assets.h"
#include "frame.h"
#include <libgpu.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { TEMP_BYTES=0xa0000, MAIN_BYTES=0x20000 };
static heap_blk *temp, *main_heap;
static Ship *ships;
static SceneNodeEntry *entries;
static ObjectHeader *sentinel;
static TransformObject *parent;
static FILE *capture;
static ObjectHeader *objects[1024];
static unsigned object_count;
static ShipRaceModels models;
static ShipRaceAssets assets;
static char files_root[sizeof test_assets + 8];
static ShipFiles files;
static ShipFrame frame = {.head = 1};
static ShipTextureStore textures;
static ShipTextureBatch batch;
static QuadTextureResource *texture_table[512];
static TexturePositionPair palettes[60];
static u8 *images[64];
static char prefixes[8][9];
#define LIVE(x) (x)
#define CURSOR (ship_archive.next)
static void *host(const void *p) { return (void *)p; }
void __real_gpu_gp0(uint32_t word);
void __wrap_gpu_gp0(uint32_t word)
{
    if (capture) assert(fwrite(&word,4,1,capture)==1);
    __real_gpu_gp0(word);
}
static void emit(const void *p,size_t bytes) { if (bytes) assert(fwrite(p,bytes,1,capture)==1); }
static void scalar(u32 value) { emit(&value,4); }
static void initialize(void)
{
    FILE *file=test_asset_open("files/SCES_028.45");
    assert(!fseek(file,0,SEEK_END)); size_t size=(size_t)ftell(file); rewind(file);
    u8 *exe=malloc(size); assert(exe && fread(exe,size,1,file)==1 && !fclose(file));
    temp=malloc(TEMP_BYTES); main_heap=malloc(MAIN_BYTES);
    ships=calloc(15,sizeof *ships); entries=malloc(92*sizeof *entries);
    sentinel=calloc(1,sizeof *sentinel); parent=calloc(1,sizeof *parent);
    assert(temp && main_heap && ships && entries && sentinel && parent);
    memcpy(prefixes,exe+0x800+0x80175fb0u-ship_asset_u32(exe+0x18),sizeof prefixes);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)temp > UINT32_MAX && (uintptr_t)main_heap > UINT32_MAX);
#endif
    ResetGraph(0);
    assert(ship_frame_bind(&frame) == NULL);
    frame.previous_draw = (void (*)(void))DrawSyncCallback(ship_frame_complete);
    free(exe);
}
static void add_chain(ObjectHeader *object)
{
    for (;object && object!=sentinel;object=host(object->next)) {
        for (unsigned i=0;i<object_count;++i) if (objects[i]==object) return;
        assert(object_count<1024); objects[object_count++]=object;
    }
}
static u32 object_id(const ObjectHeader *object)
{
    object=host(object);
    if (!object) return 0;
    if (object==sentinel) return UINT32_MAX;
    for (unsigned i=0;i<object_count;++i) if (object==objects[i]) return i+1;
    assert(!"unregistered model owner"); return 0;
}
static void snapshot(void)
{
    scalar(object_count);
    for (unsigned i=0;i<object_count;++i) {
        ObjectHeader *object=objects[i]; TransformObject *transform=host(object->transform);
        emit(&object->list,24); emit(transform,68); emit(&transform->unknown_48,8);
        assert(!transform->parent || host((void *)(uintptr_t)transform->parent)==parent);
        scalar(!!transform->parent); scalar(object_id(object->next));
        unsigned table_owner=i,record_owner=i;
        for (unsigned j=0;j<i;++j) {
            if (objects[j]->list.table==object->list.table) { table_owner=j; break; }
        }
        for (unsigned j=0;j<i;++j) {
            if (objects[j]->list.records==object->list.records) { record_owner=j; break; }
        }
        scalar(table_owner); scalar(record_owner);
        emit(host(object->list.table),((object->list.vertex_count+2u)&~1u)*6);
        static const u8 strides[12]={0,12,24,12,24,20,28,24,36,0,14,14};
        const u8 *record=host(object->list.records);
        for (s32 j=0;j<object->list.count;++j) {
            assert(record[0]<sizeof strides && strides[record[0]]);
            emit(record,strides[record[0]]); record+=strides[record[0]];
        }
    }
}
static unsigned allocations(heap_blk *heap)
{
    unsigned count=0;
    for (heap_blk *block=heap;block;block=host(block->next)) count+=!!block->flag;
    return count;
}
static void unload(heap_blk *heap,u32 bytes)
{
    for (;;) {
        heap_blk *block=heap; while (block && !block->flag) block=host(block->next);
        if (!block) break;
        ship_heap_free(heap,(uintptr_t)block->block);
    }
    assert(!heap->flag && !heap->next && heap->used==bytes-sizeof *heap);
}
static void scenario(unsigned n)
{
    memset(temp,0xa5,TEMP_BYTES); memset(main_heap,0xa5,MAIN_BYTES);
    u8 classes[4];
    for (unsigned j=0;j<4;++j) classes[j]=(n+j)%8;
    if (n>=8 && n<16) classes[1]=classes[3]=classes[0];
    if (n>=16 && n<20) memset(classes,n%8,4);
    if (n==20) memset(classes,255,4);
    if (n==21) { classes[0]=classes[2]=255; classes[1]=0; classes[3]=7; }
    if (n==22) { classes[0]=classes[2]=7; classes[1]=classes[3]=1; }
    if (n==23) { classes[0]=2; classes[1]=4; classes[2]=6; classes[3]=0; }
    static const s32 split_values[]={0,1,-7,INT32_MIN};
    const s32 split=split_values[n%4];
    const unsigned primary=n&1?14:0, secondary=n&1?0:14;
    memset(ships,0x5a,15*sizeof *ships);
    ships[primary].cls=classes[0]; ships[secondary].cls=n%3?classes[3]:classes[0];
    Ship saved_ships[15]; memcpy(saved_ships,ships,sizeof saved_ships);
    const s32 preview[2]={n%5?12:0,n%6?13:n%5?12:0};
    memset(parent,0x3c,sizeof *parent); memset(entries,0x5c,92*sizeof *entries);
    ship_heap_init(temp,TEMP_BYTES,main_heap,MAIN_BYTES);
    for (unsigned i=0;i<92;++i) entries[i].node=sentinel;
    memset(&models,0,sizeof models); memset(&assets,0,sizeof assets);
    memset(&textures,0,sizeof textures); memset(texture_table,0,sizeof texture_table);
    memset(palettes,0x5c,sizeof palettes);
    textures.textures=texture_table; textures.capacity=512; textures.alternate_palettes=palettes;
    textures.alternate_capacity=60; textures.alternate_count=1;
    textures.current_a=textures.current_b=-1; textures.mirror=n&1;
    batch=(ShipTextureBatch){.images=images,.capacity=64};
    models.ships=ships; models.textures=&textures; models.split=split;
    memcpy(models.classes,classes,4); memcpy(models.preview,preview,sizeof preview);
    models.cockpit_source=sentinel;
    for (unsigned i=0;i<42;++i) models.models[i]=sentinel;
    for (unsigned i=0;i<4;++i) models.class_chains[i]=sentinel;
    assets.models=&models; assets.entries=entries; assets.batch=&batch; assets.prefixes=prefixes;
    assets.viewed[0]=primary; assets.viewed[1]=secondary;
    memset(assets.texture_bases,0x6d,8); memset(assets.palette_bases,0x6d,8);
    s16 *bounds=textures.palette_bounds,(*rects)[2]=textures.palette_rects;
    const s16 regions[8]={640,256,735,399,736,400,799,479}; memcpy(bounds,regions,sizeof regions);
    for (unsigned j=0;j<8;++j) { rects[j][0]=(j&2)?-64:0; rects[j][1]=(j&1)?-128:0; }
    LIVE(texture_palette_cursor_x)=960; LIVE(texture_palette_cursor_y)=480;
    LIVE(texture_pixels_cursor_x)=512; LIVE(texture_pixels_cursor_y)=0;
    ship_archive_open(&files,"c:\\WIPEOUT3\\TRACKM01.PBP"); ship_archive_next();
    ship_race_assets_load(&assets,parent);
    ObjectHeader **chains=models.class_chains,**pulses=models.class_pulses,**previews=models.models;
    ObjectHeader *marker=models.marker_source,*cockpit=models.cockpit_source;
    const s16 *texture_bases=assets.texture_bases,*palette_bases=assets.palette_bases;
    const s16 bases[3]={assets.model_texture_base,assets.alternate_texture_base,assets.pulse_texture_base};
    const s16 texture_count=textures.count;
    scalar(textures.alternate_count); scalar(textures.palette_bank);
    emit(palettes,sizeof palettes);
    assert(CURSOR==19);
    assert(!memcmp(ships,saved_ships,sizeof saved_ships));
    emit(texture_bases,8); emit(palette_bases,8); emit(bases,sizeof bases); scalar((u16)texture_count);
    scalar(LIVE(texture_palette_cursor_x)); scalar(LIVE(texture_palette_cursor_y)); scalar(LIVE(texture_pixels_cursor_x)); scalar(LIVE(texture_pixels_cursor_y));
    for (s32 i=0;i<texture_count;++i) {
        const QuadTextureResource *texture=textures.textures[i];
        assert(texture); emit(texture,38);
    }
    object_count=0;
    for (unsigned i=0;i<8;++i) add_chain(host(entries[45+i].node));
    for (unsigned i=0;i<8;++i) add_chain(host(entries[68+i].node));
    for (unsigned i=0;i<8;++i) add_chain(host(pulses[i]));
    add_chain(host(marker));
    for (unsigned i=0;i<4;++i) add_chain(host(chains[i]));
    for (unsigned i=0;i<42;++i) add_chain(host(previews[i]));
    add_chain(host(cockpit));
    snapshot();
    for (unsigned i=0;i<92;++i) { scalar(object_id((ObjectHeader *)entries[i].node)); emit(&entries[i].reserved,4); }
    for (unsigned i=0;i<4;++i) scalar(object_id(chains[i]));
    for (unsigned i=0;i<8;++i) scalar(object_id(pulses[i]));
    for (unsigned i=0;i<42;++i) scalar(object_id(previews[i]));
    scalar(object_id(marker)); scalar(object_id(cockpit));
    scalar(allocations(temp));
    scalar(allocations(main_heap));
    while (CURSOR!=UINT32_MAX) {
        ship_archive_next();
    }
    unload(temp,TEMP_BYTES); unload(main_heap,MAIN_BYTES);
}
int main(int argc,char **argv)
{
    test_assets_require("check-modern-race-assets",(const char *const[]){"files/SCES_028.45","files/WIPEOUT3/TRACKM01.PBP",NULL});
    test_asset_path(files_root,sizeof files_root,"files"); files.root=files_root;
    assert(argc==2); initialize(); capture=fopen(argv[1],"wb"); assert(capture);
    for (unsigned i=0;i<24;++i) scenario(i);
    static u16 vram[VRAM_W*VRAM_H]; gpu_copy_vram(vram); emit(vram,sizeof vram);
    assert(!fclose(capture)); capture=NULL;
    DrawSyncCallback(frame.previous_draw);
    assert(ship_frame_bind(NULL) == &frame);
    free(temp); free(main_heap); free(ships); free(entries); free(sentinel); free(parent);
    printf("race assets: 24 real archive scenarios, repeated classes, preview aliases, single/split/absent classes, pointer=%zu\n",sizeof(void *));
    return 0;
}

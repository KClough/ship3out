/* Retail instructions versus typed G packets. No bindings, stack seeds or
 * state rebasing. The approved helper CODE exception has its own raw profile. */
#include "output_list.h"
#include "asset.h"
#include "racer_state.h"
#include "scene_record.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
static FILE *common,*codes;
static void word(uint32_t v) { uint8_t b[4]; ship_asset_put32(b,v); assert(fwrite(b,4,1,common)==1); }
int main(int argc,char **argv)
{
    assert(argc==3); common=fopen(argv[1],"wb"); codes=fopen(argv[2],"wb"); assert(common && codes);
    OutputListEntry *rows; Section *section; ViewCamera *camera; ViewObject *view,*flare_view;
    Racer *racer; QuadTextureResource *texture; uint8_t *packets; Gte *gte;
    ShipOrderingTag *ot;
    rows=malloc(7*sizeof *rows); section=calloc(1,sizeof *section); camera=calloc(1,sizeof *camera);
    view=calloc(1,sizeof *view); racer=calloc(1,sizeof *racer); texture=calloc(1,sizeof *texture);
    packets=malloc(8192); ot=calloc(2048,sizeof *ot); Gte native_gte; gte=&native_gte;
    assert(rows && section && camera && view && racer && texture && packets && ot);
#if UINTPTR_MAX>UINT32_MAX
    assert((uintptr_t)rows>UINT32_MAX && (uintptr_t)packets>UINT32_MAX && (uintptr_t)ot>UINT32_MAX);
#endif
    camera->object=view; ShipRenderer renderer={.gte=gte,.ot=ot};
    ViewObject alternate_view; ViewCamera alternate_camera={.object=&alternate_view}; flare_view=&alternate_view;
    ShipEffects effects={.renderer=&renderer,.camera=&alternate_camera,.event_texture=texture};
    ShipOutputList list={.records=rows,.section=section};
    memset(texture,0,sizeof *texture); texture->pixel_x=256; texture->pixel_y=256;
    texture->u_top_left[0]=3; texture->v_top_left[0]=5; texture->u_top_right[0]=19;
    texture->v_top_right[0]=5; texture->u_bottom_left[0]=3; texture->v_bottom_left[0]=21;
    texture->u_bottom_right[0]=19; texture->v_bottom_right[0]=21;
    unsigned total=0;
    for(unsigned c=0;c<256;++c){
        memset(rows,0x5b,7*sizeof *rows); memset(packets,0x5b,8192); memset(view,0,sizeof *view);
        memset(racer,0,sizeof *racer); racer->local_view_slot=(c>>1)&3;
        view->x=(c&16)?65500:20; view->y=30; view->z=(c&32)?-6000:2000;
        *flare_view=*view; if(c&16){flare_view->x+=11; flare_view->z+=17;}
        section->visibility_stamp=(c&64)?0x102:((racer->local_view_slot==1)?1:2);
        uint32_t state=(c&128)?0x100:0;
        static const uint8_t kinds[6]={3,5,6,7,7,0};
        for(unsigned i=0;i<7;++i){
            rows[i].kind=i<6?kinds[i]:3;
            if((c&8) && i==0)rows[i].kind=5;
            if(c==64 && i==0)rows[i].kind=7;
            static const uint8_t ignored[]={0,1,2,4,8,9,10,255};
            if(i==5)rows[i].kind=ignored[c&7];
            rows[i].position[0]=(c&4)?0x7fff0064:100+(int32_t)i*10;
            rows[i].position[1]=200; rows[i].position[2]=(c&1)&&i==0?-4000:3000;
            rows[i].color[0]=c&3; rows[i].color[1]=(c>>2)&3;
            rows[i].color[2]=97; rows[i].lifetime=(int32_t)c-128;
            rows[i].fade_parameters[0]=(uint8_t)c; rows[i].fade_parameters[2]=(uint8_t)c;
        }
        gte_reset(gte);
        gte_write_ctrl(gte,0,4096); gte_write_ctrl(gte,2,4096); gte_write_ctrl(gte,4,4096);
        gte_write_ctrl(gte,7,4096); gte_write_ctrl(gte,26,256);
        gte_write_ctrl(gte,21,37); gte_write_ctrl(gte,22,91); gte_write_ctrl(gte,23,123);
        uint8_t before[7*sizeof *rows]; memcpy(before,rows,sizeof before);
        int32_t count=(c%17)?6:(c%34?-2:0);
        list.count=count; renderer.packets=packets;
        for(unsigned i=0;i<2048;++i)ot[i].tag=0xffffff;
        ShipOutputSample sample;
        ship_output_sample(&sample,&list,racer,state,NULL);
        ship_output_render(&sample,&effects,camera);
        size_t bytes=renderer.packets-packets;
        assert(!memcmp(before,rows,sizeof before));
        uintptr_t addresses[64]; unsigned emitted=0; size_t offset=0;
        while(offset<bytes){
            assert(emitted<64); addresses[emitted++]=(uintptr_t)(packets+offset);
            unsigned length=getlen(packets+offset); const uint8_t *payload=packets+offset+sizeof(OT_TYPE);
            offset+=length==9?sizeof(POLY_FT4):length==6?sizeof(POLY_G3):sizeof(LINE_F2);
            assert(length==3 || length==6 || length==9); word(length);
            assert(fwrite(payload,length*4,1,common)==1);
        }
        assert(offset==bytes); word(emitted); total+=emitted;
        for(unsigned i=0;i<2048+emitted;++i){
            uintptr_t link;
            link=i<2048?ot[i].tag:((OT_TYPE *)addresses[i-2048])->tag;
            unsigned id=0;
            if(link!=0xffffff){while(id<emitted && addresses[id]!=link)++id; assert(id<emitted); ++id;}
            word(id);
        }
        for(unsigned i=0;i<32;++i){
            uint32_t data=gte_read_data(gte,i); uint8_t b[4]; ship_asset_put32(b,data);
            if(i==6 || (i>=20 && i<=22)){
                /* Preserve actual CODE separately, not a normalized reference. */
                assert(fwrite(b,3,1,common)==1); assert(fwrite(b+3,1,1,codes)==1);
                assert(b[3]==0);
            }else word(data);
            word(gte_read_ctrl(gte,i));
        }
    }
    /* An unstamped launch is visible only in Full, without a native draw. */
    memset(rows,0,7*sizeof *rows);
    rows[0].kind=3; rows[0].position[2]=4096; list.count=1;
    *view=(ViewObject){0}; section->visibility_stamp=0; racer->local_view_slot=1;
    gte_reset(gte); gte->rt[0][0]=gte->rt[1][1]=gte->rt[2][2]=4096;
    gte_write_ctrl(gte,26,256);
    const Gte saved=*gte;
    renderer.packets=packets;
    const uint32_t modes[]={SCENE_DRAW_ORIGINAL,SCENE_DRAW_ALL,SCENE_DRAW_CLASSIC,SCENE_DRAW_CLASSIC_FULL};
    for(unsigned pass=0;pass<4;pass++){
        ship_scene_enable(modes[pass]); ship_scene_discard();
        ship_scene_camera(&(ShipSceneCamera){.aspect=256,.screen=256});
        ShipOutputSample sample;
        ship_output_sample(&sample,&list,racer,0,NULL);
        rows[0].position[2]=0;
        section->visibility_stamp=1;
        ship_output_render(&sample,&effects,camera);
        rows[0].position[2]=4096;
        section->visibility_stamp=0;
        assert(renderer.packets==packets&&!memcmp(&saved,gte,sizeof saved));
        ship_scene_view(&(DRAWENV){0},(uint8_t[3]){0},false,false);
        uint32_t serial=ship_scene_close(&(DISPENV){0});
        SceneField field; const uint8_t *records; size_t bytes; bool skipped; char detail[256];
        assert(serial&&ship_scene_take(serial,0,&field,&records,&bytes,&skipped,detail,sizeof detail));
        unsigned runs=0,sprites=0;
        for(size_t at=0;at<bytes;){
            const SceneHeader *head=(const void *)(records+at);
            assert(head->bytes&&head->bytes<=bytes-at);
            runs+=head->type==SCENE_CLASSIC_RUN;
            if(head->type==SCENE_EFFECT){
                const SceneEffect *sprite=(const void *)head;
                assert(sprite->sprite.anchor[2]==4096);
                ++sprites;
            }
            at+=head->bytes;
        }
        assert(runs==(pass==3)&&sprites==(pass%2?3:0));
        ship_scene_enable(0);
    }
    pid_t child=fork(); assert(child>=0);
    if(!child){
        struct rlimit limit={0,0}; assert(!setrlimit(RLIMIT_CORE,&limit));
        memset(rows,0,7*sizeof *rows); rows[0].kind=7; list.count=1;
        section->visibility_stamp=2; racer->local_view_slot=0;
        ShipOutputSample sample;
        ship_output_sample(&sample,&list,racer,0,NULL);
        ship_output_render(&sample,&effects,camera); _exit(0);
    }
    int status; assert(waitpid(child,&status,0)==child && WIFSIGNALED(status) && WTERMSIG(status)==SIGABRT);
    free(rows); free(section); free(camera); free(view); free(racer); free(texture); free(packets); free(ot);
    assert(!fclose(common) && !fclose(codes));
    printf("output renderer: 256 boundary visits, %u packets; exact payload/topology/common GTE, separate raw CODE profile\n",total);
    return 0;
}

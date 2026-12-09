/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "game_renderer.h"
#include "ship_abort.h"
s32 ship_game_camera_direction(const ShipCircuitResources *resources, const ViewCamera *camera)
{
    const Circuit *circuit=&resources->circuit;
    s32 index=camera->section->face;
    while(index<circuit->face_count && !(circuit->faces[index].flags&1))++index;
    if(index<0 || index>=circuit->face_count)abort();
    const TrackFace *face=&circuit->faces[index];
    const TrackPoint *a=&circuit->points[face->point[0]],*b=&circuit->points[face->point[1]];
    s16 x=(u16)a->vx-(u16)b->vx,z=(u16)a->vz-(u16)b->vz;
    s32 angle=(camera->rot[0]-(s32)ratan2(x,z))&4095;
    if(angle>=2049)angle-=4096;
    if((u32)(angle+512)<1024)return 0;
    if((u32)(angle-512)<1024)return 2;
    if((u32)(angle+1536)>=3072)return 1;
    return 2;
}

/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_runtime.h"
#include "transform_ops.h"
ViewCamera *ship_camera_start(ViewCamera *camera,Section *section)
{
    camera->section=section->prev->prev;Section *start=camera->section;
    ship_view_position(camera->object,(s32)(0u-(u32)start->pos[0]),
        (s32)(0u-(u32)start->pos[1]),(s32)(0u-(u32)start->pos[2]));
    camera->flag_1c=1;
    for(unsigned i=0;i<3;++i){camera->rot[i]=0;camera->lag[i]=0;}
    return camera;
}

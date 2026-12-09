/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_appearance.h"
#include "effects.h"
#include "gte_native.h"
#include "transform_ops.h"
#include <string.h>

void ship_colour(const Ship *ship,int32_t timer,int16_t phase,int32_t frame,uint8_t rgb[3])
{
    int32_t flags=ship->flags_ec;
    if((flags&0x8000)||timer>0){
        int16_t scale=timer>=80?(int16_t)((uint32_t)timer*5u-390u):16;
        for(unsigned i=0;i<3;++i)rgb[i]=(scale*rgb[i])>>7;
        return;
    }
    if(ship->flags&0x4000)return;
    if(flags&0x10000){
        int16_t scale=(rsin((int32_t)((uint32_t)(int32_t)phase<<8))>>8)+16;
        for(unsigned i=0;i<3;++i)rgb[i]=(rgb[i]>>3)+(((rgb[i]>>1)*scale)>>5);
        return;
    }
    if(flags&0xc0000){
        int32_t angle=(int32_t)(((uint32_t)(int32_t)phase<<8)+(flags&0x80000?2048u:0u));
        int16_t scale=(rsin(angle)>>8)+16;
        int16_t red=(rgb[0]>>2)+((rgb[0]*scale)>>5);
        rgb[0]=red>=256?255:red;rgb[1]>>=2;rgb[2]>>=2;
        return;
    }
    if(flags&0x20000){
        int32_t step=~(frame/6)&15;
        rgb[0]=step;rgb[1]=step*6;rgb[2]=step*12;
    }
}
void ship_model_place(Gte *gte,Ship *ship,ObjectHeader *node)
{
    ViewObject *object=(ViewObject *)node->transform;
    ship_view_position(object,ship->pos.vx,ship->pos.vy,ship->pos.vz);
    ship_effect_rotation((MATRIX *)object,object,ship->angle[0],ship->angle[1],ship->angle[2]);
    ship_gte_matrix(gte,8,(const MATRIX *)object);
    ship_gte_vector(gte,0,ship->origin.vx,ship->origin.vy,ship->origin.vz);
    gte_execute(gte,SHIP_GTE_LLV0);
    int16_t corner[3];
    for(unsigned i=0;i<3;++i)corner[i]=(int16_t)gte_read_data(gte,9+i);
    ship_effect_rotation((MATRIX *)object,object,ship->angle[0],ship->angle[1],ship->angle[2]);
    int32_t origin[3]={(int32_t)((uint32_t)object->x+(uint32_t)(int32_t)corner[0]),
        (int32_t)((uint32_t)object->y+(uint32_t)(int32_t)corner[1]),
        (int32_t)((uint32_t)object->z+(uint32_t)(int32_t)corner[2])};
    memcpy(ship->trail_center_bytes,origin,sizeof origin);
}

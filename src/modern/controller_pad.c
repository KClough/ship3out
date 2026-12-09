/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "controller.h"

/* Retail computes the scaled product in wrapping 32-bit registers. */
static int32_t scaled(int32_t offset,int32_t scale,unsigned shift)
{
    return (int32_t)(((uint32_t)offset*(uint32_t)scale)<<shift)>>16;
}

static int32_t axis(int32_t value,int32_t dead,int32_t scale)
{
    if(value>=0){
        if(dead>=value)return 0;
        value=scaled(value-dead,scale,8);
        return value>=128?127:value;
    }
    if(value>=-dead)return 0;
    value=scaled(value+dead,scale,8);
    return value<-127?-128:value;
}

/* A changed reading is reported at once; it becomes the held value only
 * once two consecutive samples agree. */
static void settle(int16_t axes[2][8][4],int32_t pad,int32_t index,uint8_t *byte,int32_t value,int32_t bias)
{
    int16_t *now=&axes[0][pad][index],*then=&axes[1][pad][index];
    if(*now==*then)*byte=(uint8_t)(*now+bias);
    else{
        *byte=(uint8_t)(value+bias);
        if(*then==value)*now=(int16_t)value;
    }
    *then=*now;*now=(int16_t)value;
}

uint8_t *ship_controller_pad(ShipControllerPoll *poll,int32_t pad)
{
    if((uint32_t)pad>=8)return NULL;
    uint8_t *data=poll->current[pad>>2];
    if(data[0])return data;
    if(data[1]==0x80)data+=(pad&3)*8+2;
    else if(pad&3)return NULL;
    const ShipPadCalibration *calibration=&poll->calibration[pad];
    if(data[0]==0x00 && data[1]==0x73){
        for(int32_t i=0;i<4;++i)
            settle(poll->axes,pad,i,&data[4+i],
                axis((int16_t)(data[4+i]-calibration->stick_center),calibration->stick_dead,calibration->stick_scale),-128);
    }else if(data[0]==0x00 && data[1]==0x23){
        settle(poll->axes,pad,0,&data[4],
            axis((int16_t)(data[4]-calibration->twist_center),calibration->twist_dead,calibration->twist_scale),-128);
        for(int32_t i=1;i<4;++i){
            int32_t value=data[4+i];
            if(calibration->button_dead>=value)value=0;
            else{
                value=scaled(value-calibration->button_dead,calibration->button_scale,9);
                if(value>=256)value=255;
            }
            settle(poll->axes,pad,i,&data[4+i],value,0);
        }
    }
    return data;
}

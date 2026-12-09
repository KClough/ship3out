/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "controller.h"
#include "ship_abort.h"
void ship_controller_calibrate(ShipControllerPoll *poll,uint32_t pad,int8_t center,uint8_t dead,uint8_t end,uint8_t button_dead,uint8_t button_end)
{
    if(pad>=8)return;
    int32_t low=dead<128?dead:127;
    int32_t range=(end<128?end:128)-low;
    int32_t buttons=button_end-button_dead+1;
    if(!range || !buttons)abort();
    ShipPadCalibration *calibration=&poll->calibration[pad];
    calibration->twist_center=(int16_t)(center+128);
    calibration->twist_dead=(int16_t)low;
    calibration->twist_scale=(int16_t)(0x8000/range);
    calibration->button_dead=button_dead;
    calibration->button_scale=(int16_t)(0x8000/buttons);
}

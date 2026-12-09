/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "animation_assets.h"
#include "asset.h"
#include <libgte.h>
#include <libgpu.h>
#include "ship_abort.h"
#include <stddef.h>
int16_t ship_material_selector(int32_t raw_value, int32_t clock)
{
    int32_t value=(int16_t)raw_value;
    int16_t selector=(clock>>3)&7;
    const int mirrored=selector>=4;
    if(mirrored)selector=7-selector;
    if(value){
        int32_t phase=((120-value)*11)/120;
        selector=(int16_t)(phase+5);
        if(selector>=17)selector=16;
    }
    return selector;
}
int32_t ship_material_animate(VariableRecordList *node,int32_t raw_value,
                              int32_t clock,uint16_t base,
                              const QuadTextureResource *const *textures,size_t texture_count)
{
    int16_t index=(int16_t)(ship_material_selector(raw_value,clock)+base);
    uint8_t *record=(uint8_t *)node->records;
    int32_t i=0;
    if(node->count>0)do{
        uint32_t type=record[0];
        if(type==2 || type==4){
            if(index<0 || (size_t)index>=texture_count || !textures[index])
                abort(); /* retail reads past or through an empty DAT_801a4b90 slot */
            const QuadTextureResource *texture=textures[index];
            ship_asset_put16(record+2,(uint16_t)index);
            record[1]=4;
            ship_asset_put16(record+4,texture->header.component_2_or_clut);
            ship_asset_put16(record+6,GetTPage(texture->header.component_0_or_depth,1,
                                              texture->pixel_x,texture->pixel_y));
            int32_t argument=(int32_t)(((uint32_t)clock<<1)*record[16]);
            int32_t blue=(int16_t)((rsin(argument)>>8)+64);
            argument=(int32_t)(((uint32_t)clock<<2)*record[17]);
            int32_t red=(int16_t)(blue+(rsin(argument)>>11));
            argument=(int32_t)(((uint32_t)clock<<2)*record[18]);
            int32_t green=(int16_t)(blue+(rsin(argument)>>11));
            if(blue<0)blue=0;
            if(blue>=256)blue=255;
            if(red<0)red=0;
            if(red>=256)red=255;
            if(green<0)green=0;
            if(green>=256)green=255;
            record[20]=(uint8_t)red;record[21]=(uint8_t)green;record[22]=(uint8_t)blue;
        }
        uint32_t dispatch=(uint32_t)record[0]-1;
        unsigned stride=0;
        switch(dispatch){
        case 0:case 2:stride=12;break;
        case 4:stride=20;break;
        case 5:stride=28;break;
        case 1:case 3:case 6:stride=24;break;
        case 7:stride=36;break;
        }
        i=(int16_t)(i+1);record+=stride;
    }while(i<node->count);
    return 1;
}

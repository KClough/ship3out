/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "controller.h"
#include "ship_abort.h"
#include <string.h>
void ship_controller_record(uint8_t *record,const uint8_t *source)
{
    if(!record)abort();
    if(source)memcpy(record,source,8);
    else memset(record,0,8);
    record[8]=record[0];record[9]=record[1];
    uint32_t code=record[0]|(uint32_t)record[1]<<8;
    if(code!=0x2300 && code!=0x4100 && code!=0x7300){
        record[2]=record[3]=0xff;
        record[4]=record[5]=record[6]=record[7]=0x80;
        if(code==0x23ff || code==0x41ff || code==0x73ff){record[0]=0x00;record[1]=0x41;}
    }
}

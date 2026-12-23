/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#include "track_path.h"
#include <stdio.h>
#include <string.h>

void ship_track_path(char *out,uint8_t index,const char *extension,
                     uint8_t classic,int32_t split,const uint8_t *numbers)
{
    strcpy(out,classic?"c:\\wipeoutc":"c:\\wipeout3");
    strcat(out,split?"\\trackm":"\\tracks");
    char number[8];
    sprintf(number,"0%c",numbers[index-1]);
    strcat(out,number);strcat(out,extension);
#ifdef __3DS__
    fprintf(stderr,"track %d path %s\n",index,out);
#else
    printf("track %d path %s\n",index,out);
#endif
}

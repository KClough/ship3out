#include "disc.h"
#ifdef __EMSCRIPTEN__
#include "../web/asset.h"
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool ship_disc_open(ShipDisc *disc, const char *manifest)
{
#ifdef __EMSCRIPTEN__
    FILE *file=ship_web_asset_open(manifest);
#else
    FILE *file=fopen(manifest,"r");
#endif
    if(!file)return false;
    ShipDisc next={.track_count=1};
    char line[512];
    size_t capacity=0;
    size_t tracks[100]={0}; /* entry index plus one, so zero means absent */
    while(fgets(line,sizeof line,file)) {
        ShipDiscEntry entry;char kind[16];
        if(sscanf(line,"%u %u %u %15s %191[^\n]",&entry.lba,&entry.sectors,
                  &entry.bytes,kind,entry.path)!=5)continue;
        entry.audio=!strcmp(kind,"audio");entry.stream=!strcmp(kind,"stream");
        if(!entry.audio && !entry.stream && strcmp(kind,"data"))continue;
        if(next.count==capacity) {
            size_t size=capacity?capacity*2:256;
            ShipDiscEntry *entries=realloc(next.entries,size*sizeof *entries);
            if(!entries){free(next.entries);fclose(file);return false;}
            next.entries=entries;capacity=size;
        }
        if(entry.audio) {
            const size_t prefix=sizeof(SHIP_DISC_MUSIC_PATH)-1;
            const char *name=entry.path+prefix;
            if(strncmp(entry.path,SHIP_DISC_MUSIC_PATH,prefix) || name[0]<'0' || name[0]>'9' ||
               name[1]<'0' || name[1]>'9' || name[2]!=' ') {
                free(next.entries);fclose(file);return false;
            }
            const unsigned track=(unsigned)((name[0]-'0')*10+name[1]-'0');
            if(track<2 || track>99 || ++next.track_count>99 || tracks[track]) {
                free(next.entries);fclose(file);return false;
            }
            tracks[track]=next.count+1;
        }
        next.entries[next.count++]=entry;
        uint32_t end=entry.lba+entry.sectors;
        if(end>next.leadout)next.leadout=end;
    }
    bool ok=!ferror(file)&&next.count;
    fclose(file);
    for(unsigned i=2;ok && i<=next.track_count;++i) {
        ok=tracks[i]!=0;
        next.audio_tracks[i]=tracks[i]-1;
    }
    if(!ok){free(next.entries);return false;}
    *disc=next;
    return true;
}
void ship_disc_close(ShipDisc *disc)
{
    if(disc->image)disc->close_image(disc->image);
    free(disc->entries);
    *disc=(ShipDisc){0};
}
bool ship_disc_search(const ShipDisc *disc,const char *name,int32_t *lba,uint32_t *bytes)
{
    while(*name=='\\'||*name=='/')++name;
    for(size_t i=0;i<disc->count;++i) {
        const char *a=name,*b=disc->entries[i].path;
        for(;;++a,++b) {
            char x=*a,y=*b;
            if(x==';'||!x) {
                if(!y){
                    const ShipDiscEntry *entry=&disc->entries[i];
                    *lba=(int32_t)entry->lba;
                    /* CdSearchFile's ISO record size. The manifest gives a
                     * stream the extracted 2336-byte records; its ISO record
                     * is 2048 bytes per sector (all five STR files). */
                    *bytes=entry->stream?entry->sectors<<11:entry->bytes;
                    return true;
                }
                break;
            }
            if(!y)break;
            if(x=='\\')x='/';
            if(x>='a'&&x<='z')x-=32;
            if(y>='a'&&y<='z')y-=32;
            if(x!=y)break;
        }
    }
    return false;
}

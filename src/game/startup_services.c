/* Retail 80116760, 80117fd0, 80118ea4, 801362a8, 80137ed8.
 * Game-code notice: src/game/UPSTREAM_NOTICE. */
#include "startup_services.h"
#include "asset.h"
#include "resource_runtime.h"
#include <libapi.h>
#include "ship_abort.h"

typedef int32_t (*SampleLoad)(ShipSoundState *, uint8_t *);
typedef int32_t (*SampleRelease)(ShipSoundState *, unsigned);

static int32_t upload_mono(ShipSoundState *sound, uint8_t *vag)
{
    return ship_sound_sample_upload(sound, vag, NULL);
}

static void race_samples(ShipSoundState *sound, int32_t map[64], SampleLoad load, SampleRelease release)
{
    for (int32_t i = 63; i >= 47; --i) {
        if (map[i] == map[0]) continue;
        release(sound, (unsigned)map[i]);
        map[i] = map[0];
    }
    int32_t i = 47;
    for (; i < (int32_t)ship_archive_count() - 10; ++i) {
        map[i] = load(sound, ship_archive_entry(0));
        ship_archive_next();
    }
    for (; i < 64; ++i) map[i] = map[0];
}

void ship_race_samples_load(ShipSoundState *sound, int32_t map[64])
{
    race_samples(sound, map, upload_mono, ship_sound_sample_release);
}

void ship_sim_race_samples_load(ShipSoundState *sound, int32_t map[64])
{
    race_samples(sound, map, ship_sound_sample_register, ship_sound_sample_forget);
}

int32_t ship_movie_input(ShipMovieInput *input,int32_t frame,int16_t *x,int16_t *y)
{
    uint8_t data[16];
    *x=0;
    *y=(int16_t)((int32_t)(256u-(uint32_t)input->height)>>1);
    ship_controller_publish(input->poll,input->frame);
    while(ship_controller_take(input->poll,input->frame)) {}
    ship_controller_record(data,ship_controller_pad(input->poll,0));
    uint16_t kind=ship_asset_u16(data);
    if(kind!=0x2300 && kind!=0x4100 && kind!=0x7300)return 0;
    uint16_t buttons=(uint16_t)~ship_asset_u16(data+2);
    if(!frame)*input->previous_buttons=buttons;
    if((buttons & (uint16_t)~*input->previous_buttons & 0x4008u)==0 &&
       (data[5]<31 || kind!=0x2300)) {
        *input->previous_buttons=buttons;
        return 0;
    }
    return 1;
}
void *ship_movie_allocate(ShipResidentPool pools[3],int32_t bytes)
{
    if(bytes<0)abort();
    uint32_t size=((uint32_t)bytes+3u)&~3u;
    for(unsigned i=0;i<3;++i) {
        ShipResidentPool *pool=&pools[i];
        uintptr_t position=(uintptr_t)pool->base+pool->cursor+4u;
        uint32_t pad=(uint32_t)(-position&(_Alignof(void *)-1u));
        uint64_t end=(uint64_t)pool->cursor+4u+pad+size;
        if(end>pool->capacity)continue;
        uint8_t *payload=pool->base+pool->cursor+4u+pad;
        ship_asset_put32(payload-4,size);
        pool->cursor=(uint32_t)end;
        return payload;
    }
    abort();
}
void ship_movie_sectors(const ShipDisc *disc,const char *name,int32_t *start,int32_t *end)
{
    int32_t lba;uint32_t bytes;
    if(!ship_disc_search(disc,name,&lba,&bytes))abort();
    *start=lba;
    *end=(int32_t)((uint32_t)lba+(bytes>>11));
}
int32_t ship_movie_toc(ShipDisc *disc,CdlLOC *locations,int32_t *count)
{
    disc->mode=5;
    for(unsigned i=0;i<=disc->track_count;++i) {
        uint32_t lba=i==0?disc->leadout:i==1?0:disc->entries[disc->audio_tracks[i]].lba;
        uint32_t total=lba+150u;
        unsigned minute=total/(60u*75u),second=(total/75u)%60u;
        locations[i].minute=(uint8_t)((minute/10u<<4)|minute%10u);
        locations[i].second=(uint8_t)((second/10u<<4)|second%10u);
        locations[i].sector=0;
    }
    *count=(int32_t)disc->track_count;
    const uint32_t clamped=*count>=3;
    if(clamped)*count=14;
    for(int32_t i=1;i<*count;++i) {
        CdlLOC *loc=&locations[i];
        int32_t minute=(loc->minute>>4)*10+(loc->minute&15);
        int32_t second=(loc->second>>4)*10+(loc->second&15);
        int32_t sector=(loc->sector>>4)*10+(loc->sector&15);
        int32_t total=(minute*60+second)*75+sector-74;
        loc->minute=(uint8_t)(((total/4500)/10<<4)|(total/4500)%10);
        loc->second=(uint8_t)((((total/75)%60)/10<<4)|((total/75)%60)%10);
        loc->sector=(uint8_t)(((total%75)/10<<4)|(total%75)%10);
    }
    return *count;
}

static void resident_samples(ShipSoundState *sound, int32_t map[64], uint8_t *const *samples, SampleLoad load)
{
    unsigned i = 0;
    for (; samples[i]; ++i) {
        if (i >= 64) abort();
        map[i] = load(sound, samples[i]);
    }
    for (; i < 64; ++i) map[i] = map[0];
}

void ship_sim_resident_samples(ShipSoundState *sound, int32_t map[64], uint8_t *const *samples)
{
    resident_samples(sound, map, samples, ship_sound_sample_register);
}

void ship_sound_startup(ShipSoundStartup *startup)
{
    *startup->random=(uint32_t)GetRCnt(0xf2000001u)^0x12345678u;
    startup->sound->uploaded_bytes=0;
    ship_sound_initialize(startup->sound,startup->mode,startup->allocation_records);
    ship_sound_ready(startup->sound);
    ship_sound_reverb_enable(&startup->sound->reverb);
    ship_sound_reverb_activate(&startup->sound->reverb);
    ship_sound_reverb_depth(&startup->sound->reverb,0);
    resident_samples(startup->sound, startup->sample_map, startup->samples, upload_mono);
    for(unsigned column=0;column<2;++column)
        for(unsigned row=0;row<32;++row) {
            startup->current[row][column]=0;
            startup->target[row][column]=0;
        }
    ship_sound_scale(startup->sound,255);
}

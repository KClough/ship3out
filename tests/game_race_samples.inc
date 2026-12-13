static void service_race_samples(FILE *out,ShipSoundState *sound,int32_t map[64],const uint8_t header[48])
{
    static const unsigned counts[]={3,17,0};
    int32_t resident[47];memcpy(resident,map,sizeof resident);
    for(unsigned cycle=0;cycle<3;++cycle){
        unsigned count=counts[cycle];
        uint8_t *archive=(uint8_t *)temp;
        ship_heap_init(temp,0x30000,main_heap,0x20000);
        ship_heap_reset(archive,archive+0x20000);
        uint8_t *toc=archive+0x100,*number=archive+0x80;
        ship_asset_put32(number,57+count);
        uint8_t expected[17][64];
        for(unsigned i=0;i<count;++i){
            uint8_t vag[112];memcpy(vag,header,48);
            vag[12]=vag[13]=vag[14]=0;vag[15]=i?64:48;
            for(unsigned j=0;j<64;++j)expected[i][j]=(uint8_t)(i*71+j*13+cycle*19);
            for(unsigned j=0;j<4;++j){expected[i][j*16]=0x0c;expected[i][j*16+1]=j==3?3:0;}
            memcpy(vag+48,expected[i],64);
            uint8_t *source=archive+0x8000+i*256;unsigned bytes=i?112:96,packed=bytes;
            if(i&1){
                memset(source,0,128);unsigned bit=0;
                for(unsigned j=0;j<112;++j){
                    source[bit/8]|=(uint8_t)(0x80u>>(bit%8));++bit;
                    for(unsigned b=0;b<8;++b,++bit)if(vag[j]&(0x80u>>b))source[bit/8]|=(uint8_t)(0x80u>>(bit%8));
                }
                bit+=14;packed=(bit+7)/8;
            }else memcpy(source,vag,sizeof vag);
            ship_asset_put32(toc+i*12,0x8000+i*256);
            ship_asset_put32(toc+i*12+4,bytes);ship_asset_put32(toc+i*12+8,packed);
        }
        ship_archive_view(archive,toc,ship_asset_u32(number),count?count-1:UINT32_MAX);
        ship_race_samples_load(sound,map);
        assert(memcmp(map,resident,sizeof resident)==0);
        for(unsigned i=47;i<47+count;++i){
            assert(map[i]>=0&&map[i]<128);
            ShipSoundSample *sample=&sound->samples[map[i]];uint8_t actual[64];
            assert(sample->size==(count-1-(i-47)?64u:48u));
            spu_read_ram(sample->spu_addr,actual,64);
            assert(memcmp(actual,expected[count-1-(i-47)],64)==0);
            assert(fwrite(actual,sizeof actual,1,out)==1);
        }
        for(unsigned i=47+count;i<64;++i)assert(map[i]==map[0]);
        word(out,sound->uploaded_bytes);
        assert(fwrite(map,64*sizeof *map,1,out)==1);
        assert(fwrite(sound->samples,sizeof sound->samples,1,out)==1);
        sound_tables_capture(out,sound);
        word(out,ship_archive.next);
    }
}

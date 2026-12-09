/* Independent original-instruction/native music-selection state transitions.
 * This does not issue CD commands or establish playback/timer equivalence. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "sound_music.h"
static FILE *output;
static unsigned cases, captures;
static struct {
    uint32_t before;
    ShipMusicSelection state;
    uint32_t after;
} *input;
static void emit(uint32_t value)
{
    for (unsigned i=0;i<4;++i) assert(fputc((value>>(8*i))&255u,output)!=EOF);
}
static void begin(uint32_t remaining, uint32_t cursor, uint32_t random)
{
    emit(++cases);
    input->before=0xa5a5a5a5; input->after=0x5a5a5a5a;
    input->state=(ShipMusicSelection){remaining,cursor,random};
}
static unsigned select_track(void)
{
    ShipMusicSelection before=input->state;
    unsigned track=(unsigned)ship_music_select(&input->state);
    assert(input->before==0xa5a5a5a5 && input->after==0x5a5a5a5a);
    assert(track>=2 && track<=14);
    uint32_t bit=1u<<(track-2), available=before.remaining ? before.remaining : 0x1fffu;
    assert(available&bit);
    assert(input->state.remaining==(available^bit) && input->state.cursor==bit);
    assert(input->state.random==((before.random>>1)^(before.random<<3)));
    ++captures; emit(track); emit(input->state.remaining); emit(input->state.cursor); emit(input->state.random);
    return track;
}
int main(int argc, char **argv)
{
    assert(argc==2 && (output=fopen(argv[1],"wb")));
    input=calloc(1,sizeof *input); assert(input);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)input>UINT32_MAX); /* Test-only truncation guard. */
#endif
    /* Every legal availability subset, including refill and singleton cases. */
    for (uint32_t mask=0;mask<8192;++mask) {
        begin(mask,1u<<(mask%13),(mask*0x9e3779b9u)^0xffff0000u);
        select_track(); select_track();
    }
    const uint32_t randoms[]={0,1,2,0x80000000u,UINT32_MAX,0x12345678,0x55555555,0xaaaaaaaa};
    for (unsigned cursor=0;cursor<13;++cursor) for (unsigned r=0;r<8;++r) {
        begin(0,1u<<cursor,randoms[r]);
        for (unsigned cycle=0;cycle<4;++cycle) {
            uint32_t seen=0;
            for (unsigned i=0;i<13;++i) {
                uint32_t bit=1u<<(select_track()-2); assert(!(seen&bit)); seen|=bit;
            }
            assert(seen==0x1fff && input->state.remaining==0);
        }
    }
    assert(fclose(output)==0);
    free(input);
    printf("music selection: %u independent states, %u draw/state captures; all 13-bit subsets and four-cycle uniqueness checked\n",cases,captures);
}

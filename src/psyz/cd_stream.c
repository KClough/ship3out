/* libcd ring ownership over native buffers.
 * Ring routines use PSY-Z sources with native pointer owners; BCD arithmetic
 * follows retail 801649c4/80164ac8 (src/modern/UPSTREAM_NOTICE). */
#include <stdint.h>
#include <libcd.h>
#include "cd_stream.h"

_Static_assert(sizeof(StHEADER) == 32, "STR sector header");
int StMode;

StHEADER *StRingAddr, *ship_cd_stream_header;
uint8_t *StRingBase;
const uint8_t *StEmu_Addr;
uint32_t StEmu_Idx;
int32_t StRgb24, StRingIdx1, StRingIdx2, StRingIdx3;
volatile int32_t StRingSize;
int32_t StSTART_FLAG, StStartFrame, StEndFrame, StFinalSector, Stframe_no;
int16_t Stsector_offset;
int32_t StCdIntrFlag, StCHANNEL, CChannel, ship_cd_stream_state;

void StSetRing(u_long *address, u_long sectors)
{
    StRingAddr = (StHEADER *)address;
    StRingSize = (int32_t)sectors;
    StClearRing();
}
#include "../../third_party/psyz/decomp/src/libcd/c_002.c"
#include "../../third_party/psyz/decomp/src/libcd/c_004.c"
#include "../../third_party/psyz/decomp/src/libcd/c_005.c"
#include "../../third_party/psyz/decomp/src/libcd/c_007.c"
#include "../../third_party/psyz/decomp/src/libcd/c_008.c"
#include "../../third_party/psyz/decomp/src/libcd/c_009.c"
#include "../../third_party/psyz/decomp/src/libcd/c_010.c"

CdlLOC *CdIntToPos(int sector, CdlLOC *position)
{
    sector = (int32_t)((uint32_t)sector + 150u);
    int frames = sector / 75, minutes = frames / 60;
    int remainder = sector - frames * 75, seconds = frames - minutes * 60;
    position->sector = (uint8_t)(remainder / 10 * 16 + remainder % 10);
    position->second = (uint8_t)(seconds / 10 * 16 + seconds % 10);
    position->minute = (uint8_t)(minutes / 10 * 16 + minutes % 10);
    return position;
}

int CdPosToInt(CdlLOC *position)
{
    uint32_t minute = position->minute, second = position->second, sector = position->sector;
    uint32_t frames = ((minute >> 4) * 10 + (minute & 15)) * 60;
    frames += (second >> 4) * 10 + (second & 15);
    return (int32_t)(frames * 75 + (sector >> 4) * 10 + (sector & 15) - 150u);
}

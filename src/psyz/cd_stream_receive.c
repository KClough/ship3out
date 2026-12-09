/* Retail buffered StCdInterrupt (80162cc8); src/modern/UPSTREAM_NOTICE. */
#include "cd_stream.h"
#include <string.h>

void ship_cd_stream_buffered(int ready, uint8_t status, CdlLOC location, bool mdec_busy)
{
    if (StFinalSector == 1) return;
    if (StRgb24 && mdec_busy) {
        StCdIntrFlag = 1;
        ++StEmu_Idx;
        ship_cd_stream_state = 1;
        return;
    }
    if (ready == CdlDiskError) return;
    if (status & 4) {
        ship_cd_stream_state = 3;
        return;
    }
    ship_cd_stream_header = &StRingAddr[StRingIdx1];
    if (ship_cd_stream_header->id) {
        ++StEmu_Idx;
        ship_cd_stream_state = 4;
        return;
    }
    const uint8_t *sector = StEmu_Addr + (size_t)StEmu_Idx * 2048;
    memcpy(ship_cd_stream_header, sector, 32);
    ship_cd_stream_header->loc = location;
    if (StSTART_FLAG == 1 && StStartFrame &&
        (uint32_t)StStartFrame != (uint16_t)ship_cd_stream_header->frameCount) {
        ship_cd_stream_header->id = 0;
        ++StEmu_Idx;
        return;
    }
    if (StSTART_FLAG == 1 && StStartFrame) StSTART_FLAG = 0;
    if (ship_cd_stream_header->id != 0x160 ||
        ((ship_cd_stream_header->type >> 10) & 31) != CChannel) {
        StEmu_Idx = 0;
        ship_cd_stream_state = 5;
        ship_cd_stream_header->id = 0;
        return;
    }
    if (Stsector_offset != ship_cd_stream_header->secCount ||
        (Stframe_no && (uint32_t)Stframe_no != (uint16_t)ship_cd_stream_header->frameCount)) {
        Stframe_no = 0;
        Stsector_offset = 0;
        init_ring_status(StRingIdx2, (uint32_t)StRingIdx1 - (uint32_t)StRingIdx2);
        StRingIdx1 = StRingIdx2;
        ship_cd_stream_header->id = 0;
        ++StEmu_Idx;
        ship_cd_stream_state = 6;
        return;
    }
    if (!ship_cd_stream_header->secCount) {
        uint32_t frame = (uint16_t)ship_cd_stream_header->frameCount;
        Stsector_offset = 0;
        Stframe_no = (int32_t)frame;
        if (StEndFrame && frame >= (uint32_t)StEndFrame) {
            Stframe_no = 0;
            Stsector_offset = 0;
            init_ring_status(StRingIdx2, (uint32_t)StRingIdx1 - (uint32_t)StRingIdx2);
            StRingIdx1 = StRingIdx2;
            ship_cd_stream_header->id = 0;
            StSTART_FLAG = 1;
            if (StFunc2) StFunc2();
            if (StEmu_Addr) ++StEmu_Idx;
            ship_cd_stream_state = 7;
            return;
        }
        if ((uint32_t)StRingSize - (uint32_t)StRingIdx1 - 1u <
            (uint16_t)ship_cd_stream_header->nSectors) {
            if (!StEndFrame) {
                ship_cd_stream_header->id = 1;
                StSTART_FLAG = 1;
                if (StFunc2) StFunc2();
                if (StEmu_Addr) ++StEmu_Idx;
                ship_cd_stream_state = 8;
                return;
            }
            if (StRingAddr->id) {
                ship_cd_stream_header->id = 0;
                ++StEmu_Idx;
                ship_cd_stream_state = 9;
                return;
            }
            ship_cd_stream_header->id = 1;
            memmove(StRingAddr, ship_cd_stream_header, 32);
            StRingIdx1 = 0;
            ship_cd_stream_header = StRingAddr;
        }
        StRingIdx2 = StRingIdx1;
    }
    ship_cd_stream_state = 10;
    Stsector_offset = (int16_t)((uint16_t)Stsector_offset + 1u);
    StRingBase = (uint8_t *)StRingAddr + (size_t)StRingSize * 32 +
        (size_t)StRingIdx1 * 2016;
    bool final = ship_cd_stream_header->nSectors - 1 == ship_cd_stream_header->secCount;
    if (final) StFinalSector = 1;
    memcpy(StRingBase, sector + 32, 2016);
    ++StEmu_Idx;
    if (final) {
        Stsector_offset = 0;
        Stframe_no = 0;
        CChannel = StCHANNEL;
    }
    ship_cd_stream_header->id = 3;
    StRingIdx1 = (int32_t)((uint32_t)StRingIdx1 + 1u);
    if (StEmu_Addr && StFinalSector) data_ready_callback();
}

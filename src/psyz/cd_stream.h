#ifndef SHIP_PSYZ_CD_STREAM_H
#define SHIP_PSYZ_CD_STREAM_H
#include <stdbool.h>
#include <stdint.h>
#include <libcd.h>

/* Native provider for the unchanged PSY-Z ring routines' private contract. */
#ifndef LIBCD_STREAM_H
#define LIBCD_STREAM_H
extern StHEADER *StRingAddr;
extern volatile int32_t StRingSize;
extern int32_t StRingIdx1, StRingIdx2, StRingIdx3, StFinalSector;
extern int32_t Stframe_no, StCdIntrFlag, StEndFrame, StStartFrame, StSTART_FLAG;
extern int32_t StRgb24, StMode, StCHANNEL, CChannel;
extern int16_t Stsector_offset;
extern void (*StFunc1)(void), (*StFunc2)(void);
int init_ring_status(int32_t start, uint32_t count);
void data_ready_callback(void);
#endif

/* StSetRing owns sectors * 2048 writable bytes: sectors * 32 bytes of
 * headers, then 2016-byte payload slots. Completion publishes before calling
 * StFunc1 and clears StFinalSector after it returns. */
extern CdlLOC previous_frame_location;
extern int next_frameid;

/* Buffered 80162cc8 receiver. The caller owns aligned 2048-byte source
 * sectors and supplies ready/MDEC observations and a defined location.
 * StSetStream clears the source; callbacks must not leave stale owners.
 * Timed drive interrupts and asynchronous DMA remain separate. */
extern const uint8_t *StEmu_Addr;
extern uint32_t StEmu_Idx;
extern StHEADER *ship_cd_stream_header;
extern uint8_t *StRingBase;
extern int32_t ship_cd_stream_state;
void ship_cd_stream_buffered(int ready, uint8_t status, CdlLOC location, bool mdec_busy);

extern CdlCB CD_cbsync, CD_cbready;
#endif

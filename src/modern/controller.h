#ifndef SHIP_MODERN_CONTROLLER_H
#define SHIP_MODERN_CONTROLLER_H
#include "frame.h"
#include <stdint.h>

/* Retail PadCalibration, one record per pad (80175d64). */
typedef struct {
    int16_t twist_center,twist_dead,twist_scale;
    int16_t button_dead,button_scale;
    int16_t stick_center,stick_dead,stick_scale;
} ShipPadCalibration;

/* Bytes of one PadInitDirect port buffer as the poll stores it: status,
 * type, then either one pad or four eight-byte multitap slots. */
enum { SHIP_CONTROLLER_RECORD_BYTES=40 };

/* Controller-poll state. Retail addresses: current 801d5488, history ring
 * 801d54d8, read/write indices 80175d48/80175d4c, published write index
 * 80175d50, store delay/counter 80175d54/80175d58, clock 801d59e8,
 * calibration 80175d64 and the two-plane axis history 80175de8. Critical
 * sections use the frame owner's nesting counter (800eee18/800eee64). */
typedef struct {
    uint8_t current[2][SHIP_CONTROLLER_RECORD_BYTES];
    uint8_t history[16][2][SHIP_CONTROLLER_RECORD_BYTES];
    uint16_t current_airbrakes[2], history_airbrakes[16][2];
    int32_t read_index,write_index,published,delay,counter,clock;
    ShipPadCalibration calibration[8];
    int16_t axes[2][8][4];
} ShipControllerPoll;

/* 801202f0: copies the oldest history record into current and advances the
 * read index unless it reached the published index; returns 1 if copied.
 * Like retail it leaves through ExitCriticalSection, not ship_frame_leave. */
int32_t ship_controller_take(ShipControllerPoll *poll,ShipFrame *frame);
/* 801203f0: the record for pad 0..7 (port pad>>2, multitap slot pad&3), with
 * analog/twist axes and twist buttons calibrated in place; NULL outside 0..7
 * or for slots 1..3 of a connected non-multitap port. */
uint8_t *ship_controller_pad(ShipControllerPoll *poll,int32_t pad);
/* 80120988: copies eight pad bytes (or zeros for NULL source) to record and
 * mirrors the type code at bytes 8..9; unknown codes become released
 * digital buttons and centred axes. record holds ten bytes and is non-null:
 * retail would dereference address zero, which no caller passes. */
void ship_controller_record(uint8_t *record,const uint8_t *source);
/* 80120b18: twist and button calibration for pad 0..7 (others ignored).
 * Twist dead/end bytes at or above 128 mean 127/128. A zero twist range or
 * button_end+1==button_dead is retail's divide-by-zero trap: abort. */
void ship_controller_calibrate(ShipControllerPoll *poll,uint32_t pad,int8_t center,uint8_t dead,uint8_t end,uint8_t button_dead,uint8_t button_end);
/* 801208b8: the poll clock, read inside a critical section. */
int32_t ship_controller_clock(ShipControllerPoll *poll,ShipFrame *frame);
/* 8012091c: stores the history delay and restarts its counter. */
void ship_controller_delay(ShipControllerPoll *poll,ShipFrame *frame,int32_t delay);
/* 80120954: publishes the current write index to ship_controller_take. */
void ship_controller_publish(ShipControllerPoll *poll,ShipFrame *frame);
#endif

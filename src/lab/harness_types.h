#ifndef SHIP_HOST_HARNESS_TYPES_H
#define SHIP_HOST_HARNESS_TYPES_H

#include "wipe/dev.h"
#include "../host/machine.h"

/* --- dev: the harness's window side (wipe/dev.h) ------------------------- */
enum { DEV_MACHINES = MACHINE_COUNT }; /* main's MAX_MACHINES; the reference is machine 0 */
typedef struct {
    char      name[300];
    bool      used, live;
    Machine   machine[DEV_MACHINES];
    pid_t     snapshot[DEV_MACHINES]; /* G's parked process */
    bool      marked;
    DemoMark  mark;
} DevSlot;

typedef enum { DEV_UNTIL_NONE, DEV_UNTIL_FRAME, DEV_UNTIL_RACE, DEV_UNTIL_SCREEN, DEV_UNTIL_PHASE, DEV_UNTIL_MENU,
               DEV_UNTIL_FINISH, DEV_UNTIL_DIFFER } DevUntil;

typedef struct {
    bool      on, live, autopilot, rescue;
    unsigned  warp;      /* `warp` sections per race update; 0 off */
    unsigned  pickup;    /* `pickup` given to port 0's ship; 0 off */
    unsigned  unplugged; /* `unplug` port mask */
    uint32_t  pad;
    int       pad_turns;              /* turns `pad` is held; -1: until the next */
    unsigned  steps;
    DevUntil  until;
    uint32_t  until_value;
    unsigned long until_left;         /* turns `until` may still run */
    uint32_t  until_pictures;         /* `differ`: picture differences when it began */
    char      until_note[DEV_MACHINES][64]; /* and each semantic comparison's note */
    char      until_text[64];
    uint32_t  ask[DEV_MACHINES];      /* DEV_SAVE/DEV_LOAD for each machine's next ask */
    int       saving[DEV_MACHINES];   /* the slot its DEV_SAVE fills, or -1 */
    DevSlot   slot[DEV_SLOTS];
    uint32_t  loads;                  /* snapshots loaded: a race demo being recorded ends at one */
    unsigned back, time_key, seek;
    bool review, bookmark;
    char practice[300];
} Dev;

#endif

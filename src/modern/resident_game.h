/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_RESIDENT_GAME_H
#define SHIP_MODERN_RESIDENT_GAME_H
#include <libgte.h>
#include "roster_entry.h"
#include "racer.h"
#include "ship.h"
#include "recording.h"
#include "resident_basics.h"
#include <stddef.h>
#include <stdint.h>

/* 80102c44 / 80104858 / 801048f8. Recording is explicitly owned storage;
 * the M racer has native pointer fields and must NOT be byte-cast to a
 * 932-byte retail racer.
 * Each live bit buffer is writable for 0x3000 bytes. */
typedef struct {
    Racer *racers;
    Recording *local[15], *remote[15];
    uint16_t count;
    const RosterEntry *setup;
    const uint8_t *classes, *ships;
    const uint16_t (*views)[3];
    uint32_t seed_a, seed_b;
    int32_t viewed, phase;
    uint8_t no_local_start;
    int32_t *selected, *remote_pending, *remote_mode;
} ShipRecordingInit;
void ship_recording_initialize(const ShipRecordingInit *, int32_t index, Recording *);
void ship_recording_begin_remote(const ShipRecordingInit *);
void ship_recording_begin_local(const ShipRecordingInit *, int32_t mode);

/* 80118e44. The native arena owner stores actual host pointers, never
 * 32-bit guest addresses; count is retained as the original 32-bit scalar. */
typedef struct {
    uint8_t *base;
    uint32_t capacity, cursor;
} ShipResidentPool;
void ship_resident_pool_register(ShipResidentPool pools[3], int32_t slot,
                                 uint8_t *base, int32_t bytes);

/* 8011edf8: only the divide-by-zero behavior of the original dead modulo is
 * observable. Returns count for nonzero divisors; zero aborts loudly. */
int32_t ship_legacy_count_guard(VECTOR position, int32_t count);

/* 8012e348: swap byte pairs at the original tag-defined offsets. Unknown
 * tags report through an actual caller-supplied error hook, never a fake
 * success. */
int32_t ship_primitive_swap(uint8_t *record,
                            void (*bad_kind)(uint8_t kind, void *context),
                            void *context);

/* 80134bf0: true when no type-zero, non-destroyed racer is present. */
int32_t ship_racers_all_inactive(const Racer *racers, uint16_t count);

/* 80134aa4: actual native linked owners, not old guest address tokens. */
typedef struct { uint32_t unused[17], value; } ShipSceneSelectionSub;
typedef struct { uint32_t unused[8]; ShipSceneSelectionSub *sub; } ShipSceneSelection;
void ship_scene_select(ShipSceneSelection *record, ShipSceneSelection **selected,
                       int32_t blocked, uint32_t value);

/* 8011a9d4: eight caller-owned two-by-three u16 button tables. This
 * operation initializes fixed-width inputs; no SDK or pad-device state. */
typedef struct { uint16_t *table[8]; } ShipControllerMasks;
void ship_controller_masks_initialize(const ShipControllerMasks *);
#endif

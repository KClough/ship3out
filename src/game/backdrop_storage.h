/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_BACKDROP_STORAGE_H
#define SHIP_GAME_BACKDROP_STORAGE_H
#include <libgte.h>
#include "backdrop.h"
#ifndef SHIP_NO_DISPLAY
#include <libgpu.h>
#endif
#include "event_script.h"
#include "heap_blk.h"
#include "object_header.h"
#include "wipe/gte.h"

typedef struct ShipBackdropBounds ShipBackdropBounds;
struct ShipBackdropBounds {
    VECTOR position[2];
    enum { SHIP_BACKDROP_BOUND_OWNER, SHIP_BACKDROP_BOUND_RADIUS } kind;
    union { const ShipBackdropBounds *owner; uint32_t radius; } result;
};
typedef struct ShipBackdropLifetimes {
    uint16_t sprites[4][64], objects[4][9];
} ShipBackdropLifetimes;
typedef struct {
    BackdropState state;
#ifndef SHIP_NO_DISPLAY
    TILE *tiles;
    POLY_G4 *quads;
#endif
    ShipBackdropBounds bounds;
    ShipBackdropLifetimes lifetimes;
} ShipBackdropStorage;

/* 801409b0 as called by 8013d888: exact TANK2/TANK6 prefix searches, selectors
 * 3/1, last present model supplies radius. Missing positions/pads survive.
 * Neither model: original incoming s0 is the bounds-owner address (8013dd34),
 * not an unwritten radius. Preserve it as a tagged native owner pointer.
 * Each present model satisfies ship_model_bounds' five-match contract. */
void ship_backdrop_bounds(ShipBackdropBounds *, ObjectHeader *head, Gte *);
/* 8013d888. Real heap/RNG and event-script fountain registration; freshly
 * allocated pools, no clearing of untouched scalar/backing state. Previous
 * allocations remain caller-owned until actual teardown. Heap must fit.
 * Display builds own 514 TILEs/74 G4s, but bank strides are tile_count/poly_count
 * (256/36), not 257/37; the extra two packets are spare backing, not a bank
 * stride. All builds consume the 512 tile styles' RNG draws before fountain
 * registration. Each fountain owns 65/10 rows, of which 64/9 respawn. */
void ship_backdrop_init(ShipBackdropStorage *, heap_blk *, uint32_t *random_state,
                        ObjectHeader *head, const EventScript *, int16_t count, Gte *);
#endif

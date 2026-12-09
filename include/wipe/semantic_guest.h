/* Semantic extraction from guest RAM, for E (the GooseStation core's RAM).
 * Observation only: it reads RAM at lifecycle probes and never changes state,
 * time, RNG or input. */
#ifndef WIPE_SEMANTIC_GUEST_H
#define WIPE_SEMANTIC_GUEST_H

#include "wipe/link.h"

#include <stddef.h>
#include <stdint.h>

/* Lifecycle probes in race session 8012268c. Setup only arms a start;
 * the first inner-loop entry after it establishes the race-time origin. */
#define SEM_PC_SESSION_ENTER 0x8012268cu
#define SEM_PC_START_SETUP   0x80123060u
#define SEM_PC_START         0x8012324cu
#define SEM_PC_UPDATE        0x80123250u
#define SEM_PC_SESSION_EXIT  0x801247fcu

/* Guest owners read by the extractor. Field offsets are in
 * wipe/semantic_fields.h. */
#define SEM_GUEST_SHIPS       0x801d7038u   /* Ship * */
#define SEM_GUEST_SHIP_COUNT  15u
#define SEM_GUEST_SHIP_BYTES  0x16cu
#define SEM_GUEST_SHIP_INDEX  0x15au
#define SEM_GUEST_RACERS      0x801910e0u   /* Racer[] */
#define SEM_GUEST_RACER_COUNT 0x80198628u   /* u16 */
#define SEM_GUEST_RACER_MAX   16u
#define SEM_GUEST_RACER_BYTES 0x3a4u
#define SEM_GUEST_CIRCUIT     0x801985d4u   /* Circuit * */
#define SEM_GUEST_CIRCUIT_BYTES         0x18u
#define SEM_GUEST_CIRCUIT_SECTION_COUNT 0x08u
#define SEM_GUEST_CIRCUIT_SECTIONS      0x14u
#define SEM_GUEST_SECTION_BYTES         0x40u
#define SEM_GUEST_ROUTE_COUNT   0x801973c0u /* s32; numbered lap routes */
#define SEM_GUEST_RACER_CAMERA   0x368u     /* ViewCamera * in the Racer row */
#define SEM_GUEST_CAMERA_BYTES   0x20u
#define SEM_GUEST_CAMERA_OBJECT  0x00u      /* ViewObject * in the ViewCamera */
#define SEM_GUEST_OBJECT_BYTES   0x50u
#define SEM_GUEST_OBJECT_MATRIX  0x44u      /* MATRIX * in the ViewObject */
#define SEM_GUEST_MATRIX_BYTES   0x20u
#define SEM_GUEST_WEAPONS        0x801d4b08u   /* Weapon * */
#define SEM_GUEST_WEAPON_COUNT   30u
#define SEM_GUEST_WEAPON_BYTES   0x60u
#define SEM_GUEST_VOICES         0x801d63ecu   /* SpuChannel[24] */
#define SEM_GUEST_VOICE_BYTES    0x24u
#define SEM_GUEST_SLOTS          0x801d674cu   /* SfxSlot[24] */
#define SEM_GUEST_SLOT_BYTES     0x20u
#define SEM_GUEST_SOUND_COUNT    24u

/* Where the extraction reads: the guest's 2 MB RAM and the BIOS RNG the
 * machine ran. A source must stay valid for the life of the run. */
typedef struct {
    const uint8_t *ram;
    uint32_t ram_size;
    uint32_t (*bios_rand_state)(void *context);
    uint32_t (*bios_rand_draws)(void *context);
    void *context;
} SemGuestSource;

/* Points the extraction at a machine's RAM and RNG. The caller drives
 * semantic_guest_probe at the lifecycle PCs. */
void semantic_guest_use(const SemGuestSource *source);

/* One lifecycle sample. `field` is the machine's vertical-blank/frame count at
 * the probe. */
void semantic_guest_probe(uint32_t pc, uint32_t field);

/* Moves the samples taken since the last call to `out`, returning the
 * bytes written. Samples that did not fit are reported by the parent as a
 * malformed stream: the buffer holds whole samples only and an overflow
 * replaces the frame's samples with a single overflow marker. */
size_t semantic_guest_take(uint8_t *out, size_t room);

#define SEM_FRAME_BYTES_MAX LINK_MAX_SEMANTIC

#endif

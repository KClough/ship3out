#ifndef SHIP_GAME_OUTPUT_LIST_H
#define SHIP_GAME_OUTPUT_LIST_H
#include <libgte.h>
#include "effects.h"
#include "game_visibility.h"
#include "heap.h"
#include "output_list_entry.h"
#include "sound_geometry.h"

typedef struct {
    OutputListEntry *records;
    int32_t *free_indices, *reusable_indices;
    int32_t count, free_count, reusable_count;
    Section *section;
} ShipOutputList;

typedef struct {
    Circuit *circuit;
    ShipEventStorage *events;
    uint32_t *random;
    ShipSoundState *sound;
    const ShipSoundSpatial *spatial;
    const ViewCamera *first_camera, *second_camera;
    int32_t alternate;
    uint8_t section_suppressed;
} ShipOutputStep;

/* 8011e054/8011fe24: fresh native-size allocations, count 127 for modes
 * 7/20/21 (routes 114/420/349), otherwise 3. Special modes require a linked
 * section with the requested route, as retail does. Only kind is reset. */
void ship_output_init(ShipOutputList *, heap_blk *, Circuit *, uint8_t mode);
void ship_output_reset(ShipOutputList *);
/* 8011e1c4: ascending classification, then the real particle free-list rebuild.
 * Records [0,count) are visited; the allocated spare record is excluded. */
void ship_output_rebuild(ShipOutputList *, ShipParticleStorage *);
/* 8011e69c: section/circuit and valid palette indices are actual owner inputs. */
void ship_output_section(ShipOutputList *, Circuit *, uint32_t *, uint8_t suppressed);
/* 8011e964: count zero is the original division trap, not a no-op. */
void ship_output_radial(ShipOutputList *, uint32_t *, VECTOR, int32_t count);
/* 8011ec6c: a claimed record requires nonzero lifetime for intensity / life. */
void ship_output_glow(ShipOutputList *, VECTOR, int32_t mode, uint8_t red,
                      uint8_t green, uint8_t blue, int32_t intensity, int32_t life);
/* 8011ee24: one original update. Sound uses the real primary camera and any
 * secondary camera, then radial/glow insertions may affect later rows in this
 * same visit. The user-approved G-only exception defines ONLY the fourth byte
 * of the two local color buffers as zero; all other writes/order are retained. */
void ship_output_update(ShipOutputList *, const ShipOutputStep *);
typedef struct {
    int32_t position[3];
    uint8_t kind, fade, size, color[3];
} ShipOutputSprite;

typedef struct {
    ShipOutputSprite records[127];
    int32_t count;
    bool eligible;
} ShipOutputSample;

void ship_output_sample(ShipOutputSample *, const ShipOutputList *, const Racer *,
                        uint32_t state, const ShipWatchVisibility *);
/* 8011f628: actual selected section, indexed racer and global state inputs.
 * Explicit camera projects rows; effects->camera is the separate flare view.
 * Halfword positions wrap; kind 7 accumulates the previous assigned vertex,
 * even when that projection was culled. Approved G-only contracts: abort if
 * eligible kind 7 has no prior vertex, and helper-local color CODE is zero.
 * No camera/GTE far-color or scratch reset. Records and index lists unchanged. */
void ship_output_render(const ShipOutputSample *, ShipEffects *, const ViewCamera *);
#endif

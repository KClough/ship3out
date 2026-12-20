/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_MODEL_INSTANCES_H
#define SHIP_GAME_MODEL_INSTANCES_H
#include <libgte.h>
#include "object_header.h"
#include "gte_native.h"
#include "scene.h"
#include "ship.h"
#include "quad_texture.h"
#include "heap_blk.h"
#include "texture_store.h"
#include <stddef.h>
#include <stdint.h>

/* Native owner of one retail 0xCC-byte DAT_801def08 slot (three per racer).
 * Field names give retail offsets of the logical backing only; the native
 * layout is not serialized. The retail trail resource for racer n starts
 * at slot 3n and uses that slot's `model`. Retail +0x00..+0x03 and
 * +0x74..+0xcb have no native counterpart: retail model load, clone,
 * attach, trail, draw, restart and replay never access them. */
typedef struct ShipRaceSlot ShipRaceSlot;
struct ShipRaceSlot {
    ObjectHeader *model;          /* +0x04 */
    MATRIX composed;             /* +0x08, 800e8514 */
    MATRIX local;                 /* +0x28 */
    MATRIX world;                 /* +0x48 */
    ShipRaceSlot *parent;         /* +0x68 */
    ShipRaceSlot *sibling;        /* +0x6c */
    ShipRaceSlot *child;          /* +0x70 */
};

/* 8012e408: allocates header and transform from DAT_8018f098 (retail order).
 * Copies name, counts, borrowed vertex table/primitive bytes, XZ radius and
 * the whole transform (including its parent link); `next` is NULL. Retail
 * fatal allocation diagnostics abort. */
ObjectHeader *ship_model_instance_clone(const ObjectHeader *);
/* 801316a0: complete finite embedded-transform chain, with actual decoded
 * table/record/next owners. One rear allocation in heap; headers, transforms,
 * packed tables and full resident primitive dialect (1..23 except 9) are deep
 * copied, and internal owners rebuilt at native alignment. PSX race previews
 * borrow immutable vertex tables and non-root records from the class chain.
 * Parent links remain the source identities even within the chain. Caller
 * frees the returned head once. NULL source returns NULL without allocation;
 * unsupported primitives and allocation failure abort. No partial byte spans
 * or bare-transform sources (not admitted by retail's relocation walk). */
ObjectHeader *ship_model_chain_copy(heap_blk *heap, const ObjectHeader *source);
/* 80131858: kind-2/4 page and palette from the actual shared texture store;
 * target + unsigned texture index - base narrows to signed16. Palette coarse
 * x uses signed >>4 without a six-bit mask; flags OR 4 and other bytes survive.
 * Other kinds use 8015b5fc's stride (zero outside 1..8). Only reached texture
 * and palette slots must name backed owners; negative/out-of-range slots abort. */
void ship_model_palette_remap(VariableRecordList *, int16_t base, int16_t target,
                               const ShipTextureStore *store);
/* 80131000: two extreme vertices over (vertex_count+2)&~1 decoded entries,
 * initial x -125/+125, y/z 0. Writes xyz only; pads survive. */
void ship_model_pair_bounds(const ObjectHeader *, SVECTOR out[2]);
/* 801312d0: centroid of the first record whose flags intersect `mask`;
 * xyz zero without a match. Bad primitive kinds abort (retail fatal). */
void ship_model_origin(const VariableRecordList *, uint8_t mask, SVECTOR *out);
/* 8015bd38: total primitive bytes; kinds outside 1..8 contribute and
 * advance zero bytes, exactly as retail. */
int32_t ship_model_primitive_bytes(const VariableRecordList *);
/* 80130cec: links slots index..index+2 to models[index..index+2], sets every
 * model transform's parent, copies transforms into `world`, offsets child
 * translations by the root's (x added, y/z subtracted, wrapping) and gives
 * children a zero-angle local rotation through the real GTE sequence with
 * zero translation. Root local, matrix pads and other slot bytes survive. */
void ship_model_chain_attach(int16_t index, TransformObject *parent,
                             ShipRaceSlot *slots, ObjectHeader *const *models, Gte *);
/* 801516ec: every record's flag byte becomes 5 with mode set (retail's low
 * byte of a2), else 1. Kinds 1/3 set vertex 0, kind 5 vertices 0..2 and
 * kind 7 vertices 0..3 to (shade, 0x40 + v, 0x40 + v), where shade =
 * min((rsin(phase * 0x8c) >> 5) + 0x80, 255). Kinds outside 1..8 advance
 * zero bytes, so later iterations revisit that record, as in retail. Retail
 * takes the scene entry index (DAT_801d7344) whose node owns the list. */
void ship_model_shade_pulse(VariableRecordList *, int16_t phase, uint8_t mode);
/* PAL 2X-8X scene ramps, not retail: the phase a list's next shade pulse
 * will use, noted by each writer. Instances share their model's records, so
 * the last writer's note stands, as its pulse does. */
void ship_model_shade_pulse_note(const VariableRecordList *, int16_t next_phase);
bool ship_model_shade_pulse_next(const VariableRecordList *, int16_t *next_phase);
/* 8015191c: every kind-4 record's red/green/blue (bytes 0x14..0x16) become
 * min((rsin(phase * 128 + (value >> 2)) >> 5) + 0x80, 255), where value is
 * the table entry named by byte 0x10 (its first vertex): unknown_02 when the
 * index is even, unknown_04 when odd. Kinds outside 1..8 advance zero bytes.
 * An index past the (vertex_count + 2) & ~1 decoded entries (retail reads
 * past the table) aborts. */
void ship_model_light_pulse(VariableRecordList *, int16_t phase);
/* 8015752c: every kind-2 and kind-4 record takes texture `source` (DAT_801a4b90):
 * halfword 2 becomes source, halfwords 4/6 the texture's header halfwords 4/2,
 * and its six (kind 2) or eight (kind 4) UV bytes move from texture
 * `destination`'s u/v origin (bytes 0x16/0x18) to source's, keeping the low
 * byte. The count is read once. Kinds outside 1..8 advance zero bytes. A
 * source or destination outside the table or naming an empty slot (retail
 * reads past or through it) aborts once a kind-2/4 record is reached. */
void ship_model_texture_rebase(VariableRecordList *, int16_t source, int16_t destination,
                               const QuadTextureResource *const *textures, size_t texture_count);
/* 80157398: with a nonzero flag and control bit 2 (DAT_80173ae8) clear,
 * returns 0 untouched. Otherwise texture = (s16)(base + selector), where base
 * is DAT_801eaa04 and selector is -1 with a flag, else ((s32)control / 6) & 15.
 * Every kind-2/4 record gets halfword 2 = texture, flag byte 4, halfword 4 =
 * the texture's header halfword 4 and halfword 6 = PSY-Z GetTPage(header
 * halfword 0, 1, unknown_0e, unknown_10). Kinds outside 1..8 advance zero
 * bytes; returns 1. A texture outside the table or naming an empty slot
 * (retail reads past or through it) aborts once a kind-2/4 record is reached. */
int32_t ship_model_texture_stamp(VariableRecordList *, int16_t flag, uint32_t control, uint16_t base,
                                 const QuadTextureResource *const *textures, size_t texture_count);
/* 80157a98: for each of the first count grid slots (byte 0x85 of the setup
 * at DAT_801d1b7c), ship = ship_by_slot[slot] (racer_ship_by_slot): entry
 * 53 + ship of the scene entries (DAT_801d7344) gets a clone of class model
 * entry 45 + cls, then entry 76 + ship a clone of 68 + cls, where cls is the
 * ship's class (DAT_801d7038). Each clone's transform parent becomes parent
 * (retail passes DAT_801d734c.object) and its entry's unknown_04 clears;
 * unknown_06 survives. Entries 45..52 and 68..75 hold the eight class models
 * 8013199c installs. A count past 16, a ship past 14 or a class past 7
 * (retail reads past the slots, ships or class models) aborts, as do the
 * clone's allocation failures. */
void ship_racer_model_clones(SceneNodeEntry entries[92], TransformObject *parent,
                             const uint8_t ship_by_slot[16], uint8_t count, const Ship ships[15]);
#endif

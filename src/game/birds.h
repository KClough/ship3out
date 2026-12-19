/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_BIRDS_H
#define SHIP_GAME_BIRDS_H
#include <libgte.h>
#include <stdbool.h>
#include <stdint.h>
#include "bird.h"
#include "game_renderer.h"
#include "heap_blk.h"
#include "hud_packets.h"
#include "racer.h"
#include "random_records.h"
#include "ship.h"
#include "track.h"
#include "view.h"
#include "wipe/gte.h"

/* 32 wing frames, written by the model builders 800fc048 (801884a8) and
 * 800fab34 (80187d14): rows at +i*16 and +0x200 + i*16, each holding two
 * corner xyz triples at halfwords 0..2 and 4..6. */
typedef struct ShipBirdFrame {
    int16_t first[4];
    int16_t second[4];
} ShipBirdFrame;
typedef struct ShipBirdFrames {
    ShipBirdFrame left[32];
    ShipBirdFrame right[32];
} ShipBirdFrames;

/* Placement setups and species models. The counts come only from
 * ship_bird_init's track table: 16 gulls, 17 gulls or 16 bbirds, so at most
 * 16 setups. 80188114/80188120 are omitted: retail only ever zeroes them. */
#define SHIP_BIRD_SETUPS 16
#define SHIP_BIRD_GULLS 17
#define SHIP_BIRD_BBIRDS 16

/* The bird table. Entries are 0xcc-byte BirdEntry records (wider
 * natively); `state` points at the entry's ShipBirdRecord. All arithmetic
 * wraps at 32 bits as the original ADDU/SUBU/MULT sequences do. */
typedef struct ShipBirds {
    BirdEntry *entries;     /* *DAT_8018811c */
    int32_t count;           /* DAT_80187ce8 */
    const Circuit *circuit;  /* *DAT_801985d4 */
    uint32_t *random;        /* cosmetic_random (80173a94), drawn by 80104aa0 */
    Gte *gte;                /* SquareRoot0 writes LZCS/LZCR */
    int32_t walk_mode;       /* DAT_801d1b80, read by the 8012ed50 walk */
    int32_t gull_count;      /* DAT_80188118 */
    int32_t bbird_count;      /* DAT_801883a4 */
    BirdSetup setups[SHIP_BIRD_SETUPS];          /* DAT_801879e4 */
    ObjectHeader *gull_models[SHIP_BIRD_GULLS];   /* DAT_80188224 */
    ObjectHeader *bbird_models[SHIP_BIRD_BBIRDS];   /* DAT_801883a8 */
    ShipBirdFrames gull_frames;                   /* DAT_80187d14 */
    ShipBirdFrames bbird_frames;                   /* DAT_801884a8 */
} ShipBirds;

/* 800f8b78: resets entry `index`: bird id = index, bytes 2/5/0xb2/0xb3,
 * position, 0x30-0x38, 0x40-0x48, angles, 0xac-0xb0 and 0xb8 cleared. Six
 * draws then give 0x60/0x64/0x68 = (r & 0x7ff) - 0x3ff and 0x70/0x74/0x78 =
 * (r & 0x1ff) - 0xff, in that order. */
void ship_bird_reset(ShipBirds *birds, int32_t index);

/* 800f8cd4: turns the bird toward its velocity 0x40/0x44/0x48. Yaw error
 * -ratan2(x, z) - angle_x wraps into -0x800..0x800 at 0xac and moves yaw by
 * error >> 3. Unless byte 0xb2 is set (which zeroes 0xae and pitch), pitch
 * error -ratan2(y, SquareRoot0(x*x + z*z)) - angle_y lands at 0xae and moves
 * pitch by error >> 4. Unless byte 0xb3 is set (which zeroes 0xb0 and roll),
 * roll rate 0xb0 gains 8014b6a4(0xac, 4) less half itself and roll keeps
 * seven eighths after adding it. */
void ship_bird_turn(ShipBirds *birds, BirdEntry *bird);

/* 800f8e2c: places entry `index` on the starting grid at 801733cc: the
 * section's position, 0x3000 higher, then -heading * row and across *
 * (column - 3), each scaled by 2048 >> 12. The cell holding index + 1 fixes
 * row and column; a later row wins. Aborts when no cell holds index + 1: the
 * original then reuses its caller's registers. No shipped caller reaches the
 * grid: 800f901c places by grid only in mode 4, and its callers pass setup
 * counts 1..3 or 3. */
void ship_bird_grid_place(ShipBirds *birds, int32_t index, VECTOR heading, VECTOR across);

/* 800f96d0: one draw, then entry `index` picks its target. Mode (byte 5) 2
 * finds the section's first face with flag bit 0; an odd draw steps one face
 * back and takes point 2 toward point 3, an even draw steps two forward and
 * takes point 1 toward point 0. A second draw s & 0xff moves the target by
 * delta * s >> 8, and 0x60/0x64/0x68 clear. Other modes take point 0 of the
 * entry's face. Aborts when the scan or step leaves the circuit's faces. */
void ship_bird_choose_target(ShipBirds *birds, int32_t index);

/* 800f9b6c: drift velocity. A leader (group -1) of kind (byte 6) 1 heads
 * along its section at speed 0xa0: d * speed / |d| (8014b614) to 0x80-0x88
 * and 0x40-0x48, after its section walks (8012ed50) to its position. A
 * follower of nonzero kind copies its leader's 0x80-0x88 into 0x40-0x48.
 * Aborts when that magnitude (SquareRoot0 of the wrapped |d|^2) is zero,
 * where the original's divide traps, and when a follower's group is
 * neither -1 nor an entry, which 800f901c never stores and the original
 * would read outside the table. */
void ship_bird_drift(ShipBirds *birds, BirdEntry *bird);

/* 800fa364: for every entry whose group or bird id equals `id`, selector
 * (low byte) 0 stores `value` as its record's mode, 1 sets 0xa2 to one draw
 * & value plus value >> 1, 2 and 3 store bytes 2 and 3. Other selectors do
 * nothing; only selector 1 draws, once per matching entry. */
void ship_bird_signal(ShipBirds *birds, int32_t id, int32_t selector, int32_t value);

/* 800fb958: one step of the bird's flight mode (record mode). A leader in
 * mode 0 draws, and on draw & 0x7f == 4 enters mode 2 and signals its group
 * (800fa364 selector 0). Then, by the (reread) mode:
 *   0, 1, 2: an idle record (b == 0) takes a/b/c = 31/4/1. Mode 1 draws and
 *            on draw & 0x3f == 4 with byte 0 == 1 enters mode 2.
 *   2:       target mode (byte 5) 2 lands within 3 of the target on every
 *            axis (8014b3d4); others land within 1 of, or above, point 0 of
 *            the entry's face. Landing enters mode 4 at that spot plus
 *            0x60/0x68 and clears 0x30-0x38 and 0x40-0x48.
 *   4:       draws a phase; phase 1 on an idle record takes 4/4/1. A second
 *            draw & 0x1ff == 0 enters mode 3 with 0xa2 = 63.
 *   3, 5:    an idle record takes 31/8/1; 0xa2 counts down (wrapping at 16
 *            bits) and at <= 0 returns to mode 0, or 1 when byte 0 is set.
 * Point indices follow the circuit invariant. */
void ship_bird_mode_step(ShipBirds *birds, BirdEntry *bird, ShipBirdRecord *record);

/* 800fb284: velocity for the bird's mode, through the SDK VectorNormal
 * (8015fbdc) in the birds' GTE. In mode 0 a leader circles 0x50-0x58 at
 * radius 2048 (rsin/rcos >> 1 of 0xa2, which advances 16): the delta goes to
 * 0x80-0x88 and delta * 0xa0 >> 12 to 0x40-0x48, after a VectorNormal whose
 * result is unused. A follower copies its leader's 0x80-0x88 the same way
 * while the leader's record is in mode 0, and aborts when its group is
 * neither -1 nor an entry. Bytes 0xb2/0xb3 clear, then:
 *   1: radius 1024 around 0x50-0x58 + 0x70-0x78 (0xa4 advances 16); the
 *      delta to 0x80-0x88 and 0x40-0x48; draw & 0xf == 1 redraws 0x70-0x78.
 *   2: unit vector to target + (0x60, 0, 0x68), times 0xa0 >> 12.
 *   3: as 1 but normalised: unit to 0x80-0x88, times 0xa0 >> 12.
 *   4: as 2 at >> 13. Target mode 1 redraws 0x60-0x68 on draw & 0x1f == 4.
 *      Below the target y, 0x44 = 0x400; else draw & 0x1f == 4 sets 0x34 =
 *      -0x800, otherwise 0x44, 0x34 clear and y = target y. 0xb2/0xb3 = 1.
 *   5: the mode-1 point without advancing; its delta goes to 0x40-0x48. */
void ship_bird_steer(ShipBirds *birds, BirdEntry *bird, ShipBirdRecord *record);

/* 800fc688, identical 800fc7b0: the per-frame callback. Kind (byte 6) 0
 * steps the mode and steers; other kinds take 31/4/1 on an idle record. The
 * wing frame (seed) then moves by b * c, wrapped to 16 bits; at >= a it
 * stops at a and c reverses, and at <= 0 it stops at 0 and b clears. */
void ship_bird_frame(ShipBirds *birds, BirdEntry *bird);

/* 800fa864 (80187d14 frames), identical 800fbeb8 (801884a8 frames): draws
 * the bird's record model. Its transform takes the bird's x/y/z and
 * angles (80135dd8, 8013578c); vertex entries 4..7 take frame `seed`'s
 * corners as left first (0, 1, 2), left second (2, 0, 1), right first
 * (0, 1, 2) and right second (2, 0, 1); then the model is queued in mode 0.
 * A seed outside 0..31 aborts: the original reads past the frames, and
 * 800fc688 keeps seeds within 0..a. */
void ship_bird_draw(ShipGameRenderer *game, ShipModelQueue *queue, const BirdEntry *bird,
                     const ShipBirdFrames *frames, unsigned slot, bool record_scene);

/* 800f901c: places entry `index` by its byte 5. At 0 it takes the section and
 * the section's first face with flag bit 0, stores `kind` in byte 6, sets
 * byte 2 and, by `mode`, does one of the following:
 *   1, 2: four draws place it above the section: x/z + (r & 0x7ff) - 0x400,
 *         y - ((r & 0x1ff) + 0x400), speed (r & 0xff) + 0x100. Bytes 4 and
 *         0xa clear; 0x10/0x14 = 0x3000/0x6000.
 *   3:    the same 0x800 higher, with speed (r & 0x1ff) + 0x400. Bytes 4 and
 *         0xa set; 0x10/0x14 = 0x3000/0x6000.
 *   4:    grid placement (800f8e2c), along the normalised (80118fdc)
 *         section-to-next delta and the face's point 0 to 3 delta. Speed
 *         0x1000, byte 4 set, 0xa clear; 0x10/0x14 = 0xc000/0xffff.
 * A leader (index == leader) takes group -1 and home = section position,
 * 0x400 higher. A follower takes group = leader and the leader's home plus
 * three draws (r & 0xff) - 0x7f. Then 0xa2 clears, 0xa4 = r & 0xff, byte 5 =
 * mode, 800f96d0 picks the target, and the callbacks are installed. Natively
 * that is the draw hook's frame table in 0xc8 (`frames`); 0xc0 and 0xc4 stay
 * untouched, since the frame callback and re-entry hook of either species
 * differ only in it. At 3 it takes the section and face again, sets byte 2,
 * and repeats mode 3's draws, flags and the 0xa4 draw. Other values do
 * nothing. Aborts when the face scan leaves the circuit's faces, and when a
 * follower's leader is not an entry; retail reads past them. */
void ship_bird_place(ShipBirds *birds, int32_t index, int32_t leader, int32_t mode, int32_t kind,
                      Section *section, ShipBirdFrames *frames);

/* 800fa9f4 (gull callbacks), twin 800fbd78 (bbird callbacks): the re-entry
 * hook. For a bird in mode 3 (byte 5), the section ten before the viewed
 * ship's (`viewed`, ships[8019be44].section) receives every entry in the
 * bird's group (group or index equal to its bird id). Each is placed
 * (800f901c) in mode 3, kind 1, with the bird's own frames, as each twin
 * installs its own set. Aborts for a mode-3 bird without frames, which
 * would have no hook to run. */
void ship_bird_regroup(ShipBirds *birds, const BirdEntry *bird, Section *viewed);

/* The body shared by 800fab34 and 800fc048. It allocates from `heap` the model
 * (name, 8 vertices, 3 records, XZ radius 0xccc), its 9-entry vertex table, its
 * three 12-byte type-3 quads, and its transform. The quads are vertices
 * 0,1,2,3 in colors[0], and 0,1,4,5 and 0,1,6,7 in colors[1]; record bytes
 * 2/3/11 and table entry 8 stay unwritten, as no reader uses them.
 * - The transform's parent is root; 0x48/0x4c clear, and next clears.
 * - Vertices 0..3 are (0,0,h), (-h,0,0), (0,h,h), (-h,0,h).
 * - The wing corners are c0 (-s,0,h), c1 (-s,0,-h), c2 (s,0,h), c3 (s,0,-h).
 *   Vertex 4 = c1 and 6 = c3; vertices 5 and 7 hold c0 and c2 as (z, x, y).
 * - With frames, row i rotates the transform about z by -(0x300 - 0x30i)
 *   (8013578c) for c0/c1, then by +that for c2/c3. Each corner's llv0 IR1-3
 *   (the transform as light matrix, in `gte`) lands in the row's halfwords
 *   0..2.
 * Aborts when an allocation fails. */
ObjectHeader *ship_bird_model_build(Gte *gte, heap_blk *heap, TransformObject *root, const char *name,
                                     const uint8_t colors[2][3], int16_t half, int16_t span,
                                     ShipBirdFrames *frames);
/* 800fab34: the "SGull" model, h = 0x14 and s = 0x78. Colours draw
 * r & 0x3f three times, then (r & 0xf) - 0x40 three times. Only index 0
 * writes the frames (80187d14). */
ObjectHeader *ship_bird_gull_model(ShipBirds *birds, heap_blk *heap, TransformObject *root, int32_t index,
                                    ShipBirdFrames *frames);
/* 800fc048: the "BBird" model, h = 0xf and s = 0x50. Colours draw r & 0x3f
 * three times, then (r & 0x1f) + 8 twice, then 0x80. Every call rewrites the
 * frames (801884a8). */
ObjectHeader *ship_bird_bbird_model(ShipBirds *birds, heap_blk *heap, TransformObject *root, ShipBirdFrames *frames);

/* 800f85e8: rebuilds the species models and setups; count restarts at 0.
 * BBirds (route 244 at 16, else 195): one model each, then half the bbirds in
 * mode 1 at the route's first section from `start`, half in mode 3 kind 1
 * ten sections past `viewed`. Gulls (route 76 at 16, else 345): one model
 * each, then 4 and 4 in mode 1 at that section and its prev, and 8 in mode 2
 * at the prev. Each group's selector is the count before it. `viewed` is
 * read only for bbirds. Aborts when the route walk returns to `start` or
 * reaches NULL: retail spins forever or reads NULL. */
void ship_bird_layout(ShipBirds *birds, heap_blk *heap, TransformObject *root, Section *start, Section *viewed);

/* 800fa6fc / 800fb0d4: places every gull (setup byte 0 = 1) / bbird (0)
 * bird. Each is reset, byte 0 takes the species, a fresh record from
 * `heap` holds the bird index's model, it is placed by its setup with the
 * species frames, then 0xb4-0xb6 take 0xc0 (gulls) or 0x40, 0x40 and 0x80
 * at mode 16, else 0x40 (bbirds). Aborts when the index has no built model
 * (retail reads a stale slot) or the record allocation fails. */
void ship_bird_place_species(ShipBirds *birds, heap_blk *heap, int32_t index, bool gull, const uint8_t color[3]);
void ship_bird_place_gulls(ShipBirds *birds, heap_blk *heap);
void ship_bird_place_bbirds(ShipBirds *birds, heap_blk *heap, int32_t mode);

/* 800f89b0: unless link_mode, each bird is reset, takes its species byte,
 * its record is reset with its model, and it is placed by its setup. The
 * colours stay. Aborts as the species placements do for a missing model. */
void ship_bird_restart(ShipBirds *birds, int32_t link_mode);

/* 800f8464: counts, the bird count and, unless link_mode, the track's
 * species: 1 -> 16 gulls, 18 -> 17 gulls, 4 -> 16 bbirds, else none. With
 * any, the entries are allocated from `heap`, laid out, and placed gulls
 * first. Aborts when the entry allocation fails. */
void ship_bird_init(ShipBirds *birds, heap_blk *heap, TransformObject *root, Section *start, Section *viewed,
                     int32_t link_mode, uint8_t track);

/* 800f9da0: every leader (group -1) relative to the camera view object: a
 * camera-relative x, y and z each within -0x8000..0x7fff signal (id, 3, 1);
 * otherwise (id, 3, 0), then (id, 2, 0) for byte 0xa = 1. */
void ship_bird_proximity(ShipBirds *birds, const ViewObject *view);

/* 800fa490: with any bbirds or gulls, every leader of byte 0 < 2 in mode 1
 * with byte 3 set whose record mode is not 5 is woken when its section is
 * among the six from `section`'s prev forward or the five from it back:
 * record mode 4 signals (id, 0, 5) and (id, 1, 31), else (id, 0, byte 0 ? 1
 * : 0). A qualifying bird without a record aborts; retail reads NULL. */
void ship_bird_wake(ShipBirds *birds, const Section *section);

/* 800fc5bc / 800f9f08: nothing in link mode or without birds. Otherwise
 * each of the 15 ships wakes the birds near its section when its racer is
 * type zero (8013491c) or its button byte 0x15b holds the viewed racer's
 * button (80134a44, viewed_racer = 801a5840's u8 ship index; reaching that
 * test with an index past the 15 racers aborts). Then proximity,
 * the re-entry hook for each leader with byte 2 clear (`viewed` is the
 * camera ship's section, 8019be44), and for each bird with byte 4 or 3 set
 * the frame callback, the drift and the damped motion: velocity 0x30-0x38
 * += push 0x40-0x48, -= itself >> 3; position += velocity >> 6. A bird that
 * reaches a hook without a callback set aborts; retail calls NULL. */
void ship_bird_update(ShipBirds *birds, int32_t link_mode, const Ship ships[15], const Racer *racers,
                       uint8_t viewed_racer, const ViewObject *view, Section *viewed);

/* 800fc5fc / 800fa110: nothing in link mode or without birds. Otherwise
 * each bird with bytes 2 and 3 set is projected (rtps of its camera-relative
 * position, each axis wrapped to 16 bits, in the birds' GTE): 0xc = 0, then
 * for SZ3 > 0, below 0x10 gives 2, below 0x14 gives 1, otherwise byte 3
 * clears; at 1 a 1x1 point in the bird's colours 0xb4-0xb6 is queued at
 * SXY2 and SZ3 (8011fd1c). Then every projected bird at 2 turns (800f8cd4)
 * and draws with its frames; without a callback set it aborts. */
enum { SHIP_BIRD_SLOTS = 17 }; /* Largest authored flock (track 18). */
typedef struct {
    uint32_t projected;
    struct { uint32_t xy; int32_t depth; } point[SHIP_BIRD_SLOTS];
} ShipBirdSamples;
void ship_bird_observe(ShipBirds *, int32_t link_mode, const ViewObject *, Gte *, ShipBirdSamples *);
void ship_bird_emit(const ShipBirds *, const ShipBirdSamples *, ShipHudPackets *, ShipGameRenderer *, ShipModelQueue *);

#endif

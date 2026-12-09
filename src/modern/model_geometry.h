/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_MODEL_GEOMETRY_H
#define SHIP_MODERN_MODEL_GEOMETRY_H
#include <libgte.h>
#include "object_header.h"
#include "wipe/gte.h"
#include <stdint.h>

/* 80140000. First flag/mask match among primitive kinds 1..8. Native decoded
 * table entries, fixed-width primitive bytes, live index-backed vertices.
 * Writes xyz of three/four SVECTORs and their truncated centroid; all pads
 * and a triangle's fourth vertex survive. No match/nonpositive count leaves
 * outputs untouched. Invalid primitive diagnostics are outside this contract. */
void ship_model_vertices(const VariableRecordList *, uint8_t mask,
                          SVECTOR vertices[4], SVECTOR *center);
/* 800f2f48: actual decoded native packed table, signed full-width vertex
 * index naming real backing. Same odd-component ordering as vertices/bounds;
 * real SDK RotTrans with explicit GTE owner and prior binding restoration.
 * Writes xyz only, retaining output.pad and all unrelated backing. */
void ship_model_vertex_transform(VECTOR *, const VariableRecordList *, int32_t vertex, Gte *);
/* 8013fdc8. At least five matching records, each readable through byte
 * 16+vertex (vertex 0..3), and primitive kinds 1..8. Uses the first/fifth
 * matching indices, irrespective of primitive kind. Fewer matches consume
 * unwritten retail stack vertices and are not assigned invented bounds.
 * Writes xyz only; preserves position.pad and input owners. Object.transform
 * supplies native world xyz, not a cast to retail ViewObject layout.
 * Returns actual retail SquareRoot0, including its wrapped negative inputs
 * and GTE LZCS/LZCR effects. */
uint32_t ship_model_bounds(const ObjectHeader *, uint8_t mask, VECTOR *position,
                           unsigned vertex, Gte *);
#endif

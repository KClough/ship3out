/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "event_orient.h"
#include "object_header.h"

#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

_Static_assert(sizeof(MATRIX) == 32, "scalar matrix layout");
_Static_assert(offsetof(MATRIX, m) == 0, "rotation halfwords precede translation");
_Static_assert(sizeof(((MATRIX *)0)->m) == 18, "three-by-three rotation halfwords");
_Static_assert(offsetof(ObjectHeader, transform) == sizeof(VariableRecordList),
               "object transform follows record list");

/* Signed reinterpretation without an implementation-defined out-of-range cast. */
static int32_t orient_signed(uint32_t bits)
{
    return bits <= (uint32_t)INT32_MAX
         ? (int32_t)bits
         : -1 - (int32_t)(UINT32_MAX - bits);
}

/* The low halfword passed to FUN_80135030's real s16 parameters. */
static int16_t orient_half(int32_t value)
{
    const uint16_t low = (uint16_t)(uint32_t)value;
    return low <= (uint16_t)INT16_MAX
         ? (int16_t)low
         : (int16_t)((int32_t)low - 65536);
}

static int16_t orient_sin(int16_t angle)
{
    return (int16_t)rsin((int32_t)angle);
}

static int16_t orient_cos(int16_t angle)
{
    return (int16_t)rcos((int32_t)angle);
}

/* One axis after the entry point rejects the retail BREAK-7 path:
 * wrapped ABS/MULT, unsigned DIVU, then wrapped SUBU for the sign. */
static int32_t orient_angle(uint32_t delta, uint32_t elapsed, uint32_t span)
{
    const bool negative = (delta & UINT32_C(0x80000000)) != 0;
    const uint32_t magnitude = negative ? UINT32_C(0) - delta : delta;
    const uint32_t product = magnitude * elapsed;
    const uint32_t quotient = product / span;
    const int32_t value = orient_signed(quotient);
    return negative ? orient_signed(UINT32_C(0) - (uint32_t)value) : value;
}

/* FUN_80135030's Z * (Y * X) composition, retaining its exact GTE order:
 * load Y as LLM, transform X's columns, load Z as LLM, transform the result.
 * Only the nine rotation halfwords of `out` are written. */
void ship_event_rotate(Gte *gte, MATRIX *out, int16_t rx, int16_t ry, int16_t rz)
{
    MATRIX mx;
    MATRIX my;
    MATRIX mz;
    MATRIX res = {0};
    int16_t sn;
    int16_t cs;

    sn = orient_sin(rx);
    cs = orient_cos(rx);
    mx.m[0][0] = 0x1000;
    mx.m[0][1] = 0;
    mx.m[0][2] = 0;
    mx.m[1][0] = 0;
    mx.m[1][1] = cs;
    mx.m[1][2] = (int16_t)-sn;
    mx.m[2][0] = 0;
    mx.m[2][1] = sn;
    mx.m[2][2] = cs;

    sn = orient_sin(ry);
    cs = orient_cos(ry);
    my.m[0][0] = cs;
    my.m[0][1] = 0;
    my.m[0][2] = sn;
    my.m[1][0] = 0;
    my.m[1][1] = 0x1000;
    my.m[1][2] = 0;
    my.m[2][0] = (int16_t)-sn;
    my.m[2][1] = 0;
    my.m[2][2] = cs;

    sn = orient_sin(rz);
    cs = orient_cos(rz);
    mz.m[0][0] = cs;
    mz.m[0][1] = (int16_t)-sn;
    mz.m[0][2] = 0;
    mz.m[1][0] = sn;
    mz.m[1][1] = cs;
    mz.m[1][2] = 0;
    mz.m[2][0] = 0;
    mz.m[2][1] = 0;
    mz.m[2][2] = 0x1000;

    ship_gte_matrix(gte, 8, &my);
    for (unsigned column = 0; column < 3; ++column) {
        ship_gte_load_column(gte, &mx, column);
        gte_execute(gte, SHIP_GTE_LLIR);
        ship_gte_store_column(gte, &res, column);
    }

    ship_gte_matrix(gte, 8, &mz);
    for (unsigned column = 0; column < 3; ++column) {
        ship_gte_load_column(gte, &res, column);
        gte_execute(gte, SHIP_GTE_LLIR);
        ship_gte_store_column(gte, out, column);
    }
}

ShipEventOrientResult ship_event_orient(Gte *gte, EventScript *script, const uint32_t record[4],
                       int32_t elapsed, uint8_t mirrored)
{
    const uint32_t span = record[0];
    if (span == 0)
        return SHIP_EVENT_ORIENT_DIVISOR_ZERO;
    const uint32_t time = (uint32_t)elapsed;
    int32_t x = orient_angle(record[1], time, span);
    int32_t y = orient_angle(record[2], time, span);
    int32_t z = orient_angle(record[3], time, span);

    if (mirrored != 0) {
        y = orient_signed(UINT32_C(0) - (uint32_t)y);
        z = orient_signed(UINT32_C(0) - (uint32_t)z);
    }

    MATRIX *work = &script->matrix[1];
    ship_event_rotate(gte, work, orient_half(x), orient_half(y), orient_half(z));

    ship_gte_matrix(gte, 8, &script->base);
    ObjectHeader *object = script->obj;
    MATRIX *coord = (MATRIX *)object->transform;
    for (unsigned column = 0; column < 3; ++column) {
        ship_gte_load_column(gte, work, column);
        gte_execute(gte, SHIP_GTE_LLIR);
        ship_gte_store_column(gte, coord, column);
    }
    return SHIP_EVENT_ORIENT_OK;
}

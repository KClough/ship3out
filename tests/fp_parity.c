/* Floating-point parity of the game's substep maths across targets.
 * Feeds deterministic pseudo-random inputs through the shipped physics,
 * AI, camera, timing and effect code and prints a digest of every result.
 * The digest must not depend on the target: an aarch64 build (Switch,
 * Android, macOS) has to print the x86-64 build's digest, bit for bit.
 * Fused multiply-adds (-ffp-contract=fast, GCC's GNU C default) are the
 * usual way it fails; libm functions that are not correctly rounded are
 * another, which this check cannot see when both targets use glibc.
 *
 * The file is built once per unit. FP_PARITY_UNIT selects a game source to
 * include, so its static helpers can be driven directly with the flags of
 * the real build; without it, this is the driver. */
#include <stdint.h>
#include <string.h>

typedef struct { unsigned count, phase; } FpStep;

#if FP_PARITY_UNIT == 1
#include "../src/game/physics_step.c"
void fp_integrate(Ship *ship, const int32_t gained[3], int32_t drag, int32_t response, int32_t scale,
                  int32_t shift, FpStep step)
{
    ShipPhysics in;
    memset(&in, 0, sizeof in);
    in.surface.speed_scale = scale;
    in.surface.physics_shift = shift;
    in.surface.step = (ShipMotionStep){step.count, step.phase};
    const int32_t delta[3] = {
        sub(apply_drag(gained[0], drag, scale, shift), ship->vel.vx),
        sub(apply_drag(gained[1], drag, scale, shift), ship->vel.vy),
        sub(apply_drag(gained[2], drag, scale, shift), ship->vel.vz),
    };
    integrate_delta(ship, delta, (Resistance){response, drag}, &in, false, DRIVE_NORMAL);
}
int16_t fp_damped_turn(int16_t rate, int32_t kick, int32_t scale, unsigned shift, FpStep step, int toward_zero)
{
    return damped_turn(rate, kick, scale, shift, (ShipMotionStep){step.count, step.phase},
                       toward_zero ? ship_signed_shift : sra);
}
void fp_add_pitch(int16_t *angle, double *fraction, double delta, int clamp)
{
    add_pitch(angle, fraction, delta, clamp);
}
#elif FP_PARITY_UNIT == 2
#include "../src/game/ai_control.c"
void fp_ai_drift(Ship *ship, int32_t scale, FpStep step, const int32_t kick[3])
{
    drift(ship, scale, (ShipMotionStep){step.count, step.phase}, kick);
}
int16_t fp_held_rate(FpStep step, int16_t rate, double turn)
{
    return held_rate((ShipMotionStep){step.count, step.phase}, rate, turn);
}
#elif FP_PARITY_UNIT == 3
#include "../src/game/camera_blend.c"
void fp_blend_mix(int32_t out[3], const int32_t a[3], const int32_t b[3], int32_t weight, int32_t pull_a,
                  int32_t pull_b)
{
    blend_mix(out, a, b, weight, pull_a, pull_b, true, NULL);
}
#elif FP_PARITY_UNIT == 4
#include "../src/game/game_race_physics.c"
double fp_race_bisector(VECTOR at, const Section *a, const Section *b)
{
    return race_bisector(at, a, b);
}
#elif FP_PARITY_UNIT == 5
#include "../src/game/effect_track_glow.c"
void fp_fan_axis(int16_t out[3], const TrackPoint *end, const TrackPoint *origin)
{
    fan_axis(out, end, origin);
}
#elif FP_PARITY_UNIT == 6
#include "../src/game/effect_substep.c"
int32_t fp_share(FpStep step, double change)
{
    return share((ShipMotionStep){step.count, step.phase}, change);
}
#else
#include "motion_step.h"
#include "ship.h"
#include "racer.h"
#include "track.h"
#include "effects.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

void fp_integrate(Ship *, const int32_t gained[3], int32_t drag, int32_t response, int32_t scale,
                  int32_t shift, FpStep);
int16_t fp_damped_turn(int16_t rate, int32_t kick, int32_t scale, unsigned shift, FpStep, int toward_zero);
void fp_add_pitch(int16_t *angle, double *fraction, double delta, int clamp);
void fp_ai_drift(Ship *, int32_t scale, FpStep, const int32_t kick[3]);
int16_t fp_held_rate(FpStep, int16_t rate, double turn);
void fp_blend_mix(int32_t out[3], const int32_t a[3], const int32_t b[3], int32_t weight, int32_t pull_a,
                  int32_t pull_b);
double fp_race_bisector(VECTOR at, const Section *a, const Section *b);
void fp_fan_axis(int16_t out[3], const TrackPoint *end, const TrackPoint *origin);
int32_t fp_share(FpStep, double change);
void ship_wall_soft(Ship *, const TrackFace *, int32_t distance, Racer *, int32_t selected, int16_t levels[2],
                    bool substepped);

static uint64_t state = 0x9e3779b97f4a7c15u;

static uint64_t next(void)
{
    state ^= state >> 12;
    state ^= state << 25;
    state ^= state >> 27;
    return state * 0x2545f4914f6cdd1du;
}

/* Mostly game-sized values, sometimes the whole range. */
static int32_t word(int32_t range)
{
    const uint64_t r = next();
    if (r % 8 == 0) return (int32_t)(uint32_t)(r >> 32);
    return (int32_t)((r >> 32) % (2u * (uint32_t)range + 1)) - range;
}

/* One rounding, out of line, so the inputs themselves never depend on
 * the build's contraction. */
__attribute__((noinline)) static double real(double range)
{
    return (double)((int64_t)(next() >> 10) - ((int64_t)1 << 53)) * (range * 0x1p-53);
}

__attribute__((noinline)) static double unit(void)
{
    return (double)(next() >> 11) * 0x1p-53;
}

/* C leaves the order of arguments and initializers unspecified, and x86-64
 * and aarch64 GCC differ, so draw each input in a statement of its own. */
static void words(int32_t *out, unsigned n, int32_t range)
{
    for (unsigned i = 0; i < n; ++i) out[i] = word(range);
}

static VECTOR vector(int32_t xz, int32_t y)
{
    int32_t v[3];
    words(v, 3, xz);
    if (y != xz) v[1] = (int32_t)((uint32_t)v[1] % (2u * (uint32_t)y + 1)) - y;
    return (VECTOR){v[0], v[1], v[2], 0};
}

static Normal normal(void)
{
    int32_t v[3];
    words(v, 3, 4096);
    return (Normal){(int16_t)v[0], (int16_t)v[1], (int16_t)v[2]};
}

static FpStep step(void)
{
    static const unsigned counts[] = {2, 3, 4, 5, 6, 7, 8, 12, 16};
    const unsigned count = counts[next() % (sizeof counts / sizeof *counts)];
    return (FpStep){count, (unsigned)(next() % count)};
}

typedef struct { const char *name; uint64_t hash, values; } Digest;

static bool trace;

/* With a second argument, every value is also printed, so two targets'
 * outputs can be compared line by line to find the first difference. */
static void mix(Digest *d, const void *data, size_t size)
{
    const unsigned char *p = data;
    if (trace) {
        printf("%s %llu ", d->name, (unsigned long long)d->values);
        for (size_t i = 0; i < size; ++i) printf("%02x", p[i]);
        putchar('\n');
    }
    for (size_t i = 0; i < size; ++i) d->hash = (d->hash ^ p[i]) * 0x100000001b3u;
    ++d->values;
}

#define MIX(d, v) do { const __typeof__(v) value_ = (v); mix(d, &value_, sizeof value_); } while (0)
#define MIXA(d, a) mix(d, a, sizeof a)

static void motion(Digest *d, unsigned n)
{
    /* Check every signed residue, including the extreme whole deltas,
     * against differences of cumulative displacements in wide arithmetic. */
    for (unsigned count = 1; count <= 16; ++count)
        for (unsigned phase = 0; phase < count; ++phase)
            for (int i = 0; i < 32; ++i) {
                const int32_t delta = i < 16 ? INT32_MIN + i : INT32_MAX - (i - 16);
                const int64_t end = (int64_t)delta * (phase + 1) / count;
                const int64_t start = (int64_t)delta * phase / count;
                if (ship_motion_delta((ShipMotionStep){count, phase}, delta) != end - start) abort();
            }
    for (unsigned i = 0; i < n; ++i) {
        const ShipMotionStep s = {step().count, 0};
        const ShipMotionStep at = {s.count, (unsigned)(next() % s.count)};
        const double loss = next() % 16 ? unit() : real(2);
        MIX(d, ship_motion_relaxation(at, loss));
        const double x = real(1e6), drive = real(1e5);
        MIX(d, ship_motion_relax(at, x, drive, loss));
        MIX(d, ship_motion_quantize(at, real(1e6)));
        MIX(d, ship_motion_damping(at, word(100000), loss));
        const int32_t pal = word(4096) >> 4;
        MIX(d, ship_motion_turn(at, pal, real(4096) / 16, loss));
        const int32_t before = word(1 << 20);
        MIX(d, ship_motion_drift(at, before, word(1 << 20)));
        MIX(d, ship_motion_delta(at, word(1 << 20)));
    }
}

static Ship ship_at(void)
{
    Ship ship;
    memset(&ship, 0, sizeof ship);
    ship.pos = vector(1 << 22, 1 << 20);
    ship.vel = vector(1 << 18, 1 << 16);
    /* A heading is a 4.12 unit vector. */
    for (unsigned a = 0; a < 3; ++a) ship.dir[a] = (int32_t)(next() % 8193) - 4096;
    for (unsigned a = 0; a < 3; ++a) ship.angle[a] = (int16_t)word(4096);
    for (unsigned a = 0; a < 3; ++a) ship.rate[a] = (int16_t)word(1024);
    return ship;
}

static void physics(Digest *d, unsigned n)
{
    for (unsigned i = 0; i < n; ++i) {
        Ship ship = ship_at();
        int32_t gained[3];
        words(gained, 3, 1 << 18);
        int32_t drag = word(2000), response = word(400);
        if (drag == 0 || drag == -1) drag = 300;
        if (response == 0) response = 40;
        const int32_t scale = 1 + (int32_t)(next() % 64);
        const int32_t shift = (int32_t)(next() % 8);
        const FpStep s = step();
        fp_integrate(&ship, gained, drag, response, scale, shift, s);
        MIX(d, ship.vel); MIX(d, ship.pos);
        const int16_t rate = (int16_t)word(2048);
        const int32_t kick = word(512);
        const unsigned loss_shift = (unsigned)(next() % 10);
        MIX(d, fp_damped_turn(rate, kick, scale, loss_shift, s, (int)(next() & 1)));
        int16_t angle = (int16_t)word(4096);
        double fraction = real(1);
        const double delta = real(64);
        fp_add_pitch(&angle, &fraction, delta, (int)(next() & 1));
        MIX(d, angle); MIX(d, fraction);
    }
}

static void ai(Digest *d, unsigned n)
{
    for (unsigned i = 0; i < n; ++i) {
        Ship ship = ship_at();
        int32_t kick[3];
        words(kick, 3, 1 << 14);
        const FpStep s = step();
        fp_ai_drift(&ship, 1 + (int32_t)(next() % 16), s, kick);
        MIX(d, ship.vel); MIX(d, ship.pos); MIXA(d, ship.angle);
        const int16_t rate = (int16_t)word(2048);
        MIX(d, fp_held_rate(s, rate, unit()));
    }
}

static void camera(Digest *d, unsigned n)
{
    for (unsigned i = 0; i < n; ++i) {
        int32_t a[3], b[3], out[3];
        words(a, 3, 1 << 22);
        words(b, 3, 1 << 22);
        const bool pulled = next() % 2;
        const int32_t weight = word(65536), pull_a = pulled ? word(4096) : 0, pull_b = pulled ? word(4096) : 0;
        fp_blend_mix(out, a, b, weight, pull_a, pull_b);
        MIXA(d, out);
    }
}

static void timing(Digest *d, unsigned n)
{
    for (unsigned i = 0; i < n; ++i) {
        Section a, b;
        memset(&a, 0, sizeof a); memset(&b, 0, sizeof b);
        for (unsigned k = 0; k < 3; ++k) { a.pos[k] = word(1 << 23); b.pos[k] = word(1 << 23); }
        const VECTOR at = vector(1 << 23, 1 << 23);
        MIX(d, fp_race_bisector(at, &a, &b));
    }
}

static void walls(Digest *d, unsigned n)
{
    static Racer racers[15];
    for (unsigned i = 0; i < n; ++i) {
        Ship ship = ship_at();
        ship.ship_index = (uint8_t)(next() % 15);
        TrackFace face;
        memset(&face, 0, sizeof face);
        face.normal = normal();
        if (!face.normal.vx && !face.normal.vy && !face.normal.vz) face.normal.vy = -4096;
        int16_t levels[2] = {0, 0};
        ship_wall_soft(&ship, &face, word(200), racers, 0, levels, true);
        MIX(d, ship.vel); MIX(d, ship.pos);
    }
}

static void effects(Digest *d, unsigned n)
{
    for (unsigned i = 0; i < n; ++i) {
        const VECTOR e = vector(1 << 22, 1 << 20), o = vector(1 << 22, 1 << 20);
        const TrackPoint end = {e.vx, e.vy, e.vz}, origin = {o.vx, o.vy, o.vz};
        int16_t axis[3];
        fp_fan_axis(axis, &end, &origin);
        MIXA(d, axis);
        const FpStep s = step();
        MIX(d, fp_share(s, real(1e6)));

        TrackPoint points[4] = {{0}};
        TrackFace faces[2];
        memset(faces, 0, sizeof faces);
        Section sections[3];
        memset(sections, 0, sizeof sections);
        for (unsigned s = 0; s < 3; ++s) {
            sections[s].prev = &sections[(s + 2) % 3];
            sections[s].next = &sections[(s + 1) % 3];
            sections[s].face = (int16_t)(s % 2);
            for (unsigned k = 0; k < 3; ++k) sections[s].pos[k] = word(1 << 22);
        }
        for (unsigned f = 0; f < 2; ++f) {
            faces[f].flags = 1;
            faces[f].normal = normal();
        }
        Circuit circuit;
        memset(&circuit, 0, sizeof circuit);
        circuit.points = points;
        circuit.faces = faces;
        circuit.sections = sections;
        const VECTOR at = vector(1 << 22, 1 << 22);
        float floor_normal[3];
        ship_effect_floor_normal(&circuit, &sections[1], &at, floor_normal);
        MIXA(d, floor_normal);
    }
}

int main(int argc, char **argv)
{
    const unsigned n = argc > 1 ? (unsigned)strtoul(argv[1], NULL, 0) : 200000;
    trace = argc > 2;
    Digest digests[] = {{"motion", 0xcbf29ce484222325u, 0}, {"physics", 0xcbf29ce484222325u, 0},
                        {"ai", 0xcbf29ce484222325u, 0}, {"camera", 0xcbf29ce484222325u, 0},
                        {"timing", 0xcbf29ce484222325u, 0}, {"walls", 0xcbf29ce484222325u, 0},
                        {"effects", 0xcbf29ce484222325u, 0}};
    motion(&digests[0], n);
    physics(&digests[1], n);
    ai(&digests[2], n);
    camera(&digests[3], n);
    timing(&digests[4], n);
    walls(&digests[5], n);
    effects(&digests[6], n);
    Digest all = {"all", 0xcbf29ce484222325u, 0};
    for (unsigned i = 0; i < sizeof digests / sizeof *digests; ++i) {
        printf("%-8s %016llx (%llu values)\n", digests[i].name, (unsigned long long)digests[i].hash,
               (unsigned long long)digests[i].values);
        MIX(&all, digests[i].hash);
    }
    printf("%-8s %016llx\n", all.name, (unsigned long long)all.hash);
    return 0;
}
#endif

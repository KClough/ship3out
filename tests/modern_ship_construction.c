/* Native ship construction/restart cases for the recorded retail capture. No HAL
 * bindings or substituted callees execute. Captures every Ship/Racer
 * scalar/backing byte and actual pointer-owner identities; host ABI padding
 * introduced by wider pointers has no retail counterpart. */
#include "ship_construction.h"
#include "recording_restart.h"
#include "asset.h"
#include "wipe/gte.h"
#include "gte_state.h"
#include "test_assets.h"
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SHIPS = 0x80060000, POINTS = 0x80070000, SECTIONS = 0x80072000,
       FACES = 0x80074000, CIRCUIT = 0x80076000, SETUP = 0x80077000,
       RACERS = 0x801910e0, LAPS = 0x80194b98, ORDER = 0x801deea0,
       ACTIVE = 0x801985e0, STACK = 0x801ff000,
       SHIP_COUNT = 15, SECTION_COUNT = 64, FACE_COUNT = SECTION_COUNT * 4,
       POINT_COUNT = FACE_COUNT * 2 };
static Ship *ships;
static Racer *racers;
static Section *sections;
static TrackFace *faces;
static TrackPoint *points;
static Circuit *circuit;
static LapSlot *laps;
static ShipRaceTuning *tuning;
static ShipRaceTuning retail_tuning;
static uint8_t *entrants, *setup;
static int16_t *order;
static ShipListEntry *active;
static ShipRaceConstruction state;
static FILE *output;
static Gte *gte;
static unsigned placement_cases, boost_cases, field_cases;
static Gte native_gte;
static void *host(const void *pointer) { return (void *)pointer; }
static void handler_start(void) { abort(); }
static void handler_ai(void) { abort(); }
static void handler_control(void) { abort(); }
static void raw(const void *data, size_t bytes)
{
    assert(bytes && fwrite(data, bytes, 1, output) == 1);
}
static void word(uint32_t value)
{
    uint8_t bytes[4]; ship_asset_put32(bytes, value); raw(bytes, sizeof bytes);
}
static void half(uint16_t value)
{
    uint8_t bytes[2] = {(uint8_t)value, (uint8_t)(value >> 8)}; raw(bytes, sizeof bytes);
}
static unsigned section_role(const Section *section)
{
    section = host(section);
    if (!section) return 0;
    for (unsigned i = 0; i < SECTION_COUNT; ++i)
        if (section == &sections[i]) return i + 1;
    assert(!"section must name its actual retained owner"); return 0;
}
static unsigned handler_role(void (*handler)())
{
    if (handler == handler_start) return 1;
    if (handler == handler_ai) return 2;
    if (handler == handler_control) return 3;
    assert(!"handler identity changed"); return 0;
}
static void vector_dump(const VECTOR *v)
{
    word(v->vx); word(v->vy); word(v->vz); word(v->pad);
}
static void short_vector_dump(const SVECTOR *v)
{
    half(v->vx); half(v->vy); half(v->vz); half(v->pad);
}
static void ship_dump(const Ship *s)
{
    short_vector_dump(&s->origin);
    for (unsigned i = 0; i < 2; ++i) short_vector_dump(&s->bounds[i]);
    raw(s->trail_center_bytes, sizeof s->trail_center_bytes);
    for (unsigned i = 0; i < 3; ++i) word(s->dir[i]);
    raw(s->dir_pad, sizeof s->dir_pad);
    word(s->lateral_x); word(s->lateral_y); word(s->lateral_z);
    raw(s->lateral_axis_pad, sizeof s->lateral_axis_pad);
    for (unsigned i = 0; i < 3; ++i) word(s->up_axis[i]);
    raw(s->up_axis_pad, sizeof s->up_axis_pad);
    vector_dump(&s->pos); vector_dump(&s->vel);
    for (unsigned i = 0; i < 3; ++i) word(s->acc[i]);
    word(s->unknown_84);
    for (unsigned i = 0; i < 3; ++i) word(s->thrust[i]);
    raw(s->unknown_94, sizeof s->unknown_94);
    word(handler_role(s->handler)); word(section_role(s->section)); word(section_role(s->last_section));
#define W(field) word(s->field)
#define H(field) half(s->field)
    W(flags); W(hud_warning_draw_count); W(flags_ec); W(race_progress); W(camera_distance_sq);
    for (unsigned i = 0; i < 5; ++i) word(s->lap_times[i]);
    W(completed_lap_time); W(timer); W(race_time); W(phase0); H(grid_slot);
    for (unsigned i = 0; i < 3; ++i) half(s->angle[i]);
    for (unsigned i = 0; i < 3; ++i) half(s->rate[i]);
    H(yaw_bias); H(mass); H(left_airbrake); H(right_airbrake); H(speed);
    H(thrust_scalar); H(base_max_thrust); H(ship_class); H(skip_ground_angles);
    H(steering_response); H(yaw_rate_limit); H(base_drag_divisor); H(ground_response_divisor);
    raw(s->track_lateral_offset_bytes, sizeof s->track_lateral_offset_bytes);
    H(update_displacement); H(speed_add); H(speed_cap); H(boost); H(previous_lap_position);
    H(unknown_150); H(autopilot_time_left); H(ai_jump_timer); H(unknown_156); H(lap_slot);
#undef H
#undef W
    /* This entire suffix is byte backing, including the retained pads. */
    raw(&s->ship_index, offsetof(Ship, unknown_169) + sizeof s->unknown_169 - offsetof(Ship, ship_index));
}
static struct {
    Racer racers[SHIP_COUNT]; Section sections[SECTION_COUNT];
    TrackFace faces[FACE_COUNT]; TrackPoint points[POINT_COUNT];
    Circuit circuit; LapSlot laps[SECTION_COUNT]; ShipRaceTuning tuning;
    uint8_t entrants[16], setup[0x90]; int16_t order[16];
    ShipListEntry active[SHIP_COUNT]; ShipRaceConstruction state; Gte gte;
} before;
static void retain(void)
{
    memcpy(before.racers, racers, sizeof before.racers);
    memcpy(before.sections, sections, sizeof before.sections);
    memcpy(before.faces, faces, sizeof before.faces);
    memcpy(before.points, points, sizeof before.points);
    memcpy(before.laps, laps, sizeof before.laps);
    memcpy(&before.circuit, circuit, sizeof before.circuit);
    memcpy(&before.tuning, tuning, sizeof before.tuning);
    memcpy(before.entrants, entrants, sizeof before.entrants);
    memcpy(before.setup, setup, sizeof before.setup);
    memcpy(before.order, order, sizeof before.order);
    memcpy(before.active, active, sizeof before.active);
    memcpy(&before.state, &state, sizeof state);
    memcpy(&before.gte, gte, sizeof *gte);
}
static void capture(unsigned kind)
{
    assert(!memcmp(before.racers, racers, sizeof before.racers));
    assert(!memcmp(before.sections, sections, sizeof before.sections));
    assert(!memcmp(before.faces, faces, sizeof before.faces));
    assert(!memcmp(before.points, points, sizeof before.points));
    assert(!memcmp(before.laps, laps, sizeof before.laps));
    assert(!memcmp(&before.circuit, circuit, sizeof *circuit));
    assert(!memcmp(&before.tuning, tuning, sizeof *tuning));
    assert(!memcmp(before.entrants, entrants, sizeof before.entrants));
    assert(!memcmp(before.setup, setup, sizeof before.setup));
    assert(!memcmp(&before.gte, gte, sizeof *gte));
    if (kind != 3) {
        assert(!memcmp(before.order, order, sizeof before.order));
        assert(!memcmp(before.active, active, sizeof before.active));
        assert(state.active_count == before.state.active_count);
    }
    before.state.active_count = state.active_count;
    assert(!memcmp(&before.state, &state, sizeof state));
    word(kind);
    for (unsigned i = 0; i < SHIP_COUNT; ++i) ship_dump(&ships[i]);
    for (unsigned i = 0; i < 16; ++i) half(order[i]);
    half(state.active_count);
    for (unsigned i = 0; i < SHIP_COUNT; ++i) {
        half(active[i].lap_position); half(active[i].ship_index);
    }
    if (kind == 3) {
        assert(state.active_count >= 0 && state.active_count <= (int)SHIP_COUNT);
        for (int i = 0; i < state.active_count; ++i) {
            int index = active[i].ship_index;
            assert(index >= 0 && index < (int)SHIP_COUNT);
            assert(!i || active[i - 1].ship_index < index);
            assert(ships[index].lap_slot >= 0 && ships[index].lap_slot < (int)SECTION_COUNT);
            assert(active[i].lap_position == laps[ships[index].lap_slot].pos);
        }
    }
    for (unsigned i = 0; i < 32; ++i) {
        word(gte_read_data(gte, i)); word(gte_read_ctrl(gte, i));
    }
}
static void tuning_fixture(unsigned boundary)
{
    memcpy(tuning, &retail_tuning, sizeof *tuning);
    if (boundary) {
        static const uint16_t values[] = {0,1,32767,32768,65535,6553,10923,20000};
        /* Decode/write each actual table owner, not a fabricated class result. */
        uint16_t (*tables[])[8] = {tuning->mass, tuning->max_thrust, tuning->drag_divisor,
            tuning->steering_gain, tuning->yaw_rate_limit, tuning->ground_response_divisor,
            tuning->speed_cap, tuning->speed_add};
        for (unsigned t = 0; t < 8; ++t)
            for (unsigned row = 0; row < 4; ++row)
                for (unsigned cls = 0; cls < 8; ++cls)
                    tables[t][row][cls] = values[(cls + row + t) % 8];
    }
}
static void reset(unsigned variant, unsigned geometry, unsigned scan, unsigned boundary)
{
    memset(ships, variant & 1 ? 0xa7 : 0x5b, SHIP_COUNT * sizeof *ships);
    memset(racers, 0x39, SHIP_COUNT * sizeof *racers);
    memset(sections, 0x63, SECTION_COUNT * sizeof *sections);
    memset(faces, 0x47, FACE_COUNT * sizeof *faces);
    memset(points, 0x25, POINT_COUNT * sizeof *points);
    memset(laps, 0xb6, SECTION_COUNT * sizeof *laps);
    memset(circuit, 0x83, sizeof *circuit); memset(setup, 0x92, 0x90);
    static const int32_t coordinates[][3] = {
        {101,-303,777}, {INT32_MAX,INT32_MAX-1,INT32_MIN},
        {INT32_MIN,INT32_MIN+1,INT32_MAX}, {0,-1,1},
        {0x40000001,0x40000003,-0x40000001}, {-4096,4095,-4097},
        {INT32_MAX,0,INT32_MIN}, {INT32_MIN,INT32_MAX,0}
    };
    for (unsigned i = 0; i < POINT_COUNT; ++i) {
        const int32_t *v = coordinates[(geometry + (i & 1)) % 8];
        points[i] = (TrackPoint){v[0],v[1],v[2]};
    }
    for (unsigned i = 0; i < FACE_COUNT; ++i) {
        for (unsigned j = 0; j < 4; ++j) faces[i].point[j] = (int16_t)((i * 2 + j / 2) % POINT_COUNT);
        faces[i].normal = (Normal){(int16_t)(32767u-i*107u), (int16_t)(32768u+i*319u), (int16_t)(i*997u-16000u)};
        faces[i].flags = i % 4 == scan ? 0xa1 : 0xa0;
    }
    for (unsigned i = 0; i < SECTION_COUNT; ++i) {
        sections[i].face = (int16_t)(i * 4); sections[i].face_count = 4;
        sections[i].route = (int16_t)((i * 11 + 7) % SECTION_COUNT);
        const int32_t *v = coordinates[geometry == 3 ? 3 : (geometry + i) % 8];
        memcpy(sections[i].pos, v, sizeof sections[i].pos);
        laps[i].pos = (int16_t)(0x8000u + i * 1019u);
        laps[i].x = (int32_t)i * 103 - 500;
        laps[i].y = -(int32_t)i * 907; laps[i].z = (int32_t)(0x7fffffffu-i*911u);
        sections[i].prev = &sections[(i + SECTION_COUNT - 1) % SECTION_COUNT];
        sections[i].next = &sections[(i + 1) % SECTION_COUNT];
        sections[i].branch = &sections[(i + 17) % SECTION_COUNT];
    }
    for (unsigned i = 0; i < SHIP_COUNT; ++i) {
        ships[i].cls = (uint8_t)((i + variant) % 8);
        ships[i].lap_slot = (int16_t)((i * 13 + 3) % SECTION_COUNT);
        ships[i].flags_ec = (variant & 1 ? 0xfffe0000u : 0x12340000u) |
                               (i % 3 == 0 ? 0x8000u : 0x0fedu);
        racers[i].control_type = (uint8_t[]){0,1,255}[(i + variant) % 3];
        ships[i].section = &sections[(i * 3) % SECTION_COUNT];
        ships[i].last_section = i & 1 ? NULL : &sections[(i * 5) % SECTION_COUNT];
        ships[i].handler = (void (*)())((void (*[])(void)){handler_start,handler_ai,handler_control}[i % 3]);
        active[i] = (ShipListEntry){(int16_t)(-23000 + i * 97), (int16_t)(-19000 + i * 31)};
    }
    for (unsigned i = 0; i < 16; ++i) {
        order[i] = (int16_t)(-30000 + i * 73);
        switch (variant % 4) {
        case 0: entrants[i] = (uint8_t)(14 - i % 15); break;
        case 1: entrants[i] = (uint8_t)((i * 7 + 3) % 15); break;
        case 2: entrants[i] = (uint8_t)((i % 3 + 5) % 15); break;
        default: entrants[i] = (uint8_t)((i * 5 + 3) % 14); break;
        }
    }
    circuit->point_count = POINT_COUNT; circuit->face_count = FACE_COUNT;
    circuit->section_count = SECTION_COUNT;
    circuit->points = points; circuit->faces = faces; circuit->sections = sections;
    tuning_fixture(boundary);
    state = (ShipRaceConstruction){.ships=ships, .racers=racers, .circuit=circuit, .laps=laps,
        .entrants=entrants, .order=order, .active=active, .active_count=-123,
        .start=&sections[0], .tuning=tuning, .primary=variant & 1 ? entrants[0] : (variant & 4 ? 0 : 14),
        .race_mode=variant % 4 == 1 ? 1 : (variant & 1 ? -1 : 0),
        .track=13, .count=0, .participant_mode=variant & 2 ? 2 : (variant & 1 ? 255 : 0),
        .resource_flags=(uint8_t)(variant & 1 ? 255 : 0),
        .force_class_one=(uint8_t)(variant & 2), .boosted_handling=(uint8_t)(variant & 4), .speed_mode=0};
    gte_reset(gte);
    for (unsigned i = 0; i < 32; ++i) {
        gte_write_data(gte, i, 0x9473a5c1u + i * 0x192837u + variant);
        gte_write_ctrl(gte, i, 0x1234fedcu - i * 0x273891u - variant);
    }
}
static void bind_inputs(void)
{
    setup[5] = state.track; setup[8] = (uint8_t)state.speed_mode; setup[0x85] = state.count;
    retain();
}
static void placement_suite(void)
{
    static const struct { uint8_t track; int32_t slot; } positions[] = {
        {13,0},{5,2},{18,3},{15,3},{21,3},{19,11},{21,7}
    };
    static const int32_t alternates[] = {0,65536,1,-32768,65535};
    for (unsigned geometry = 0; geometry < 8; ++geometry)
        for (unsigned scan = 0; scan < 3; ++scan)
            for (unsigned a = 0; a < sizeof alternates / sizeof *alternates; ++a)
                for (unsigned resource = 0; resource < 2; ++resource)
                    for (unsigned p = 0; p < sizeof positions / sizeof *positions; ++p) {
                        reset(resource, geometry, scan, 0);
                        state.track = positions[p].track;
                        unsigned index = (geometry + scan + a + p) % SHIP_COUNT;
                        Section *section = &sections[(geometry * 7 + scan * 5) % SECTION_COUNT];
                        bind_inputs();
                        ship_grid_place(&state, (int32_t)index, section, (int16_t)alternates[a], positions[p].slot);
                        ++placement_cases; capture(1);
                    }
}
static void boost_suite(void)
{
    static const int32_t levels[] = {INT32_MIN,-65537,-65536,-32768,-32767,-12,-1,0,1,11,12,13,
                                     32767,32768,65535,65536,65537,INT32_MAX};
    static const int8_t speeds[] = {0,1,2,3,-1,4,INT8_MIN,INT8_MAX};
    static const int32_t modes[] = {0,1,2,-1};
    for (unsigned speed = 0; speed < sizeof speeds / sizeof *speeds; ++speed)
        for (unsigned track = 0; track < 2; ++track)
            for (unsigned type = 0; type < 3; ++type)
                for (unsigned mode = 0; mode < sizeof modes / sizeof *modes; ++mode)
                    for (unsigned level = 0; level < sizeof levels / sizeof *levels; ++level) {
                        reset(level & 1, 0, 1, 0);
                        unsigned index = (speed + mode + level) % SHIP_COUNT;
                        racers[index].control_type = (uint8_t[]){0,1,255}[type];
                        state.speed_mode = speeds[speed]; state.track = track ? 13 : 22;
                        state.race_mode = modes[mode]; bind_inputs();
                        /* The high word also exercises signed-halfword index narrowing. */
                        uint32_t raw_index = (level & 1 ? 0xffff0000u : 0x10000u) + index;
                        ship_grid_boost(&state, (int16_t)levels[level], (int16_t)raw_index);
                        ++boost_cases; capture(2);
                    }
}
static void field_suite(void)
{
    static const uint8_t tracks[] = {13,16,19,22};
    for (unsigned count = 0; count <= 16; ++count)
        for (unsigned speed = 0; speed < 4; ++speed)
            for (unsigned track = 0; track < sizeof tracks / sizeof *tracks; ++track)
                for (unsigned variant = 0; variant < 8; ++variant) {
                    /* At mode one/count zero, original instructions copy unused stack
                     * locals; still compare all observable resets/list rebuilding. */
                    reset(variant, (count + variant) % 8, variant % 3, variant & 4);
                    state.count = (uint8_t)count; state.speed_mode = (int8_t)speed;
                    state.track = tracks[track]; bind_inputs();
                    ship_race_construct(&state);
                    ++field_cases; capture(3);
                }
}
/* Appended records deliberately leave the original 7,312-record capture intact.
 * Kinds 4/5/6: kind, 15 Ships (364 normalized bytes each), 15 Racers (932
 * normalized bytes each), classes[15], entrants[16], order[16], active_count,
 * active[15], seed/random/query_seed/selected/reset, racer_count, 30 disjoint
 * 32-halfword streams, then all 32 GTE data/control pairs: 21,767 bytes.
 * Only pointer identities and host ABI padding are normalized, never flags,
 * recording history, unused tails, writable slots or retained scalar bytes. */
typedef struct {
    RacerResetBlock blocks[45];
    DRAWENV draws[30];
    ViewCamera cameras[15];
    ViewObject views[15];
    uint32_t opaque[30];
    uint16_t streams[30][32];
} RestartOwners;
static RestartOwners *restart_owners, retained_owners;
static void *owner_table[165];
static uint8_t *classes, retained_classes[15];
static ShipRecordingRestart restart_state, retained_restart;
static unsigned restart_cases, restore_cases, replay_cases;
/* Caller-bound identities only: these APIs install, but never execute handlers.
 * Unexpected execution fails instead of supplying substitute handler behavior. */
static void camera_retained(ViewCamera *camera, Racer *racer)
{ (void)camera; (void)racer; abort(); }
static void camera_restart(ViewCamera *camera, Racer *racer)
{ (void)camera; (void)racer; abort(); }
static void *stored_owner(void *pointer)
{
    return pointer;
}
static unsigned owner_role(const void *pointer)
{
    pointer = host(pointer);
    if (!pointer) return 0;
    for (unsigned i = 0; i < sizeof owner_table / sizeof *owner_table; ++i)
        if (pointer == owner_table[i]) return i + 1;
    assert(!"retained pointer must name its actual backing owner"); return 0;
}
static unsigned camera_role(void (*handler)(ViewCamera *, Racer *))
{
    if (handler == camera_retained) return 1;
    if (handler == camera_restart) return 2;
    assert(!"camera handler identity changed"); return 0;
}
static void recording_dump(const Recording *recording)
{
    /* All 232 retail scalar bytes, excluding only the pointer and ABI padding. */
    raw(recording, offsetof(Recording, stream_ptr_pad) + sizeof recording->stream_ptr_pad);
    word(owner_role(recording->bits));
}
/* Retail racer bytes M no longer stores: the 0x39 fixture fill they held. */
static void racer_retired(size_t bytes)
{
    for (size_t i = 0; i < bytes; ++i) assert(fputc(0x39, output) != EOF);
}
static void restart_racer_dump(const Racer *racer)
{
    /* End each scalar run at its last field, never at a widened pointer. */
#define RUN(first, last) raw(&racer->first, offsetof(Racer, last) + sizeof racer->last - offsetof(Racer, first))
    RUN(control_type, player_ordinal); racer_retired(3); RUN(visibility_override, feedback);
    word(owner_role(racer->engine_trail_bank)); word(owner_role(racer->wingtip_trail_0));
    word(owner_role(racer->wingtip_trail_1));
    RUN(destroyed, place); racer_retired(0x7a); RUN(unknown_d4, unknown_d4); racer_retired(4);
    RUN(unknown_dc, unknown_dc); racer_retired(3); RUN(unknown_e0, unknown_e0);
    word(owner_role(racer->drawenv_page_0)); word(owner_role(racer->drawenv_page_1));
    RUN(geom_offset_x, route_icon_phase);
    recording_dump(&racer->recording); recording_dump(&racer->remote);
    word(section_role(racer->droid.section)); RUN(droid.unknown_04, droid.unknown_04); racer_retired(2);
    RUN(droid.pos, droid.timer); racer_retired(2);
    word(owner_role(racer->droid.handler)); RUN(droid.state, droid.state); racer_retired(1);
    RUN(droid.height, droid.height);
    word(owner_role(racer->droid_model)); RUN(checkpoint_time_remaining, replay_camera_timer); racer_retired(2);
    word(owner_role(racer->camera)); word(owner_role(racer->camera_transform));
    RUN(camera_left, unknown_37a); racer_retired(4); RUN(lap_banner_timer, lap_banner_timer); racer_retired(2);
    RUN(target, target_pad_bytes);
    word(section_role(racer->target_section)); word(racer->pickup_blink_timer);
    word(camera_role(racer->f39c)); word(camera_role(racer->saved_f39c));
#undef RUN
}
static void recording_fixture(Recording *recording, unsigned source, unsigned remote,
                              unsigned variant, unsigned first_mode)
{
    memset(recording, (int)(0x41u + source + remote * 32u), sizeof *recording);
    recording->rng_seed = 0x19a70000u + source * 0x12345u + remote;
    recording->pickup_rng_state = 0xe0150000u - source * 0x37129u - remote;
    recording->cursor = (int32_t)(source * 1009u + 17u);
    recording->last_cursor = -(int32_t)(source * 311u + 5u);
    recording->mode = (uint16_t)(0xa300u + source);
    recording->stopped = (int16_t)(-300 + (int)source);
    recording->clock = (int32_t)(source * 701u + remote * 10000u);
    for (unsigned slot = 0; slot < 15; ++slot) {
        recording->classes[slot] = (uint8_t)((source + slot * 3u + remote + variant) % 8u);
        /* Source-dependent duplicates make repeated construction observable. */
        recording->ships[slot] = (uint8_t)((source * 7u + slot * (variant & 1u ? 5u : 1u) + remote) % 15u);
    }
    recording->modes[0] = (uint8_t)first_mode;
    for (unsigned i = 0; i < 32; ++i)
        recording->offsets[i] = (int32_t)(0x81230000u + source * 997u + i * 73u + remote);
    recording->bits = stored_owner(restart_owners->streams[source + remote * 15]);
}
static void restart_fixture(unsigned variant, unsigned count, int32_t mode,
                            unsigned track, unsigned first_mode)
{
    reset(variant, variant % 8, variant % 3, variant & 4);
    state.count = (uint8_t)count; state.race_mode = mode;
    state.track = (uint8_t)track; state.speed_mode = (int8_t)(variant % 4);
    memset(restart_owners, 0x6d, sizeof *restart_owners);
    unsigned owner = 0;
    for (unsigned i = 0; i < 45; ++i) owner_table[owner++] = &restart_owners->blocks[i];
    for (unsigned i = 0; i < 30; ++i) owner_table[owner++] = &restart_owners->draws[i];
    for (unsigned i = 0; i < 15; ++i) owner_table[owner++] = &restart_owners->cameras[i];
    for (unsigned i = 0; i < 15; ++i) owner_table[owner++] = &restart_owners->views[i];
    for (unsigned i = 0; i < 30; ++i) owner_table[owner++] = &restart_owners->opaque[i];
    for (unsigned i = 0; i < 30; ++i) {
        owner_table[owner++] = restart_owners->streams[i];
        for (unsigned j = 0; j < 32; ++j)
            restart_owners->streams[i][j] = (uint16_t)(0x9173u + i * 997u + j * 103u);
    }
    assert(owner == sizeof owner_table / sizeof *owner_table);
    for (unsigned i = 0; i < 15; ++i) {
        classes[i] = (uint8_t)((i + variant * 3u) % 8u);
        racers[i].engine_trail_bank = stored_owner(&restart_owners->blocks[i]);
        racers[i].wingtip_trail_0 = stored_owner(&restart_owners->blocks[15 + i]);
        racers[i].wingtip_trail_1 = stored_owner(&restart_owners->blocks[30 + i]);
        racers[i].drawenv_page_0 = stored_owner(&restart_owners->draws[i]);
        racers[i].drawenv_page_1 = stored_owner(&restart_owners->draws[15 + i]);
        racers[i].droid.handler = stored_owner(&restart_owners->opaque[i]);
        racers[i].droid_model = stored_owner(&restart_owners->opaque[15 + i]);
        racers[i].camera = stored_owner(&restart_owners->cameras[i]);
        racers[i].camera_transform = stored_owner(&restart_owners->views[i]);
        racers[i].target_section = stored_owner(&sections[(i * 7u + variant) % SECTION_COUNT]);
        racers[i].droid.section = stored_owner(&sections[(i * 5u + variant + 1u) % SECTION_COUNT]);
        racers[i].f39c = racers[i].saved_f39c = camera_retained;
        recording_fixture(&racers[i].recording, i, 0, variant, first_mode);
        recording_fixture(&racers[i].remote, i, 1, variant, first_mode);
        racers[i].participant_enabled = (uint8_t[]){0,1,2,255}[(i + variant) % 4];
    }
    restart_state = (ShipRecordingRestart){.grid=&state, .racers=racers,
        .classes=classes, .entrants=entrants, .seed=0x7a31e579u,
        .random=0xfedc1379u, .query_seed=0x01234567u,
        .selected=(int32_t)((variant + 7u) % 15u), .reset=-179,
        .racer_count=0,
        .start_handler=handler_start, .camera_handler=(void (*)())camera_restart,
    };
}
static void restart_bind(void)
{
    bind_inputs();
    memcpy(&retained_owners, restart_owners, sizeof retained_owners);
    memcpy(retained_classes, classes, sizeof retained_classes);
    retained_restart = restart_state;
}
static void restart_capture(unsigned kind)
{
    assert(!memcmp(before.sections, sections, sizeof before.sections));
    assert(!memcmp(before.faces, faces, sizeof before.faces));
    assert(!memcmp(before.points, points, sizeof before.points));
    assert(!memcmp(before.laps, laps, sizeof before.laps));
    assert(!memcmp(&before.circuit, circuit, sizeof *circuit));
    assert(!memcmp(&before.tuning, tuning, sizeof *tuning));
    assert(!memcmp(before.setup, setup, sizeof before.setup));
    assert(!memcmp(&before.gte, gte, sizeof *gte));
    assert(!memcmp(&retained_owners, restart_owners, sizeof retained_owners));
    if (kind == 4) {
        assert(!memcmp(before.racers, racers, sizeof before.racers));
        assert(!memcmp(before.order, order, sizeof before.order));
        assert(!memcmp(before.active, active, sizeof before.active));
        assert(!memcmp(before.entrants, entrants, sizeof before.entrants));
        assert(!memcmp(retained_classes, classes, sizeof retained_classes));
        assert(before.state.active_count == state.active_count);
    }
    assert(entrants[15] == before.entrants[15]);
    before.state.active_count = state.active_count;
    assert(!memcmp(&before.state, &state, sizeof state));
    if (kind != 6) {
        assert(restart_state.seed == retained_restart.seed);
        assert(restart_state.random == retained_restart.random);
        assert(restart_state.query_seed == retained_restart.query_seed);
        assert(restart_state.reset == retained_restart.reset);
    }
    retained_restart.seed = restart_state.seed;
    retained_restart.random = restart_state.random;
    retained_restart.query_seed = restart_state.query_seed;
    retained_restart.reset = restart_state.reset;
    assert(!memcmp(&retained_restart, &restart_state, sizeof restart_state));
    word(kind);
    for (unsigned i = 0; i < SHIP_COUNT; ++i) ship_dump(&ships[i]);
    for (unsigned i = 0; i < SHIP_COUNT; ++i) restart_racer_dump(&racers[i]);
    raw(classes, 15); raw(entrants, 16);
    for (unsigned i = 0; i < 16; ++i) half(order[i]);
    half(state.active_count);
    for (unsigned i = 0; i < SHIP_COUNT; ++i) {
        half(active[i].lap_position); half(active[i].ship_index);
    }
    word(restart_state.seed); word(restart_state.random); word(restart_state.query_seed);
    word((uint32_t)restart_state.selected); word((uint32_t)restart_state.reset);
    half(restart_state.racer_count);
    for (unsigned i = 0; i < 30; ++i)
        for (unsigned j = 0; j < 32; ++j) half(restart_owners->streams[i][j]);
    for (unsigned i = 0; i < 32; ++i) {
        word(gte_read_data(gte, i)); word(gte_read_ctrl(gte, i));
    }
}
static void grid_restart_suite(void)
{
    static const uint8_t tracks[] = {13,16,5,18,15,21,19};
    static const int32_t modes[] = {0,1,2,-1};
    for (unsigned count = 1; count <= 16; ++count)
        for (unsigned track = 0; track < sizeof tracks / sizeof *tracks; ++track)
            for (unsigned mode = 0; mode < sizeof modes / sizeof *modes; ++mode)
                for (unsigned position = 0; position < 3; ++position) {
                    restart_fixture(mode + position * 4u, count, modes[mode], tracks[track], 3);
                    for (unsigned i = 0; i < count; ++i)
                        order[i] = (int16_t)(position == 2 ? 5u + i % 3u : i % 15u);
                    int32_t index = order[position == 1 ? count - 1 : 0];
                    restart_bind();
                    ship_grid_restart(&state, index);
                    ++restart_cases; restart_capture(4);
                }
    /* Original explicitly initializes the otherwise unmatched slot one here. */
    for (unsigned track = 0; track < sizeof tracks / sizeof *tracks; ++track)
        for (unsigned variant = 0; variant < 2; ++variant) {
            restart_fixture(variant, 1, 1, tracks[track], 255);
            order[0] = 0; restart_bind();
            ship_grid_restart(&state, 14);
            ++restart_cases; restart_capture(4);
        }
}
static void slot_restore_suite(void)
{
    static const uint8_t tracks[] = {13,16,19,21};
    static const int32_t modes[] = {0,1,2,-1};
    for (unsigned count = 0; count <= 16; ++count)
        for (unsigned mode = 0; mode < sizeof modes / sizeof *modes; ++mode)
            for (unsigned track = 0; track < sizeof tracks / sizeof *tracks; ++track)
                for (unsigned remote = 0; remote < 2; ++remote)
                    for (unsigned variant = 0; variant < 2; ++variant) {
                        /* Mode one/count zero only copies dead stack locals: no
                         * placement consumes them; all reset/list writes are observed. */
                        restart_fixture(variant + track * 2u, count, modes[mode], tracks[track], 2);
                        unsigned source = (count + track * 3u + variant) % 15u;
                        Recording *recording = remote ? &racers[source].remote : &racers[source].recording;
                        /* Restore owns only fifteen bytes; constructor count sixteen
                         * also reaches this valid retained destination duplicate. */
                        if (count == 16) entrants[15] = recording->ships[0];
                        restart_bind();
                        ship_recording_grid_restore(&restart_state, recording);
                        ++restore_cases; restart_capture(5);
                    }
}
static void replay_restart_suite(void)
{
    static const int32_t modes[] = {0,1,2,-1};
    static const uint8_t first_modes[] = {0,2,3,255};
    static const uint8_t tracks[] = {13,16,19,21};
    for (unsigned count = 0; count <= 15; ++count)
        for (unsigned mode = 0; mode < sizeof modes / sizeof *modes; ++mode)
            for (unsigned eligibility = 0; eligibility < 5; ++eligibility)
                for (unsigned first = 0; first < sizeof first_modes / sizeof *first_modes; ++first)
                    for (unsigned empty_grid = 0;
                         empty_grid <= (modes[mode] == 1 && count ? 1u : 0u); ++empty_grid) {
                    unsigned variant = first + eligibility * 4u;
                    /* Racer iteration count and grid count are independent. Eligible
                     * mode-one sources also rebuild an empty grid, repeatedly when
                     * several sources qualify; only dead grid locals are copied. */
                    restart_fixture(variant, empty_grid ? 0 : count, modes[mode], tracks[first], first_modes[first]);
                    restart_state.racer_count = (uint16_t)count;
                    for (unsigned i = 0; i < 15; ++i) {
                        racers[i].control_type = (uint8_t[]){0,1,255,0,0,1,255,0}[(i + first) % 8];
                        racers[i].participant_enabled = (uint8_t[]){0,1,1,2,255,0,2,1}[(i + first) % 8];
                        /* All noneligible combinations remain noneligible, including
                         * type zero with nonboolean mode and nonzero type with one. */
                        if (racers[i].control_type == 0 && racers[i].participant_enabled == 1)
                            racers[i].participant_enabled = 255;
                        if ((eligibility == 1 && !i) ||
                            (eligibility == 2 && count && i == count - 1) ||
                            (eligibility == 3 && i % 3 == 0) || eligibility == 4) {
                            racers[i].control_type = 0; racers[i].participant_enabled = 1;
                        }
                    }
                    restart_bind();
                    ship_recording_restart(&restart_state);
                    ++replay_cases; restart_capture(6);
                }
}
static void initialize(void)
{
    FILE *exe = test_asset_open("files/SCES_028.45");
    assert(!fseek(exe, 0, SEEK_END)); long length = ftell(exe); assert(length > 0); rewind(exe);
    uint8_t *image = malloc((size_t)length);
    assert(image && fread(image, (size_t)length, 1, exe) == 1 && !fclose(exe));
    uint32_t load = ship_asset_u32(image + 0x18);
    assert(load <= 0x80175ff8u && 0x800u + (size_t)(0x801761f8u - load) <= (size_t)length);
    uint16_t (*tables[])[8] = {retail_tuning.mass, retail_tuning.max_thrust, retail_tuning.drag_divisor,
        retail_tuning.steering_gain, retail_tuning.yaw_rate_limit, retail_tuning.ground_response_divisor,
        retail_tuning.speed_cap, retail_tuning.speed_add};
    for (unsigned t = 0; t < 8; ++t)
        for (unsigned row = 0; row < 4; ++row)
            for (unsigned cls = 0; cls < 8; ++cls)
                tables[t][row][cls] = ship_asset_u16(image + 0x800u + 0x80175ff8u - load + t * 64 + row * 16 + cls * 2);
    ships = malloc(SHIP_COUNT * sizeof *ships); racers = malloc(SHIP_COUNT * sizeof *racers);
    sections = malloc(SECTION_COUNT * sizeof *sections); faces = malloc(FACE_COUNT * sizeof *faces);
    points = malloc(POINT_COUNT * sizeof *points); circuit = malloc(sizeof *circuit);
    laps = malloc(SECTION_COUNT * sizeof *laps); tuning = malloc(sizeof *tuning);
    setup = malloc(0x90); entrants = malloc(16); order = malloc(16 * sizeof *order);
    active = malloc(SHIP_COUNT * sizeof *active);
    assert(ships && racers && sections && faces && points && circuit && laps && tuning && setup && entrants && order && active);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)ships > UINT32_MAX && (uintptr_t)racers > UINT32_MAX &&
           (uintptr_t)sections > UINT32_MAX && (uintptr_t)circuit > UINT32_MAX &&
           (uintptr_t)faces > UINT32_MAX && (uintptr_t)points > UINT32_MAX &&
           (uintptr_t)laps > UINT32_MAX && (uintptr_t)tuning > UINT32_MAX);
#endif
    gte = &native_gte; ship_psyz_gte_bind(gte);
    free(image);
}
int main(int argc, char **argv)
{
    test_assets_require("check-modern-ship-construction", (const char *const[]){"files/SCES_028.45", NULL});
    assert(argc == 2); initialize(); output = fopen(argv[1], "wb"); assert(output);
    placement_suite(); boost_suite(); field_suite();
    assert(ftell(output) == 42511968L);
    classes = malloc(15); restart_owners = malloc(sizeof *restart_owners);
    assert(classes && restart_owners);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)restart_owners > UINT32_MAX);
#endif
    grid_restart_suite(); slot_restore_suite(); replay_restart_suite();
    assert(restart_cases == 1358 && restore_cases == 1088 && replay_cases == 1580);
    assert(ftell(output) == 130145910L);
    assert(!fclose(output));
    free(ships); free(racers); free(sections); free(faces); free(points); free(circuit);
    free(laps); free(tuning); free(setup); free(entrants); free(order); free(active);
    free(classes); free(restart_owners);
    printf("ship construction: %u placements, %u boosts, %u complete fields; %u single restarts, %u recording restores, %u replay initializers; all Ship/Racer scalar backing and actual owner identities, retained tails/streams, writable slots, replay globals and full GTE\n",
           placement_cases, boost_cases, field_cases, restart_cases, restore_cases, replay_cases);
    return 0;
}

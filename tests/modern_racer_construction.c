/* Native racer construction cases for the retail capture check. */
#include "racer_runtime.h"
#include "transform_ops.h"
#include "heap.h"
#include "asset.h"
#include "recording_save.h"
#include "racer_recording.h"
#include "recording.h"
#include "wipe/gte.h"
#include "test_assets.h"
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Racer *racers;
static Ship *ships;
static ViewCamera *cameras;
static ViewObject *views;
static Section *sections;
static uint16_t *old_bits;
static RacerResetBlock *blocks;
static void *temp_arena, *main_arena;
static FILE *exe;
static const size_t capacity = 15;
static ShipRacerRuntime runtime;
static ShipGameRenderer game;
static ShipRenderer renderer;
static ShipHudPackets hud;
static ShipDisplay display;
static CameraTracking tracking;
static uint8_t slots[15];
static void *host(const void *p) { return (void *)p; }
static void camera_reset(ViewCamera *a, Racer *b) { (void)a; (void)b; abort(); }
static void camera_reverse(ViewCamera *a, Racer *b) { (void)a; (void)b; abort(); }
static void player_start(Ship *a, int32_t b, int32_t c, ControlState *d) { (void)a; (void)b; (void)c; (void)d; abort(); }
static void player_control(Ship *a, int32_t b, int32_t c, ControlState *d) { (void)a; (void)b; (void)c; (void)d; abort(); }
static void ai_hover(Ship *a, int32_t b) { (void)a; (void)b; abort(); }
static void word(FILE *out, uint32_t value) { assert(fwrite(&value, 4, 1, out) == 1); }
/* Retail bytes M no longer stores: the fixture fill they held. */
static void retired(FILE *out, int fill, size_t size)
{
    for (size_t i = 0; i < size; ++i) assert(fputc(fill, out) != EOF);
}
static uint32_t asset_word(uint32_t address)
{
    uint8_t header[32], bytes[4];
    rewind(exe); assert(fread(header, sizeof header, 1, exe) == 1);
    uint32_t load = ship_asset_u32(header + 0x18);
    assert(address >= load && fseek(exe, 0x800u + address - load, SEEK_SET) == 0);
    assert(fread(bytes, 4, 1, exe) == 1);
    return ship_asset_u32(bytes);
}
static void arenas(void)
{
    memset(temp_arena, 0x5c, 0x30000);
    memset(main_arena, 0x5c, 0x28000);
    ship_heap_init(temp_arena, 0x30000, main_arena, 0x28000);
}
static void prepare(unsigned count, unsigned primary, unsigned variant)
{
    arenas();
    memset(racers, 0x5c, capacity * sizeof *racers);
    memset(ships, 0x5c, capacity * sizeof *ships);
    memset(cameras, 0x5c, capacity * sizeof *cameras);
    memset(views, 0x5c, 2 * capacity * sizeof *views);
    memset(sections, 0, 3 * sizeof *sections);
    for (unsigned i = 0; i < 3; ++i) {
        sections[i].pos[0] = (int32_t)i * 117 - 500;
        sections[i].pos[1] = (int32_t)i * -231 + 700;
        sections[i].pos[2] = (int32_t)i * 431 + 1;
        sections[i].prev = &sections[(i + 2) % 3];
        sections[i].next = &sections[(i + 1) % 3];
    }
    for (unsigned i = 0; i < capacity; ++i) {
        racers[i].camera = &cameras[i]; racers[i].camera_transform = &views[capacity + i];
        racers[i].recording.bits = racers[i].remote.bits = &old_bits[i];
        racers[i].engine_trail_bank = &blocks[i]; cameras[i].object = &views[i];
        ships[i].section = &sections[i % 3]; ships[i].handler = (void (*)())ai_hover;
        ships[i].angle[0] = (int16_t)(i * 711u - variant * 4093u);
        racers[i].participant_enabled = 0;
    }
    unsigned klass = variant % 13;
    memset(&hud, 0x5c, sizeof hud); memset(&tracking, 0x5c, sizeof tracking);
    renderer = (ShipRenderer){0}; game = (ShipGameRenderer){.renderer = &renderer};
    for (unsigned i = 0; i < count; ++i) slots[i] = count - 1 - i;
    runtime = (ShipRacerRuntime){.racers = racers, .ships = ships, .capacity = capacity,
        .display = &display, .game = &game, .hud = &hud, .tracking = &tracking,
        .primary = primary, .secondary = (primary + 1) % capacity, .excluded = {2,3},
        .race_mode = variant & 1 ? 99 : 0, .participant_mode = variant & 2 ? 2 : 0,
        .entrant_slots = slots, .entrant_count = count,
        .callbacks = {camera_reset, player_start, ai_hover}};
    const uint32_t addresses[] = {0x80173b04u,0x80173b38u,0x80173b6cu,0x80173ba0u,0x80173bd4u,0x80173c08u};
    runtime.parameters = (ShipRacerClass){asset_word(addresses[0]+klass*4),asset_word(addresses[1]+klass*4),
        asset_word(addresses[2]+klass*4),asset_word(addresses[3]+klass*4),asset_word(addresses[4]+klass*4),asset_word(addresses[5]+klass*4)};
}
static void transform_dump(FILE *out, const TransformObject *object, unsigned linked)
{
    assert(fwrite(object, 0x44, 1, out) == 1);
    word(out, object->parent != NULL);
    assert((object->parent != NULL) == linked);
    word(out, object->unknown_48); word(out, object->unknown_4c);
}
static unsigned handler_role(void (*handler)())
{
    if (handler == (void (*)())player_start) return 1;
    if (handler == (void (*)())ai_hover) return 2;
    if (handler == (void (*)())player_control) return 3;
    abort();
}
static void racer_dump(FILE *out, unsigned i, unsigned primary)
{
    Racer *r = &racers[i];
    assert(fwrite(r, 5, 1, out) == 1); retired(out, 0x5c, 3);
    assert(fwrite(&r->feedback, sizeof r->feedback, 1, out) == 1);
#define FIELD(f) word(out, r->f)
    /* Retired +0xd4, +0xe0, +0xf4, +0x104 and +0x374..+0x37a: the allocation
     * clears +0xd4 (ra 80133a3c), the grid reset stores 0, 256, 0 and 320, 256,
     * 512, 256 in the rest (ra 80133bf0, 80133e60), and the restart repeats all
     * but +0x104. */
    word(out, 0); word(out, 0); word(out, 256); FIELD(destroyed); FIELD(place);
    FIELD(rival_arrow_frame); FIELD(rival_arrow_target_frame); word(out, 0); FIELD(route_icon_running); FIELD(route_icon_closing);
    FIELD(route_icon_substep); FIELD(route_icon_phase); FIELD(camera_left); FIELD(camera_right); word(out, 320);
    word(out, 256); word(out, 512); word(out, 256); FIELD(pickup_blink_timer);
#undef FIELD
    assert(fwrite(r->lap_best_marks, 8, 1, out) == 1);
    word(out, r->engine_trail_bank == NULL); word(out, r->recording.bits == NULL);
    assert(r->engine_trail_bank == NULL && r->recording.bits == NULL);
    if (i == primary) assert(fwrite(host(r->remote.bits), 0x3000, 1, out) == 1);
    else assert(host(r->remote.bits) == &old_bits[i]);
    word(out, handler_role(ships[i].handler));
    word(out, r->f39c == camera_reverse ? 2 : 1);
    assert(r->f39c == camera_reset || r->f39c == camera_reverse);
    ViewCamera *camera = host(r->camera);
    assert(fwrite(camera->rot, sizeof camera->rot, 1, out) == 1); retired(out, 0x5c, 6);
    assert(fwrite(camera->lag, sizeof camera->lag, 1, out) == 1); retired(out, 0x5c, 2);
    assert(fwrite(&camera->flag_1c, 1, 1, out) == 1); retired(out, 0x5c, 3);
    transform_dump(out, host(camera->object), 1); transform_dump(out, host(r->camera_transform), 0);
    assert(host(((ViewObject *)host(camera->object))->rotation) == host(r->camera_transform));
}
static void construction_case(FILE *out, int32_t input, unsigned primary, unsigned variant)
{
    unsigned count = (uint16_t)input;
    prepare(count, primary, variant);
    Racer retained[15]; Ship retained_ships[15];
    memcpy(retained, racers, sizeof retained); memcpy(retained_ships, ships, sizeof retained_ships);
    ship_racers_allocate(&runtime, input);
    word(out, runtime.count);
    word(out, runtime.active - racers); word(out, runtime.extra - racers);
    assert(memcmp(&racers[count], &retained[count], (capacity-count)*sizeof *racers) == 0);
    assert(memcmp(&ships[count], &retained_ships[count], (capacity-count)*sizeof *ships) == 0);
    for (unsigned i = 0; i < count; ++i) {
        ViewCamera *camera = host(racers[i].camera);
        const uint8_t *section_bytes = (const uint8_t *)&camera->section;
        for (size_t j = 0; j < sizeof camera->section; ++j) assert(section_bytes[j] == 0x5c);
        racer_dump(out, i, primary);
    }
    for (unsigned i = 0; i < count; ++i) {
        racers[i].control_type = (i + variant) % 3;
        racers[i].destroyed = racers[i].place = 0x7e;
        memset(racers[i].lap_best_marks, 0x7d, sizeof racers[i].lap_best_marks);
        const ShipRacerCallbacks callbacks = {camera_reverse, player_control, ai_hover};
        ship_racer_restart(&runtime, i, &callbacks);
        racer_dump(out, i, primary);
        ViewCamera *camera = host(racers[i].camera);
        word(out, (Section *)host(camera->section) - sections);
        assert(camera->rot[0] == ships[i].angle[0]);
    }
}
/* Appended records never alter the construction capture prefix. Stream owners
 * include both 16-byte canaries; IDs replace only pointer representations. */
enum { SAVE_STREAMS = 30, SAVE_OWNER_BYTES = 0x3020 };
#define LOCAL(i) (*(Recording *)&racers[i].recording.rng_seed)
#define REMOTE(i) (*(Recording *)&racers[i].remote.rng_seed)
static uint8_t *save_streams, *save_alias;
static int32_t *save_selected;
static uint8_t *save_movie;
static Gte *save_gte;
static Gte save_native_gte;
static int32_t save_native_selected;
static uint8_t save_native_movie[8];
static unsigned save_calls, save_playback_calls;
static void save_raw(FILE *out, const void *p, size_t size)
{
    assert(fwrite(p, size, 1, out) == 1);
}
static void save_pointer(FILE *out, const void *pointer)
{
    const uint8_t *p = host(pointer);
    if (!p) { word(out, 0); word(out, 0); return; }
    uintptr_t at = (uintptr_t)p, base = (uintptr_t)save_streams;
    if (at >= base && at < base + SAVE_STREAMS * SAVE_OWNER_BYTES) {
        word(out, 1 + (at - base) / SAVE_OWNER_BYTES);
        word(out, (at - base) % SAVE_OWNER_BYTES);
        return;
    }
    base = (uintptr_t)save_alias;
    assert(at >= base && at < base + SAVE_OWNER_BYTES);
    word(out, SAVE_STREAMS + 1); word(out, at - base);
}
static void save_capture(FILE *out)
{
    for (unsigned i = 0; i < capacity; ++i) {
        Racer *r = &racers[i];
        save_raw(out, r, 5); retired(out, 0x95, 3); save_raw(out, &r->visibility_override, 0x4c - 8);
        assert(!r->engine_trail_bank && !r->wingtip_trail_0 && !r->wingtip_trail_1);
        word(out, 0); word(out, 0); word(out, 0);
        save_raw(out, &r->destroyed, 2); retired(out, 0x95, 0x8a);
        assert(!r->drawenv_page_1);
        assert(!r->drawenv_page_0); word(out, 0); word(out, 0);
        save_raw(out, &r->geom_offset_x, 8); retired(out, 0x95, 4); save_raw(out, &r->rival_arrow_frame, 12);
        retired(out, 0x95, 4); save_raw(out, &r->route_icon_running, 16);
        save_raw(out, &LOCAL(i), 0xe8); save_pointer(out, LOCAL(i).bits);
        save_raw(out, &REMOTE(i), 0xe8); save_pointer(out, REMOTE(i).bits);
        assert(!r->droid.section); word(out, 0);
        retired(out, 0x95, 4);
        save_raw(out, &r->droid.pos, offsetof(ShipDroid, turn) + sizeof r->droid.turn - offsetof(ShipDroid, pos));
        retired(out, 0x95, 4); save_raw(out, &r->droid.timer, 2);
        retired(out, 0x95, 2);
        assert(!r->droid.handler && !r->droid_model); word(out, 0);
        save_raw(out, &r->droid.state, 1); retired(out, 0x95, 1); save_raw(out, &r->droid.height, 2); word(out, 0);
        save_raw(out, &r->checkpoint_time_remaining, 0x22); retired(out, 0x95, 2);
        assert(!r->camera && !r->camera_transform); word(out, 0); word(out, 0);
        save_raw(out, &r->camera_left, 4); retired(out, 0x95, 12); save_raw(out, &r->lap_banner_timer, 2);
        retired(out, 0x95, 2); save_raw(out, r->target, 0x394 - 0x384);
        assert(!r->target_section); word(out, 0); word(out, r->pickup_blink_timer);
        assert(!r->f39c);
        assert(!r->saved_f39c);
        word(out, 0); word(out, 0);
        Ship *s = &ships[i];
        save_raw(out, s, 0xd8); word(out, handler_role(s->handler));
        assert(!s->section && !s->last_section); word(out, 0); word(out, 0);
        save_raw(out, &s->flags, 0x88);
    }
    save_raw(out, save_streams, SAVE_STREAMS * SAVE_OWNER_BYTES);
    save_raw(out, save_alias, SAVE_OWNER_BYTES);
    save_raw(out, save_movie, 8); word(out, *save_selected);
    for (unsigned i = 0; i < 32; ++i) word(out, gte_read_data(save_gte, i));
    for (unsigned i = 0; i < 32; ++i) word(out, gte_read_ctrl(save_gte, i));
}
static void save_prepare(unsigned index, unsigned variant, int32_t clock, bool alias)
{
    memset(racers, 0x95, capacity * sizeof *racers);
    memset(ships, 0x39, capacity * sizeof *ships);
    for (size_t i = 0; i < SAVE_STREAMS * SAVE_OWNER_BYTES; ++i)
        save_streams[i] = (uint8_t)(i * 73u + i / 251u + variant * 17u);
    memset(save_alias, 0xda, SAVE_OWNER_BYTES);
    memset(save_movie, 0x6b, 8);
    for (unsigned i = 0; i < capacity; ++i) {
        Racer *r = &racers[i]; Ship *s = &ships[i];
        r->ship_index = (i * 7 + 3) % 15;
        r->engine_trail_bank = r->wingtip_trail_0 = r->wingtip_trail_1 = NULL;
        r->drawenv_page_0 = NULL;
        r->drawenv_page_1 = NULL; r->saved_f39c = NULL;
        r->droid.handler = NULL; r->droid_model = NULL; r->camera = NULL;
        r->camera_transform = NULL; r->target_section = NULL; r->f39c = NULL;
        r->droid.section = NULL;
        for (unsigned b = 0; b < 0xe8; ++b) {
            ((uint8_t *)&LOCAL(i))[b] = (uint8_t)(b * 19u + i * 43u + variant);
            ((uint8_t *)&REMOTE(i))[b] = (uint8_t)(b * 31u + i * 23u + variant + 7u);
        }
        uint16_t *local = (uint16_t *)(save_streams + 2 * i * SAVE_OWNER_BYTES + 16);
        uint16_t *remote = (uint16_t *)(save_streams + (2 * i + 1) * SAVE_OWNER_BYTES + 16);
        LOCAL(i).bits = local; REMOTE(i).bits = remote; s->handler = (void (*)())ai_hover;
        s->section = s->last_section = NULL;
        s->ship_index = (i + 11) % 15; s->cls = (i + 5) % 13;
        s->race_time = (int32_t)(0x61234567u + i * 0x10203u);
    }
    ships[index].race_time = clock;
    save_selected = alias ? (int32_t *)(save_alias + 16 + 0x100) : &save_native_selected;
    if (alias) {
        uint32_t final = (index + 7) % 15;
        memcpy((uint8_t *)host(LOCAL(index).bits) + 0x100, &final, 4);
        REMOTE(index).bits = (uint16_t *)(save_alias + 16);
    }
    *save_selected = (int32_t)index;
    int32_t initial = (int32_t)index;
    memcpy(save_alias + 16 + 0x100, &initial, 4);
    gte_reset(save_gte);
    for (unsigned i = 0; i < 32; ++i) {
        gte_write_data(save_gte, i, 0x13579bdfu ^ i * 0x1020304u ^ variant);
        gte_write_ctrl(save_gte, i, 0x2468ace0u ^ i * 0x4030201u);
    }
}
static void save_execute(FILE *out)
{
    Racer expected[15]; Ship before[15];
    memcpy(expected, racers, sizeof expected); memcpy(before, ships, sizeof before);
    uint8_t *stream_before = malloc(SAVE_STREAMS * SAVE_OWNER_BYTES);
    uint8_t alias_before[SAVE_OWNER_BYTES], movie_before[8];
    assert(stream_before); memcpy(stream_before, save_streams, SAVE_STREAMS * SAVE_OWNER_BYTES);
    memcpy(alias_before, save_alias, sizeof alias_before); memcpy(movie_before, save_movie, 8);
    Gte gte_before = *save_gte;
    unsigned first = (unsigned)*save_selected;
    Recording *local = (Recording *)&expected[first].recording.rng_seed;
    Recording *remote = (Recording *)&expected[first].remote.rng_seed;
    uint16_t *destination = host(remote->bits);
    local->clock = ships[first].race_time;
    *remote = *local;
    remote->bits = REMOTE(first).bits;
    /* These retail-reachable cases only change selection during stream copy. */
    uint8_t *expected_destination;
    if (destination == (uint16_t *)(save_alias + 16)) expected_destination = alias_before + 16;
    else expected_destination = stream_before + ((uint8_t *)destination - save_streams);
    memcpy(expected_destination, host(LOCAL(first).bits), 0x3000);
    unsigned final = first;
    if (destination == (uint16_t *)(save_alias + 16)) memcpy(&final, expected_destination + 0x100, 4);
    ((Recording *)&expected[final].remote.rng_seed)->stopped = 0;
    movie_before[5] = 1;
    const ShipRecordingSave state = {racers, ships, save_selected, save_movie + 5};
    ship_recording_save(&state);
    assert(!memcmp(expected, racers, sizeof expected));
    assert(!memcmp(before, ships, sizeof before));
    assert(!memcmp(stream_before, save_streams, SAVE_STREAMS * SAVE_OWNER_BYTES));
    assert(!memcmp(alias_before, save_alias, sizeof alias_before));
    assert(!memcmp(movie_before, save_movie, 8) && (unsigned)*save_selected == final);
    assert(!memcmp(&gte_before, save_gte, sizeof gte_before));
    free(stream_before); ++save_calls; save_capture(out);
}
static void save_transition(FILE *out, unsigned index, unsigned mode)
{
    static const uint32_t flags[] = {0x8210, 0x8210, 0, 0x4040};
    static const uint8_t a[] = {0x81, 0x81, 0x23, 0xfe};
    static const uint8_t b[] = {0x42, 0x42, 0xe1, 0x11};
    static const uint8_t c[] = {0x73, 0x73, 0x15, 0x96};
    static const uint16_t scales[] = {1, 1, 31, 0};
    save_prepare(index, mode, INT32_MAX, false);
    Recording *local = &LOCAL(index);
    uint16_t *bits = local->bits;
    memset(local, 0, sizeof *local); local->bits = bits;
    local->modes[0] = (uint8_t)mode; local->mode = (uint16_t)mode; local->extra = 1;
    for (unsigned i = 0; i < 15; ++i) { local->classes[i] = (i + 3) % 13; local->ships[i] = (i * 7) % 15; }
    memset(host(bits), 0, 0x3000); racers[index].control_kind = (uint8_t)mode;
    racers[index].recording_suppressed_actions = 0; ships[index].lap_number = 0;
    for (unsigned frame = 0; frame < 4; ++frame) {
        racers[index].flags_0c = flags[frame]; racers[index].target_1a = a[frame];
        racers[index].pitch_axis = b[frame]; racers[index].target_19 = c[frame];
        ship_recording_write(&racers[index], &ships[index], 127, scales[frame], 100 + frame);
    }
    assert(local->cursor == (mode == 1 ? 52 : 108));
    assert(local->last_cursor == local->cursor);
    save_execute(out);
    assert(REMOTE(index).bits != local->bits && !memcmp(host(REMOTE(index).bits), host(local->bits), 0x3000));
    /* Start the actual saved remote codec at its consumer boundary; do not
     * rebuild or re-encode the stream after saving it. */
    Recording *remote = &REMOTE(index);
    remote->cursor = 0; remote->previous_button_word = 0;
    remote->previous_pitch_axis = remote->previous_steer_axis = remote->previous_action_5_axis = 0;
    remote->mode_slot = 1;
    unsigned target = (index + 8) % 15;
    CountdownState countdown = {0}; int32_t scale = -1;
    const ShipRecordingPlayback playback = {&countdown, &scale, (void (*)())player_control, (void (*)())ai_hover, true};
    for (unsigned frame = 0; frame < 5; ++frame) {
        int32_t position = remote->cursor;
        ship_recording_play_remote(&playback, racers, ships, index, target);
        if (frame < 4) {
            assert(scale == scales[frame]);
            assert(racers[target].flags_0c == (flags[frame] | (mode == 2 ? 6u : mode == 3 ? 0x104u : 0u)));
            static const int32_t ends[2][4] = {{17, 18, 35, 52}, {35, 38, 73, 108}};
            assert(remote->cursor == ends[mode != 1][frame]);
            if (mode == 2 || mode == 3) assert(racers[target].target_1a == a[frame]);
            if (mode == 3) assert(racers[target].pitch_axis == b[frame]);
            if (mode == 2) assert(racers[target].target_19 == c[frame]);
            assert(remote->cursor > position && remote->cursor <= remote->last_cursor);
        } else assert(remote->cursor == position && position == remote->last_cursor);
        word(out, (uint32_t)scale); save_capture(out); ++save_playback_calls;
    }
}
static void recording_save_cases(FILE *out)
{
    save_streams = malloc(SAVE_STREAMS * SAVE_OWNER_BYTES); save_alias = malloc(SAVE_OWNER_BYTES);
    assert(save_streams && save_alias); save_movie = save_native_movie; save_gte = &save_native_gte;
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)save_streams > UINT32_MAX && (uintptr_t)save_alias > UINT32_MAX);
#endif
    static const int32_t clocks[] = {INT32_MIN, -1, 0, 1, 999999, INT32_MAX};
    for (unsigned alias = 0; alias < 2; ++alias)
        for (unsigned index = 0; index < 15; ++index)
            for (unsigned clock = 0; clock < sizeof clocks / sizeof *clocks; ++clock) {
                save_prepare(index, clock, clocks[clock], alias != 0); save_execute(out);
            }
    for (unsigned index = 0; index < 15; ++index)
        for (unsigned mode = 1; mode <= 3; ++mode) save_transition(out, index, mode);
    free(save_streams); free(save_alias);
}
int main(int argc, char **argv)
{
    test_assets_require("check-modern-racer-construction", (const char *const[]){"files/SCES_028.45", NULL});
    assert(argc == 2); exe = test_asset_open("files/SCES_028.45");
    temp_arena = malloc(0x30000); main_arena = malloc(0x28000);
    racers = malloc(capacity*sizeof *racers); ships = malloc(capacity*sizeof *ships);
    cameras = malloc(capacity*sizeof *cameras); views = malloc(2*capacity*sizeof *views);
    sections = malloc(3*sizeof *sections); old_bits = calloc(capacity, 2); blocks = calloc(capacity, sizeof *blocks);
    assert(temp_arena && main_arena && racers && ships && cameras && views && sections && old_bits && blocks);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)racers > UINT32_MAX && (uintptr_t)main_arena > UINT32_MAX);
#endif
    FILE *out = fopen(argv[1], "wb"); assert(out);
    for (unsigned variant = 0; variant < 13; ++variant)
        for (unsigned count = 0; count <= 15; ++count)
            construction_case(out, count, (count + variant) % 15, variant);
    construction_case(out, 65536, 0, 0); construction_case(out, 65537, 0, 1);
    construction_case(out, -65536, 14, 2);
    arenas();
    TransformObject *object = ship_view_allocate();
    assert(object); transform_dump(out, object, 0);
    TransformObject *last = object;
    for (;;) {
        object = ship_view_allocate();
        if (!object) break;
        last = object;
    }
    TransformObject retained;
    memcpy(&retained, last, sizeof retained);
    assert(ship_view_allocate() == NULL);
    assert(memcmp(&retained, last, sizeof retained) == 0);
    recording_save_cases(out);
    assert(fclose(out) == 0 && fclose(exe) == 0);
    free(temp_arena); free(main_arena); free(racers); free(ships); free(cameras); free(views);
    free(sections); free(old_bits); free(blocks);
    printf("racer construction: 211 allocation/reset scenarios, per-row restarts, selective transform initialization; %u winner saves, %u saved-stream remote playback visits\n", save_calls, save_playback_calls);
    return 0;
}

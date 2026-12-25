#define _POSIX_C_SOURCE 200809L
#include "wipe/demo.h"
#include "wipe/pad.h"
#include "wipe/scene.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(void)
{
    char directory[] = "/tmp/ship-demo-actions-XXXXXX";
    assert(mkdtemp(directory));
    char path[256], error[256];
    snprintf(path, sizeof path, "%s/actions.dmo", directory);
    const LinkSettings initial = {.flags = LINK_SETTINGS_ENABLED | (4u << LINK_SETTINGS_SIM_SHIFT)};
    const LinkSettings changed = {.flags = LINK_SETTINGS_ENABLED | (2u << LINK_SETTINGS_SIM_SHIFT)};
    const LinkControllers analog = {.axes = {0x75968080, 0x95708080}, .rumble = 2, .airbrakes = 0x320076};
    const LinkControllers neutral = {0};
    const uint8_t text[LINK_TEXT_KEYS] = {0};
    const uint32_t accelerate = PAD_CROSS | (PAD_CROSS << 16);
    const uint32_t brake_and_fire = PAD_L2 | (PAD_CIRCLE << 16);
    Demo *d = demo_create(path);
    assert(d && demo_record_session(d, &initial, &(LinkOriginal){0}, NULL, 0));
    demo_record_pads(d, 2);
    assert(demo_record_field(d, accelerate, analog, 0, &initial, text) == 1);
    DemoMark mark;
    assert(demo_record_mark(d, &mark));
    demo_record_race_field(d, PAD_UP, analog, 0, &initial, text);
    assert(demo_record_rewind(d, &mark));
    assert(demo_record_race_field(d, accelerate, analog, 0, &initial, text) == 2);
    assert(demo_record_race_field(d, brake_and_fire, neutral, 0, &changed, text) == 3);
    demo_close(d);

    /* A change in input kind alone must split the run. The action IDs do not
     * depend on the worker's pad bit layout. */
    FILE *file = fopen(path, "r");
    assert(file);
    char line[256];
    unsigned runs = 0;
    while (fgets(line, sizeof line, file)) {
        unsigned mask, count;
        if (sscanf(line, "hold %x %u", &mask, &count) == 2) {
            assert(runs++ == 0 && mask == accelerate && count == 1);
        } else if (sscanf(line, "actions %x %u", &mask, &count) == 2) {
            assert(runs == 1 || runs == 2);
            assert(mask == (runs++ == 1 ? 0x00200020u : 0x00400200u) && count == 1);
        }
    }
    assert(fclose(file) == 0 && runs == 3);

    d = demo_load(path, error, sizeof error);
    if (!d) fprintf(stderr, "%s\n", error);
    assert(d && demo_indexed(d) && demo_music_seed(d) == 0);
    DemoCursor cursor = {0};
    /* An exact session keeps its boot and menu actions, but its recorded
     * race pause is never a wait for the viewer, even on the last menu flip. */
    LinkFrame frame = {.phase = PHASE_MENU, .loading = 1};
    assert(!demo_frame_hidden(d, false, &frame));
    frame = (LinkFrame){.phase = PHASE_RACE, .halt = 1};
    assert(demo_frame_hidden(d, false, &frame) && !demo_frame_hidden(NULL, false, &frame));
    frame.halt = 0;
    frame.pause_picture = 1;
    assert(demo_frame_hidden(d, false, &frame));
    frame.pause_picture = 0;
    assert(!demo_frame_hidden(d, false, &frame));
    for (unsigned i = 0; i < 2; ++i) {
        assert(demo_pad(d, &cursor, PHASE_RACE, 0) == accelerate && cursor.words == i + 1);
        assert(cursor.settings.flags == initial.flags && !memcmp(&cursor.controllers, &analog, sizeof analog));
    }
    assert(demo_pad(d, &cursor, PHASE_RACE, 0) == brake_and_fire && cursor.words == 3 && demo_over(d, &cursor));
    assert(cursor.settings.flags == changed.flags && !memcmp(&cursor.controllers, &neutral, sizeof neutral));
    demo_close(d);

    LinkSettings locked = {.flags = LINK_SETTINGS_ENABLED | LINK_SETTINGS_SIM_RATE | (8u << LINK_SETTINGS_SIM_SHIFT),
        .video_preset = VIDEO_RIDICULOUS,
        .input_devices = LINK_INPUT_ACTION_MENU | LINK_INPUT_CONTROL_SETUP | LINK_INPUT_PLAYER_BRAKES |
                         LINK_INPUT_SIM_LOCKED | LINK_INPUT_FIXED_DISPLAY | LINK_INPUT_TOUCH};
    d = demo_create(NULL);
    const uint32_t music_seed = 0x1234a5a5u;
    assert(d && demo_record_session(d, &locked, &(LinkOriginal){0}, NULL, music_seed));
    demo_record_pads(d, 2);
    demo_record_field(d, 0, neutral, 0, &locked, text);
    link_set_osd_mode(&locked, OSD_FULL);
    locked.input_devices |= LINK_INPUT_TOUCH_DIGITAL | (TOUCH_OVERLAY_OFF << LINK_INPUT_TOUCH_SHIFT);
    locked.input_devices |= LINK_INPUT_CLASSIC_OPTION | LINK_INPUT_RETIRED_CLASSIC_BACKGROUND;
    locked.input_devices |= LINK_INPUT_MAPPINGS | LINK_INPUT_COMPACT_MENU | LINK_INPUT_VIDEO_V3 | LINK_INPUT_PLAYER_MENU;
    locked.draw_distance = SCENE_DRAW_ORIGINAL;
    locked.video_preset = VIDEO_CUSTOM | VIDEO_HAS_CUSTOM;
    demo_record_race_field(d, accelerate, analog, 0, &locked, text);
    assert(demo_record_copy(d, path));
    demo_close(d);
    d = demo_load(path, error, sizeof error);
    assert(d && demo_music_seed(d) == music_seed);
    cursor = (DemoCursor){0};
    const uint32_t host_flags = LINK_INPUT_ACTION_MENU | LINK_INPUT_CONTROL_SETUP | LINK_INPUT_PLAYER_BRAKES |
        LINK_INPUT_SIM_LOCKED | LINK_INPUT_FIXED_DISPLAY | LINK_INPUT_TOUCH;
    assert(demo_pad(d, &cursor, PHASE_MENU, 0) == 0 &&
           cursor.settings.input_devices == host_flags && cursor.settings.video_preset == VIDEO_RIDICULOUS);
    assert(demo_pad(d, &cursor, PHASE_RACE, 0) == accelerate && demo_over(d, &cursor));
    assert(cursor.settings.flags == locked.flags && cursor.settings.input_devices == locked.input_devices);
    assert(cursor.settings.video_preset == locked.video_preset);
    assert(cursor.settings.draw_distance == SCENE_DRAW_ORIGINAL);
    assert(link_osd_mode(&cursor.settings) == OSD_FULL);
    demo_close(d);

    /* Changing only a stick splits a field-indexed run; an old-style
     * digital hold immediately afterwards clears both stick samples. */
    const LinkControllers sticks = {.axes = {0x75968080, 0x95708080}};
    const LinkControllers turn = {.axes = {0x75a68080, 0x95708080}};
    d = demo_create(path);
    assert(d);
    demo_record_pads(d, 2);
    demo_record_part(d, DEMO_RACE, 20, 4, NULL);
    demo_record(d, PHASE_RACE, 0, accelerate, sticks);
    demo_record(d, PHASE_RACE, 0, accelerate, turn);
    demo_record(d, PHASE_RACE, 0, accelerate, neutral);
    demo_close(d);
    d = demo_load(path, error, sizeof error);
    assert(d && demo_session(d) == -1 && demo_pads(d) == 2);
    cursor = (DemoCursor){0};
    demo_enter(d, &cursor, DEMO_RACE);
    assert(demo_pad(d, &cursor, PHASE_RACE, 0) == accelerate);
    assert(!memcmp(&cursor.controllers, &sticks, sizeof sticks));
    assert(demo_pad(d, &cursor, PHASE_RACE, 0) == accelerate);
    assert(!memcmp(&cursor.controllers, &turn, sizeof turn));
    assert(demo_pad(d, &cursor, PHASE_RACE, 0) == accelerate && demo_over(d, &cursor));
    assert(!memcmp(&cursor.controllers, &neutral, sizeof neutral));
    demo_close(d);

    /* A zero line clock does not imply a delayed first draw. Old E tapes
     * label the first periodic check one field later if a word was skipped. */
    file = fopen(path, "w");
    assert(file);
    fputs("sync race 50 0 500 600 1 2 3 0 0 1 0\nhold 0 46\ncheck 97 1234\n"
          "sync race 150 0 1500 2600 1 2 3 0 0 1 0\nhold 0 44\ncheck 195 5678\n"
          "sync race 250 0 2500 4600 1 2 3 0 0 1 0\nhold 0 2\n"
          "sync race 350 4\nhold 0 2\n"
          "sync race 450 0\nearly\nhold 0 2\n"
          "sync race 550 0\nearly next\nhold 0 2\n", file);
    assert(fclose(file) == 0);
    d = demo_load(path, error, sizeof error);
    assert(d && !demo_race_late(d, 0) && demo_race_late(d, 1));
    assert(demo_race_late(d, 2) && !demo_race_late(d, 3));
    assert(!demo_race_late(d, 4) && !demo_race_late(d, 5));
    demo_close(d);

    d = demo_create(path);
    assert(d);
    const LinkStart start = {.instructions_lo = 500, .word = {600}};
    demo_record_part(d, DEMO_RACE, 50, 0, &start);
    demo_record_first(d, 4);
    for (unsigned i = 0; i < 46; ++i) demo_record(d, PHASE_RACE, 0, 0, neutral);
    demo_record_check(d, 97, 0x1234);
    demo_record_part(d, DEMO_RACE, 150, 0, &start);
    demo_record_first(d, 8);
    demo_record(d, PHASE_RACE, 0, PAD_CROSS, neutral);
    demo_close(d);
    d = demo_load(path, error, sizeof error);
    assert(d && demo_race_late(d, 0) && !demo_race_late(d, 1));
    demo_close(d);

    /* Both demo formats must keep reading after the retail ghost's mode
     * table would fill, including independent controller types per port. */
    const LinkControllers mixed[] = {
        {.axes = {0, 0}}, {.axes = {0x75968080, 0}}, {.axes = {0, 0x95708080}}, {.axes = {0x80808080, 0x95708080}},
    };
    enum { MIXED_FIELDS = 1024 };
    for (unsigned exact = 0; exact < 2; ++exact) {
        d = demo_create(path);
        assert(d);
        if (exact) assert(demo_record_session(d, &initial, &(LinkOriginal){0}, NULL, 0));
        demo_record_pads(d, 2);
        if (!exact) demo_record_part(d, DEMO_RACE, 20, 4, NULL);
        for (unsigned i = 0; i < MIXED_FIELDS; ++i) {
            const LinkControllers sample = mixed[i % (sizeof mixed / sizeof mixed[0])];
            if (exact) demo_record_race_field(d, accelerate, sample, 0, &initial, text);
            else demo_record(d, PHASE_RACE, 0, accelerate, sample);
        }
        demo_close(d);
        d = demo_load(path, error, sizeof error);
        assert(d);
        cursor = (DemoCursor){0};
        if (!exact) demo_enter(d, &cursor, DEMO_RACE);
        for (unsigned i = 0; i < MIXED_FIELDS; ++i) {
            assert(demo_pad(d, &cursor, PHASE_RACE, 0) == accelerate);
            assert(!memcmp(&cursor.controllers, &mixed[i % (sizeof mixed / sizeof mixed[0])], sizeof cursor.controllers));
        }
        assert(demo_over(d, &cursor));
        demo_close(d);
    }

    /* Adjacent neutral pause fields must not swallow or repeat the one
     * resume, and Triangle resumes without becoming a drive command. */
    const LinkRaceSetup race = {
        .mode = LINK_RACE_SINGLE, .track = 1, .team = {0, LINK_RACE_NO_TEAM}, .entrants = 8,
    };
    const LinkRaceResume resume = {
        .update = 1, .held = PAD_TRIANGLE, .controls = {PAD_TRIANGLE, 0}, .dim = 32, .dim_step = -8,
    };
    d = demo_create(path);
    assert(d && demo_record_race(d, &initial, &race, NULL));
    demo_record_field(d, 0, neutral, 0, &initial, NULL);
    demo_record_resume(d, &resume);
    /* Branch away from a recorded pause exit. The resumed branch inherits it exactly once. */
    assert(demo_record_mark_fast(d, &mark));
    demo_record_field(d, PAD_UP, neutral, 0, &initial, NULL);
    assert(demo_record_rewind(d, &mark));
    demo_record_field(d, 0, neutral, 0, &initial, NULL);
    demo_record_field(d, 0, neutral, 0, &initial, NULL);
    demo_record_race_field(d, PAD_TRIANGLE, neutral, 0, &initial, NULL);
    /* Playback from the open stream must include the pending hold and leave
     * the same race available for later publication. */
    Demo *preview = demo_play_copy(d, error, sizeof error);
    assert(preview && demo_words(preview) == 4 && !demo_indexed(preview));
    cursor = (DemoCursor){0};
    for (unsigned i = 0; i < 3; ++i) assert(demo_pad(preview, &cursor, PHASE_RACE, 0) == 0);
    assert(demo_pad(preview, &cursor, PHASE_RACE, 0) == PAD_TRIANGLE);
    demo_close(preview);
    demo_close(d);

    d = demo_load(path, error, sizeof error);
    assert(d);
    Demo *copy = demo_rerecord(d);
    assert(copy);
    cursor = (DemoCursor){0};
    while (!demo_over(d, &cursor)) {
        demo_pad(d, &cursor, PHASE_RACE, 0);
        assert(demo_rerecord_field(copy, &cursor) == cursor.words);
    }
    assert(demo_record_copy(copy, path));
    demo_close(copy);
    demo_close(d);
    d = demo_load(path, error, sizeof error);
    assert(d && demo_race_setup(d) && demo_race_setup(d)->track == race.track);
    assert(demo_words(d) == 4);
    assert(demo_frame_hidden(d, false, &frame) && !demo_frame_hidden(d, true, &frame));
    frame.loading = 1;
    assert(demo_frame_hidden(d, true, &frame));
    cursor = (DemoCursor){0};
    assert(demo_pad(d, &cursor, PHASE_RACE, 0) == 0 && !cursor.resume);
    assert(demo_pad(d, &cursor, PHASE_RACE, 0) == 0 && cursor.resume);
    assert(cursor.resume->held == PAD_TRIANGLE && cursor.resume->dim_step == -8);
    assert(demo_pad(d, &cursor, PHASE_RACE, 0) == 0 && !cursor.resume);
    assert(demo_pad(d, &cursor, PHASE_RACE, 0) == PAD_TRIANGLE && !cursor.resume && demo_over(d, &cursor));
    demo_close(d);

    /* The full session keeps its own words and checks. Rewinding past a
     * finish removes just that race; the replacement takes its number. */
    d = demo_create(path);
    assert(d && demo_record_session(d, &initial, &(LinkOriginal){0}, NULL, music_seed));
    demo_record_field(d, PAD_DOWN, neutral, 0, &initial, NULL);
    Demo *first = demo_create(NULL);
    assert(first && demo_record_race(first, &changed, &race, NULL));
    demo_record_race_field(first, PAD_L2, neutral, 0, &changed, NULL);
    assert(demo_index_race(d, first) && demo_record_mark_fast(d, &mark));
    demo_record_field(d, PAD_UP, neutral, 0, &initial, NULL);
    assert(demo_index_race(d, first));
    demo_close(first);
    assert(demo_record_rewind(d, &mark));
    demo_record_field(d, PAD_DOWN, neutral, 0, &initial, NULL);
    Demo *second = demo_create(NULL);
    LinkRaceSetup other = race;
    other.track = 2;
    assert(second && demo_record_race(second, &initial, &other, NULL));
    demo_record_resume(second, &resume);
    demo_record_field(second, 0, neutral, 0, &initial, NULL);
    demo_record_race_field(second, PAD_CROSS, neutral, 0, &changed, NULL);
    assert(demo_index_race(d, second));
    demo_close(second);
    demo_record_check(d, 2, 0x1234);
    demo_close(d);
    file = tmpfile();
    assert(file && demo_list_races(path, file, error, sizeof error));
    rewind(file);
    assert(fgets(line, sizeof line, file) && !strncmp(line, "1:", 2) && strstr(line, "porto-kora"));
    assert(fgets(line, sizeof line, file) && !strncmp(line, "2:", 2) && strstr(line, "sampa-run"));
    assert(!fgets(line, sizeof line, file) && !fclose(file));
    assert(!demo_load_race(path, 0, error, sizeof error));
    assert(!demo_load_race(path, 3, error, sizeof error));
    d = demo_load(path, error, sizeof error);
    assert(d && demo_indexed(d) && !demo_race_setup(d) && demo_words(d) == 2 && demo_check_count(d) == 1);
    copy = demo_rerecord(d);
    assert(copy);
    cursor = (DemoCursor){0};
    while (!demo_over(d, &cursor)) {
        assert(demo_pad(d, &cursor, PHASE_MENU, 0) == PAD_DOWN);
        assert(demo_rerecord_field(copy, &cursor) == cursor.words);
    }
    demo_close(d);
    assert(demo_record_copy(copy, path));
    demo_close(copy);
    d = demo_load_race(path, 1, error, sizeof error);
    assert(d && !demo_indexed(d) && demo_settings(d).flags == changed.flags);
    cursor = (DemoCursor){0};
    assert(demo_pad(d, &cursor, PHASE_RACE, 0) == PAD_L2 && demo_over(d, &cursor));
    demo_close(d);
    d = demo_load_race(path, 2, error, sizeof error);
    assert(d && demo_race_setup(d)->track == other.track && demo_check_count(d) == 0);
    cursor = (DemoCursor){0};
    assert(demo_pad(d, &cursor, PHASE_RACE, 0) == 0 && cursor.resume && cursor.resume->held == PAD_TRIANGLE);
    assert(demo_pad(d, &cursor, PHASE_RACE, 0) == PAD_CROSS && cursor.settings.flags == changed.flags);
    demo_close(d);

    /* Refreshing pre-index sessions must not opt them into capture timing. */
    file = fopen(path, "w");
    assert(file && fprintf(file, "session %u 0 0 0 0 0 0 4\nhold 0 1\n", initial.flags) > 0 && !fclose(file));
    d = demo_load(path, error, sizeof error);
    assert(d && !demo_indexed(d));
    copy = demo_rerecord(d);
    cursor = (DemoCursor){0};
    assert(copy && demo_pad(d, &cursor, PHASE_MENU, 0) == 0 && demo_rerecord_field(copy, &cursor) == 1);
    assert(demo_record_copy(copy, path));
    demo_close(copy);
    demo_close(d);
    d = demo_load(path, error, sizeof error);
    assert(d && !demo_indexed(d));
    demo_close(d);

    file = fopen(path, "w");
    assert(file && fputs("hold 4000 1 00000000 80808080\n", file) >= 0 && fclose(file) == 0);
    assert(!demo_load(path, error, sizeof error));

    const unsigned malformed[] = {1u << RACE_ACTIONS, 1u << (16 + RACE_ACCELERATE)};
    for (unsigned i = 0; i < sizeof malformed / sizeof *malformed; ++i) {
        d = demo_create(path);
        assert(d && demo_record_session(d, &initial, &(LinkOriginal){0}, NULL, 0));
        demo_record_field(d, PAD_CROSS, neutral, 0, &initial, text);
        demo_close(d);
        file = fopen(path, "a");
        assert(file && fprintf(file, "actions %x 1\n", malformed[i]) > 0 && fclose(file) == 0);
        assert(!demo_load(path, error, sizeof error));
    }
    d = demo_create(path);
    assert(d && demo_record_session(d, &initial, &(LinkOriginal){0}, NULL, 0));
    demo_record_field(d, 0, neutral, 0, &initial, NULL);
    assert(demo_record_menu_field(d, neutral, 0, &initial, NULL, 0x404) == 2);
    demo_record_field(d, PAD_DOWN, neutral, 0, &initial, NULL);
    demo_close(d);
    d = demo_load(path, error, sizeof error);
    cursor = (DemoCursor){0};
    assert(d && demo_pad(d, &cursor, PHASE_MENU, 3) == 0 && !cursor.menu_tap);
    assert(demo_pad(d, &cursor, PHASE_MENU, 3) == 0 && cursor.menu_tap == 0x404);
    assert(demo_pad(d, &cursor, PHASE_MENU, 3) == PAD_DOWN && !cursor.menu_tap && demo_over(d, &cursor));
    demo_close(d);
    file = fopen(path, "a");
    assert(file && fputs("menu-tap 404\nhold 0 2\n", file) >= 0 && fclose(file) == 0);
    assert(!demo_load(path, error, sizeof error));
    assert(unlink(path) == 0 && rmdir(directory) == 0);
    puts("native demo actions, menu taps and legacy stick samples passed");
}

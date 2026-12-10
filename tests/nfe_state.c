/* Original NFE instructions versus native widths. */
#define _POSIX_C_SOURCE 200809L
#include "nfe_state.h"
#include "game_scalars.h"
#include "frontend_race.h"
#include "nfe_save.h"
#include "wipe/gpu.h"
#include "resources.h"
#include <libgpu.h>
#include <libapi.h>
#include "asset.h"
#include "heap.h"
#include "test_assets.h"
#include "roster_capture.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define TEMP 0x80040000u
#define MAIN 0x800a0000u
#define MENU 0x80010000u
#define STACK 0x8003f000u
#define LINES 171
static heap_blk *temp, *main_heap;
static uint8_t *archive;
static size_t archive_bytes;
static FILE *out;
static unsigned seam;
static int nfe_trace_enabled;
static void nfe_trace(const char *phase,unsigned index)
{
    if (!nfe_trace_enabled) return;
    fprintf(stderr, "NFE TRACE seam=%u phase=%s index=%u",seam,phase,index);
    fputc('\n',stderr);
    fflush(stderr);
}

static void word(uint32_t value)
{
    assert(fwrite(&value, 4, 1, out) == 1);
}
static void arenas(void)
{
    memset(temp, 0xa5, 0x60000);
    memset(main_heap, 0xa5, 0x10000);
    ship_heap_init(temp, 0x60000, main_heap, 0x10000);
}
static void resource(unsigned index, unsigned retain)
{
    arenas();
    memcpy(temp, archive, archive_bytes);
    /* Staged in the temp prefix like retail; the reader borrows it. */
    size_t boundary = (archive_bytes + _Alignof(heap_blk) - 1) & ~(_Alignof(heap_blk) - 1);
    ship_heap_reset(temp, (uint8_t *)temp + boundary);
    (void)retain; /* native has no retained (executable-copy) archive */
    ship_archive_view(temp, (uint8_t *)temp + 0x58, ship_asset_u32((uint8_t *)temp + 0x50), index);
}
static void initialize(void)
{
    FILE *file = test_asset_open("files/WIPEOUT3/NFE.PB");
    assert(fseek(file, 0, SEEK_END) == 0);
    archive_bytes = ftell(file); rewind(file);
    archive = malloc(archive_bytes);
    assert(archive && fread(archive, archive_bytes, 1, file) == 1 && fclose(file) == 0);
    temp = malloc(0x60000); main_heap = malloc(0x10000);
    assert(temp && main_heap);
#if UINTPTR_MAX > UINT32_MAX
    assert((uintptr_t)temp > UINT32_MAX && (uintptr_t)main_heap > UINT32_MAX);
#endif
}
static void selection_cases(void)
{
    static const int16_t speeds[] = {-1, 0, 1, 2};
    unsigned n = 0;
    for (int16_t screen = 0; screen < 9; ++screen)
        for (int16_t option = 0; option < 5; ++option)
            for (uint8_t link = 0; link < 4; ++link)
                for (unsigned speed = 0; speed < 4; ++speed, ++n) {
                    ShipFrontendSelection state = {.screen=screen, .option=option,
                        .link_option=(int16_t)(n % 5), .speed=speeds[speed],
                        .track=(int16_t)(n % 8), .challenge_track=(int16_t)(n * 977), .link_status=link};
                    word((uint32_t)ship_frontend_mode(&state));
                    word((uint32_t)ship_frontend_track(&state));
                }
}
static void records_cases(void)
{
    char names[17][9]; int16_t times[22][4][4];
    for (unsigned i = 0; i < 17; ++i) {
        memset(names[i], 0xcc, 9);
        snprintf(names[i], 9, "P%u", i);
    }
    for (unsigned row = 0; row < 22; ++row)
        for (unsigned slot = 0; slot < 4; ++slot)
            for (unsigned col = 0; col < 4; ++col)
                times[row][slot][col] = (int16_t)(row * 977 + slot * 20131 + col * 17491);
    names[3][0] = 0;
    PlayerProfile *records = malloc(sizeof *records); assert(records);
    for (unsigned n = 0; n < 64; ++n) {
        memset(records, (uint8_t)(0x51 + n), sizeof *records);
        uint32_t color = n % 4 == 0 ? UINT32_MAX : n * 977;
        int32_t slot = n & 2 ? -1 : (int32_t)n;
        int32_t mode = slot == -1 ? n & 1 : INT32_MIN;
        ship_frontend_records_defaults(records, &color, names, times, slot, mode);
        word(color); assert(fwrite(records,sizeof *records,1,out)==1);
    }
    free(records);
}
static void controls_cases(void)
{
    static const uint32_t addresses[8] = {0x801cd964,0x801cd958,0x80197398,0x801a4b6c,
        0x801a5810,0x801cd98c,0x8019be48,0x8018f0b8};
    for (unsigned n = 0; n < 128; ++n) {
        ShipControlMap map;
        for (unsigned i = 0; i < 8; ++i)
            for (unsigned p = 0; p < 2; ++p)
                for (unsigned m = 0; m < 3; ++m)
                    map.action[i][p][m]=(uint16_t)(n*977+i*7919+p*2377+m*4153);
        uint8_t config[160]; memset(config,(uint8_t)(n+17),sizeof config);
        (void)addresses;
        ship_frontend_controls_pack(config,&map);
        assert(fwrite(config,sizeof config,1,out)==1);
        ship_frontend_controls_defaults(config);
        assert(fwrite(config,sizeof config,1,out)==1);
    }
}
static void text_cases(void)
{
    static const uint8_t custom[] = "\r\nA<>~#\r\nembedded\0<#\r!last\r\n";
    for (unsigned n = 0; n < 4; ++n) {
        resource(0, 0);
        uint32_t size = ship_asset_u32(archive + 0x5c);
        if (n & 2) {
            size = sizeof custom - 1;
            memcpy((uint8_t *)temp+0x100,custom,size);
            ship_asset_put32((uint8_t *)temp+0x58,0x100);
            ship_asset_put32((uint8_t *)temp+0x5c,size);
            ship_asset_put32((uint8_t *)temp+0x60,size);
        }
        uint8_t *lines[LINES] = {0};
        assert(ship_archive_entry_size()==size);
        ship_frontend_text_lines(lines,LINES,ship_archive_entry(0),size);
        ship_archive_next();
        assert(ship_archive.next==UINT32_MAX);
        uint8_t *first=lines[0];
#if UINTPTR_MAX > UINT32_MAX
        assert((uintptr_t)first>UINT32_MAX);
#endif
        assert(fwrite(first,size,1,out)==1);
        for(unsigned i=0;i<LINES;++i)word(lines[i]?(uint32_t)(lines[i]-first):UINT32_MAX);
    }
}
static void setup_state_cases(void)
{
    PlayerProfile *profile = malloc(sizeof *profile);
    uint8_t *menu = malloc(0x28c10);
    assert(profile && menu);
    for (unsigned n = 0; n < 128; ++n) {
        memset(menu, (uint8_t)(n + 19), 0x28c10);
        uint8_t *bytes = (uint8_t *)profile;
        for (unsigned i = 0; i < sizeof *profile; ++i)
            bytes[i] = (i + n) % 3 ? (uint8_t)(i * 173 + n) : 0;
        int32_t mode = n & 1, page = (int32_t)(n % 8) + 4;
        ShipFrontendMenuPage *pages = (void *)menu;
        pages[8].selected = (int16_t)((n / 8) % 8 - 2);
        ship_asset_put16(menu + 0x3b3e, 3);
        ship_asset_put16(menu + 0x250c6, 2);
        ship_asset_put16(menu + 0x25f98, 2);
        ship_asset_put16(menu + 0x28c0e, mode ? 2 : 1);
        ship_frontend_challenge_page(pages, profile, page, mode);
        assert(fwrite(menu, 0x28c10, 1, out) == 1);
        pages[3].selected = (int16_t)(n % 5 + 2);
        pages[39].selected = (int16_t)((n / 5) % 4);
        pages[40].selected = (int16_t)((n / 20) % 4);
        pages[4].selected = (int16_t)(n % 16);
        for (unsigned i = 0; i < 16; ++i) pages[4].items[i].enabled = 0;
        profile->trial_unlocks[mode][0][0] = 7;
        uint8_t status = (uint8_t)(n % 4);
        page = n % 3 ? 4 : 5;
        ship_frontend_class_page(pages, profile, page, mode, status);
        assert(fwrite(menu, 0x28c10, 1, out) == 1);
        assert(fwrite(profile, sizeof *profile, 1, out) == 1);
    }
    free(profile); free(menu);
}
static void record_page_cases(void)
{
    PlayerProfile *profile = malloc(sizeof *profile);
    ShipFrontendMenuPage *pages = malloc(0x28c10);
    assert(profile && pages);
    static const uint8_t flags[4] = {0, 1, 2, 255};
    for (unsigned n = 0; n < 48; ++n) {
        memset(pages, 0x5a, 0x28c10);
        memset(profile, 0xa5, sizeof *profile);
        for (unsigned row = 0; row < 4; ++row)
            for (unsigned i = 0; i < sizeof(UnlockRow); ++i)
                ((uint8_t *)&profile->unlocks.rows[row])[i] = flags[(i + row + n / 12) % 4];
        pages[4].selected = (int16_t)(((n / 3) % 4) | 0x5500);
        ship_asset_put16((uint8_t *)pages + 0x3b3e, 3);
        ship_asset_put16((uint8_t *)pages + 0x250c6, 2);
        ship_asset_put16((uint8_t *)pages + 0x25f98, n % 3 == 2 ? 3 : 2);
        ship_asset_put16((uint8_t *)pages + 0x28c0e, n % 3 == 0 ? 1 : 2);
        int32_t mode = n % 3;
        ship_frontend_class_availability(pages, profile, mode);
        assert(fwrite(pages, 0x28c10, 1, out) == 1);
        ship_frontend_record_pages(pages, profile, mode);
        assert(fwrite(pages, 0x28c10, 1, out) == 1);
        assert(fwrite(profile, sizeof *profile, 1, out) == 1);
    }
    free(profile); free(pages);
}
static void card_event_cases(void)
{
    for (unsigned n = 0; n < 64; ++n) {
        uint32_t handles[5], events[4];
        for (unsigned i = 0; i < 5; ++i) {
            uint32_t desc = 0xf0000011u + i;
            handles[i] = (uint32_t)OpenEvent(desc, 0x20, 0x2000, NULL);
            assert(handles[i] != UINT32_MAX && EnableEvent(handles[i]));
            if (n & (1u << i)) DeliverEvent(desc, 0x20);
        }
        for (unsigned i = 0; i < 4; ++i) events[i] = handles[(i * 3 + 1) % 5];
        if (n & 32) events[2] = events[0];
        ship_frontend_card_events_clear(events);
        for (unsigned i = 0; i < 5; ++i) {
            bool selected = false;
            for (unsigned j = 0; j < 4; ++j) selected |= handles[i] == events[j];
            uint32_t remaining = (uint32_t)TestEvent(handles[i]);
            assert(CloseEvent(handles[i]));
            assert(remaining == ((n & (1u << i)) && !selected));
            word(remaining);
        }
    }
}
static void challenge_launch_cases(void)
{
    ChallengeSettings settings[2][4][8];
    FILE *image = test_asset_open("files/SCES_028.45");
    uint8_t header[2048];
    assert(fread(header, sizeof header, 1, image) == 1);
    assert(fseek(image, 2048 + 0x801734ccu - ship_asset_u32(header + 0x18), SEEK_SET) == 0);
    assert(fread(settings, sizeof settings, 1, image) == 1 && fclose(image) == 0);
    Ship *ships = malloc(15 * sizeof *ships);
    ShipFrontendMenuPage *menu = malloc(0x28c10);
    RosterEntry roster, *entry = &roster;
    ChallengeResult storage, *challenge = &storage;
    uint8_t classes[15], entrants[15];
    assert(ships && menu);
    for (unsigned n = 0; n < 128; ++n) {
        memset(ships, 0x5a, 15 * sizeof *ships);
        memset(menu, 0x5a, 0x28c10); memset(entry, 0x5a, sizeof *entry);
        memset(challenge, 0xa5, sizeof *challenge);
        memset(classes, 0x33, 15); memset(entrants, 0x44, 15);
        const int16_t category = (int16_t)((int32_t)(n % 6) - 1);
        const uint8_t slot = (uint8_t)(n % 8);
        menu[8].selected = category;
        menu[9].selected = (int16_t)(0x5a00 | slot); /* Only the low byte is the retail slot. */
        ShipFrontendSelection selection = {.screen = 3, .option = 2, .link_option = 2,
            .speed = n & 1 ? 2 : 1, .link_status = 2};
        ship_asset_put16((uint8_t *)menu + 0x3b3e, 3);
        ship_asset_put16((uint8_t *)menu + 0x250c6, 2);
        ship_asset_put16((uint8_t *)menu + 0x25f98, 2);
        ship_asset_put16((uint8_t *)menu + 0x28c0e, (uint16_t)selection.speed);
        entry->ship_class_pool[1] = (uint8_t)((n + 3) % 8);
        unsigned kind = category == 1 ? 2 : category == 2 ? 1 : category == 3 ? 3 : 0;
        unsigned count = settings[n & 1][kind][slot].count;
        int32_t split = (n & 64) && count >= 2 && count <= 8;
        uint32_t seed = 0x12345678u + n * 977;
        int32_t recording = -7, result = -8, ready = -9, pickup = -10;
        uint8_t speed = 0xaa; int8_t limits[4];
        ShipRaceSetup race = {.ships = ships, .classes = classes, .entrants = entrants, .random = &seed,
            .primary = (int32_t)(n % 15), .secondary = (int32_t)((n + 7) % 15),
            .split = split, .phase = (int32_t)(n % 9), .link_status = 2, .challenge = challenge, .settings = settings,
            .recording_mode = &recording, .result_mode = &result, .roster_ready = &ready,
            .pickup_level = &pickup, .speed_flag = &speed, .limits = limits};
        ship_frontend_challenge_start(&race, entry, menu, &selection);
        word((uint32_t)race.phase); word(race.link_status);
        word(seed); word((uint32_t)recording); word((uint32_t)result); word((uint32_t)ready);
        word((uint32_t)pickup); word(speed);
        assert(fwrite(limits, sizeof limits, 1, out) == 1);
        roster_fixture_write(out, entry, 0x5a, false, false);
        assert(fwrite(challenge, sizeof *challenge, 1, out) == 1);
        assert(fwrite(classes, 15, 1, out) == 1 && fwrite(entrants, 15, 1, out) == 1);
        for (unsigned i = 0; i < 15; ++i) { word(ships[i].flags_ec); word(ships[i].cls); }
    }
    free(ships); free(menu);
}
/* 800c3f58: every menu mode, split/championship option, challenge kind and
 * course, link status/flag and the roster bytes its branches read. */
static void race_start_cases(void)
{
    enum { BANK = 44 * sizeof(ShipFrontendMenuPage) };
    static const int16_t modes[] = {-1, 0, 1, 2, 3, 4, 5, 6, 7};
    static const uint8_t counts[] = {0, 1, 2, 8, 9, 12};
    ShipFrontendMenuPage *pages = malloc(BANK);
    static RosterEntry entry[1];
    static ChallengeResult challenge[1];
    static uint8_t tracks[4], font_selection[2], font_value[1], ranges[11], tallies[0x24], league[0xac];
    static uint8_t link_status[1];
    static int16_t link[1];
    static int32_t phase[1], ready[1], split[1], primary[1], secondary[1], class_index[1];
    assert(pages);
    _Static_assert(sizeof(ChallengeResult) == 0x24, "challenge result precedes 8018ad64");
    for (unsigned i = 0; i < BANK; ++i) ((uint8_t *)pages)[i] = (uint8_t)(i * 29 + 7);
    unsigned n = 0;
    for (unsigned m = 0; m < sizeof modes / sizeof *modes; ++m)
        for (int16_t option = -1; option < 5; ++option)
            for (uint8_t status = 0; status < 3; ++status)
                for (unsigned v = 0; v < 8; ++v, ++n) {
                    pages[3].selected = modes[m]; pages[39].selected = option;
                    pages[40].selected = (int16_t)(n % 4); pages[43].selected = (int16_t)(n / 3 % 3);
                    pages[4].selected = (int16_t)((int32_t)(n / 2 % 6) - 1);
                    pages[5].selected = (int16_t)(n * 5 % 8); pages[6].selected = (int16_t)((n * 3 + 1) % 8);
                    pages[7].selected = (int16_t)((n * 7 + 2) % 8);
                    pages[8].selected = (int16_t)((int32_t)(n / 4 % 6) - 1);
                    pages[9].selected = (int16_t)(n * 977); pages[32].selected = (int16_t)(n * 31);
                    pages[26].items[0].value = (int16_t)(n * 4099);
                    memset(entry, (uint8_t)(0x5a + n), sizeof *entry);
                    entry->split_vertical = (uint8_t)(v & 1); entry->widescreen = (uint8_t)(v >> 1 & 1);
                    entry->configured_grid_size = counts[n / 2 % 6];
                    memset(challenge, (uint8_t)(0xa5 + n), sizeof *challenge);
                    for (unsigned i = 0; i < 0x24; ++i) tallies[i] = (uint8_t)(i * 3 + n);
                    for (unsigned i = 0; i < 0xac; ++i) league[i] = (uint8_t)(i * 5 + n);
                    for (unsigned i = 0; i < 11; ++i) ranges[i] = (uint8_t)(i * 37 + n);
                    memset(tracks, (uint8_t)(0x31 + n), 4);
                    font_selection[0] = font_selection[1] = font_value[0] = (uint8_t)(0x77 + n);
                    link_status[0] = status; link[0] = v & 4 ? (int16_t)(n | 1) : 0;
                    phase[0] = (int32_t)(0x5a000000u + n); ready[0] = -3; split[0] = -4;
                    primary[0] = -5; secondary[0] = -6; class_index[0] = -7;
                    const ShipFrontendRaceStart start = {
                        .pages = pages, .tracks = tracks, .font_selection = font_selection,
                        .font_value = font_value, .class_ranges = ranges, .challenge = challenge,
                        .tallies = tallies, .league = league, .link_status = link_status, .link = link[0],
                        .phase = phase, .roster_ready = ready, .split = split, .primary = primary,
                        .secondary = secondary, .class_index = class_index,
                    };
                    ship_frontend_race_start(&start, entry);
                    roster_fixture_write(out, entry, (uint8_t)(0x5a + n), false, false);
                    assert(fwrite(challenge, sizeof *challenge, 1, out) == 1);
                    assert(fwrite(tallies, 0x24, 1, out) == 1 && fwrite(league, 0xac, 1, out) == 1);
                    assert(fwrite(tracks, 4, 1, out) == 1 && fwrite(font_selection, 2, 1, out) == 1);
                    assert(fwrite(font_value, 1, 1, out) == 1 && fwrite(link_status, 1, 1, out) == 1);
                    word((uint32_t)phase[0]); word((uint32_t)ready[0]); word((uint32_t)split[0]);
                    word((uint32_t)primary[0]); word((uint32_t)secondary[0]); word((uint32_t)class_index[0]);
                }
    assert(n == 1296);

    /* The live menu derives projection from Aspect Ratio, not the stored
     * card value. Exercise both views and all aspect choices. */
    LinkSettings settings = {.input_devices = LINK_INPUT_MAPPINGS | LINK_INPUT_VIDEO_V3};
    const ShipFrontendRaceStart start = {
        .pages = pages, .tracks = tracks, .font_selection = font_selection, .font_value = font_value,
        .class_ranges = ranges, .challenge = challenge, .tallies = tallies, .league = league,
        .link_status = link_status, .phase = phase, .roster_ready = ready, .split = split,
        .primary = primary, .secondary = secondary, .class_index = class_index, .settings = &settings,
    };
    pages[39].selected = 0;
    for (unsigned r = 0; r < 2; ++r) {
        settings.flags = r ? LINK_SETTINGS_R_PROJECTION : 0;
        for (settings.aspect = ASPECT_4_3; settings.aspect <= ASPECT_OFF; ++settings.aspect) {
            const bool wide = !r && settings.aspect == ASPECT_16_9;
            entry->widescreen = !wide;
            pages[3].selected = 0;
            ship_frontend_race_start(&start, entry);
            assert(class_index[0] == (wide ? 3 : 0));
            pages[3].selected = 6;
            entry->split_vertical = 1;
            ship_frontend_race_start(&start, entry);
            assert(class_index[0] == (wide ? 11 : 8));
            entry->split_vertical = 0;
            ship_frontend_race_start(&start, entry);
            assert(class_index[0] == (wide ? SHIP_RACER_CLASS_WIDE_HORIZONTAL : 6));
        }
    }
    free(pages);
}
static void reset_cases(void)
{
    PlayerProfile *profile = malloc(sizeof *profile);
    CodeState storage, *codes = &storage;
    uint8_t flags[16];
    assert(profile);
    for (unsigned n = 0; n < 64; ++n) {
        uint8_t *bytes = (uint8_t *)profile;
        for (unsigned i = 0; i < sizeof *profile; ++i) bytes[i] = (uint8_t)(i * 173 + n);
        memset(codes, (uint8_t)(n + 33), sizeof *codes);
        codes->edit_indices[8] = codes->flags[0] = codes->flags[1] = codes->flags[2] = 0;
        if (!n) {
            memset(codes, 0, sizeof *codes);
            static const uint8_t names[2][9] = {{17,13,2,26,6,19,1,28,0}, {17,13,2,26,6,19,1,29,0}};
            memcpy(codes->p1_name_indices, names[0], 9);
            memcpy(codes->p2_name_indices, names[1], 9);
        }
        CodeState expected = *codes;
        memset(expected.flags, 1, sizeof expected.flags);
        memset(flags, 0xa5, 16);
        ship_frontend_state_reset(profile, codes, flags);
        assert(!memcmp(codes, &expected, sizeof expected));
        for (unsigned i = 0; i < 16; ++i) assert(flags[i] == 0);
        const uint8_t *scores = (const uint8_t *)profile + 0x1b80;
        for (unsigned i = 0; i < 8; ++i)
            assert(ship_asset_u32(scores + 0x644 + i * 24) == INT32_MAX);
        assert(fwrite(profile, sizeof *profile, 1, out) == 1);
        assert(fwrite(codes, sizeof *codes, 1, out) == 1);
        assert(fwrite(flags, 16, 1, out) == 1);
    }
    free(profile);
}
static void pad_card_cases(void)
{
    for (unsigned n = 0; n < 65536 + 2048; ++n) {
        ShipFrontendPad value = {.type = n < 65536 ? 0x4100 : 0x2300,
            .buttons = (uint16_t)(n * 977), .retained = 0x5a,
            .axis = {(uint8_t)(n & 1), (uint8_t)(n & 2), (uint8_t)(n & 4)},
            .tail = {0x55, 0xaa}};
        word((uint32_t)ship_frontend_pad_button(&value));
    }
    for (unsigned n = 0; n < 32; ++n) {
        uint8_t slots[2][15][88];
        memset(slots, (uint8_t)(n + 33), sizeof slots);
        ship_frontend_card_clear(slots[n & 1], "EMPTY");
        assert(fwrite(slots, sizeof slots, 1, out) == 1);
    }
}
#include "nfe_card.inc"
#include "nfe_save.inc"
#include "nfe_draw.inc"

#include "nfe_pages.inc"
int main(int argc, char **argv)
{
    test_assets_require("check-nfe-state", (const char *const[]){"files/WIPEOUT3/NFE.PB", "files/SCES_028.45", NULL});
    assert(argc==2);
    nfe_trace_enabled=getenv("SHIP_NFE_TRACE")!=NULL;
    initialize(); out=fopen(argv[1],"wb"); assert(out);
    for(seam=0;seam<2;++seam){
        nfe_trace("selection-cases",0);
        selection_cases();records_cases();controls_cases();text_cases();
        setup_state_cases();pad_card_cases();reset_cases();record_page_cases();challenge_launch_cases();race_start_cases();card_event_cases();
        glyph_work_cases();card_import_cases();unlock_refresh_cases();card_wait_cases();
    }
    for (seam = 0; seam < 2; ++seam) {
        nfe_trace("save-cases",0);
        save_cases();
        nfe_trace("card-open-cases",0);
        card_open_cases();
        nfe_trace("draw-cases",0);
        draw_cases();
        nfe_trace("seam-finished",seam);
    }
    code_guard_cases();
    page_bank_cases();
    assert(fclose(out)==0);
    free(temp); free(main_heap);
    free(archive);
    puts("NFE: 1440 selections, 128 record defaults, 256 control packs, 8 resource loads; "
         "256 challenge/class pages, 135168 pad queries, 64 directory clears, 128 name-preserving resets; "
         "4576 save names, 18304 paths, 1034 headers, 8 real icon loads; "
         "256 control defaults, 96 class availability, 96 record pages, 256 challenge launches, 2592 race starts, 128 card-event drains; "
         "64 event-bank opens, 128 settings imports, 314 unlock refreshes, 102 card waits; "
         "1024 drawing cases, undefined CODE read guards; 12 complete page banks");
    return 0;
}

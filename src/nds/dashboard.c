/* The sub display owns VRAM H. One 4bpp tile per visible cell (24 KiB),
 * written in place with halfword stores. No main-RAM framebuffer or 3D pass. */
#include "dashboard.h"
#ifdef DS_DASHBOARD
#include "game_main.h"
#include "game_state.h"
#include "progression.h"
#include "racer_effects.h"
#include "ds_save.h"
#include "frontend_language.h"
#include <stdio.h>
#include <string.h>

enum { BLACK, PANEL, GRID, MUTED, PAPER, CYAN, AMBER, RED, INK };
static uint16_t *canvas;
static int menu_screen = -1, menu_row;
static const char *menu_status;
static uint16_t *cell(int x, int y)
{
    return canvas + (y / 8 * 32 + x / 8) * 16 + (y % 8) * 2 + x % 8 / 4;
}

static void dot(int x, int y, unsigned color)
{
    uint16_t *p = cell(x, y);
    unsigned shift = (x & 3) * 4;
    *p = (*p & ~(15u << shift)) | (color << shift);
}

/* Solid panels are aligned to groups of four pixels. */
static void panel(int x, int y, int w, int h, unsigned color)
{
    const uint16_t fill = color * 0x1111;
    for (int j = y; j < y + h; ++j)
        for (int i = x; i < x + w; i += 4) *cell(i, j) = fill;
}

/* Five columns, bit zero at the top. The original thin, high-resolution
 * menu lettering is hard to read after shrinking to 256 pixels. */
static const uint8_t type[][5] = {
    ['A']={126,9,9,9,126}, ['B']={127,73,73,73,54}, ['C']={62,65,65,65,34},
    ['D']={127,65,65,65,62}, ['E']={127,73,73,73,65}, ['F']={127,9,9,9,1},
    ['G']={62,65,73,73,122}, ['H']={127,8,8,8,127}, ['I']={0,65,127,65,0},
    ['J']={32,64,65,63,1}, ['K']={127,8,20,34,65}, ['L']={127,64,64,64,64},
    ['M']={127,2,12,2,127}, ['N']={127,4,8,16,127}, ['O']={62,65,65,65,62},
    ['P']={127,9,9,9,6}, ['Q']={62,65,81,33,94}, ['R']={127,9,25,41,70},
    ['S']={70,73,73,73,49}, ['T']={1,1,127,1,1}, ['U']={63,64,64,64,63},
    ['V']={31,32,64,32,31}, ['W']={63,64,56,64,63}, ['X']={99,20,8,20,99},
    ['Y']={3,4,120,4,3}, ['Z']={97,81,73,69,67},
    ['0']={62,81,73,69,62}, ['1']={0,66,127,64,0}, ['2']={98,81,73,73,70},
    ['3']={34,65,73,73,54}, ['4']={24,20,18,127,16}, ['5']={39,69,69,69,57},
    ['6']={62,73,73,73,50}, ['7']={1,113,9,5,3}, ['8']={54,73,73,73,54},
    ['9']={38,73,73,73,62}, [':']={0,0,54,0,0}, ['.']={0,96,96,0,0},
    ['/']={96,16,8,4,3}, ['-']={8,8,8,8,8}, ['+']={8,8,62,8,8},
    ['[']={0,127,65,65,0}, [']']={0,65,65,127,0}, ['%']={99,19,8,100,99},
    /* The sub screen is uppercase; both encoded cases share these 33 cells. */
    [96]={126,9,9,9,126}, {127,73,73,73,49}, {127,73,73,73,54}, {127,1,1,1,1},
    {96,62,33,63,96}, {127,73,73,73,65}, {119,8,127,8,119}, {34,65,73,73,54},
    {127,16,8,4,127}, {126,33,17,9,126}, {127,8,20,34,65}, {64,62,1,1,127},
    {127,2,12,2,127}, {127,8,8,8,127}, {62,65,65,65,62}, {127,1,1,1,127},
    {127,9,9,9,6}, {62,65,65,65,34}, {1,1,127,1,1}, {7,72,72,72,63},
    {28,34,127,34,28}, {99,20,8,20,99}, {63,32,32,63,96}, {7,8,8,8,127},
    {127,64,127,64,127}, {63,32,63,32,127}, {1,127,72,72,48}, {127,72,48,0,127},
    {127,72,72,72,48}, {34,65,73,73,62}, {127,8,62,65,62}, {70,41,25,9,127},
    {126,75,74,75,66},
};

static void label(int x, int y, const char *s, int scale, int color)
{
    for (; x + 5 * scale <= 256 && *s; ++s, x += 6 * scale) {
        unsigned ch = (uint8_t)*s;
        if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
        if (ch > ']') {
            int letter = ship_russian_letter(ch);
            if (letter < 0) continue;
            ch = 96 + letter % SHIP_RU_LETTERS;
        }
        for (int i = 0; i < 5; ++i) {
            unsigned bits = type[ch][i];
            for (int j = 0; bits; ++j, bits >>= 1) {
                if (!(bits & 1)) continue;
                for (int dy = 0; dy < scale; ++dy)
                    for (int dx = 0; dx < scale; ++dx)
                        dot(x + i * scale + dx, y + j * scale + dy, color);
            }
        }
    }
}

static void page(const char *title, const char *tag)
{
    for (int i = 0; i < 256 * 192 / 4; ++i) canvas[i] = BLACK;
    panel(0, 0, 256, 25, PAPER);
    panel(0, 0, 8, 25, CYAN);
    label(15, 6, title, strlen(title) > 15 ? 1 : 2, INK);
    label(248 - 6 * (int)strlen(tag), 10, tag, 1, INK);
    panel(8, 166, 240, 1, GRID);
}

void dashboard_init(uint16_t *tiles, uint16_t *map, uint16_t *palette)
{
    static const uint16_t colors[] = {0x1441,0x2083,0x3126,0x5ed1,0x739c,0x6fa5,0x075f,0x253f,0x0c21};
    canvas = tiles;
    for (unsigned i = 0; i < sizeof colors / sizeof *colors; ++i) palette[i] = colors[i];
    for (int i = 0; i < 32 * 24; ++i) map[i] = i;
    dashboard_loading("MOUNTING GAME DATA", 0);
}

void dashboard_loading(const char *stage, unsigned step)
{
    menu_screen = -1;
    page("WIP3OUT", "NINTENDO DS");
    label(12, 60, stage, 2, PAPER);
    for (unsigned i = 0; i < 5; ++i) panel(12 + i * 48, 98, 40, 6, i <= step ? CYAN : GRID);
    label(12, 176, "ANTI-GRAVITY RACING", 1, MUTED);
}

/* Packed by assets.py from entry 5 of the same course bank as the race. */
static struct {
    int32_t cx, cz, scale;
    uint8_t path[112][14];
} plan;
static bool mirrored;

enum { MX = 16, MY = 38 };
static int track_pixel(int x, int y)
{
    if (mirrored) x = 111 - x;
    if (plan.path[y][x / 8] & (1u << (x & 7))) return PAPER;
    if (y && (plan.path[y-1][x / 8] & (1u << (x & 7)))) return MUTED;
    return x % 16 == 8 && y % 16 == 8 ? GRID : PANEL;
}

static void map_load(const ShipGame *game, int track, bool split)
{
    const uint8_t *numbers = ship_executable_at(&game->executable, 0x8016d918, 24);
    int code = numbers[track - 1];
    if (code >= 'a' && code <= 'z') code -= 'a' - 'A';
    char path[48];
    snprintf(path, sizeof path, "nitro:/WIPEOUT%c-TRACK%c0%c.map",
             race_cheat_flags.boosted_handling ? 'C' : '3', split ? 'M' : 'S', code);
    FILE *file = fopen(path, "rb");
    const bool loaded = file && fread(&plan, sizeof plan, 1, file) == 1;
    if (file) fclose(file);
    mirrored = event_script_flags != 0;
    panel(8, 31, 128, 126, PANEL);
    if (!loaded) {
        fprintf(stderr, "Cannot load %s\n", path);
        plan.scale = 0;
        label(24, 90, "MAP UNAVAILABLE", 1, MUTED);
        return;
    }
    for (int y = 0; y < 112; ++y)
        for (int x = 0; x < 112; ++x) {
            int color = track_pixel(x, y);
            if (color != PANEL) dot(MX + x, MY + y, color);
        }
}

static void time_label(int x, int y, int t, int scale)
{
    char text[16];
    if (t <= 0) strcpy(text, "-:--.--");
    else snprintf(text, sizeof text, "%d:%02d.%02d", t / 6000, t / 100 % 60, t % 100);
    label(x, y, text, scale, PAPER);
}

static const char *speed_name(const ShipGame *game, unsigned speed)
{
    return (const char *)ship_executable_at(&game->executable, 0x801749b8 + 8 * speed, 8);
}

void dashboard_menu(const ShipGame *game)
{
    const ShipFrontendRuntime *f = &game->host->frontend;
    const int screen = f->screen;
    const int row = f->pages[screen].selected;
    const char *status = ds_save_status();
    if (screen == menu_screen && row == menu_row && status == menu_status) return;
    menu_screen = screen;
    menu_row = row;
    menu_status = status;
    const int speed = f->pages[4].selected;
    if (screen == 5) {
        const ShipFrontendSelection selection = ship_game_frontend_selection(f->pages);
        int mode = ship_frontend_mode(&selection), id = ship_frontend_track(&selection);
        const uint8_t *length = ship_track_lengths[mode][mode ? id - 1 : row];
        const RecordEntry (*record)[4] = player_profile.records[f->pages[3].selected == 1][id - 1];
        page((const char *)f->pages[5].items[row].retained, speed_name(game, speed));
        map_load(game, id, false);
        char distance[16];
        snprintf(distance, sizeof distance, "%d.%02d KM", length[0], length[1]);
        label(148, 36, FRONTEND_LABEL(game, "DISTANCE", DS_DISTANCE), 1, CYAN);
        label(148, 49, distance, 2, PAPER);
        label(148, 78, FRONTEND_LABEL(game, "RACE RECORD", DS_RACE_RECORD), 1, CYAN);
        time_label(148, 91, record[0][speed].time, 2);
        label(148, 120, FRONTEND_LABEL(game, "LAP RECORD", DS_LAP_RECORD), 1, CYAN);
        time_label(148, 133, record[1][speed].time, 2);
    } else if (screen == 6 || screen == 7) {
        page((const char *)f->pages[screen].items[row].retained, FRONTEND_LABEL(game, "TEAM", DS_TEAM));
        const int team = race_force_class_one && !race_cheat_flags.boosted_handling ? 8 : ship_challenge_track_order(row);
        const uint8_t *scores = ship_team_ratings[team];
        for (int i = 0; i < 4; ++i) {
            int y = 43 + 30 * i;
            label(12, y, (const char *)game->language.strings[303 + i], 1, PAPER);
            int score = scores[(i + 3) % 4];
            for (int j = 0; j < 5; ++j) panel(128 + j * 24, y, 20, 7, j < score ? CYAN : GRID);
        }
    } else {
        const char *title = screen == 4 ? speed_name(game, speed) : screen == 1 ?
            (const char *)f->pages[1].items[row].retained : "WIP3OUT";
        page(title, screen == 4 ? FRONTEND_LABEL(game, "CLASS", DS_CLASS) :
                    FRONTEND_LABEL(game, "PILOT GUIDE", DS_PILOT_GUIDE));
        static const char *const keys[] = {"B", "A", "Y", "X", "L / R", "START"};
        const char *action[] = {FRONTEND_LABEL(game, "THRUST / CONFIRM", DS_THRUST_CONFIRM),
            FRONTEND_LABEL(game, "FIRE WEAPON", DS_FIRE_WEAPON), FRONTEND_LABEL(game, "DISCARD WEAPON", DS_DISCARD_WEAPON),
            FRONTEND_LABEL(game, "CAMERA / BACK", DS_CAMERA_BACK), FRONTEND_LABEL(game, "AIRBRAKES", DS_AIRBRAKES),
            FRONTEND_LABEL(game, "PAUSE", DS_PAUSE)};
        for (int i = 0; i < 6; ++i) {
            int y = 39 + 21 * i;
            panel(12, y - 4, 48, 15, PANEL);
            label(20, y, keys[i], 1, CYAN);
            label(76, y, action[i], 1, PAPER);
        }
    }
    label(12, 176, status ? status : FRONTEND_LABEL(game, "B  SELECT     X  BACK", DS_B_SELECT_X_BACK),
          1, status ? AMBER : MUTED);
}

static struct { int x, y; } markers[16];
static int marker_count, last_state;
static struct { int position, field, lap, speed, pickup, energy, last, best; } shown;

void dashboard_grid(const ShipGame *game)
{
    int family;
    const int id = game->entry.track_id;
    int slot = ship_challenge_class(id - 1, &family);
    if (family == 1) {
        extern const int32_t challenge_track_order_one[8];
        slot = challenge_track_order_one[slot];
    }
    const char *name = (const char *)ship_executable_at(&game->executable, 0x80174df8 + 64 * (8 * family + slot), 64);
    page(name, speed_name(game, game->entry.speed_class));
    map_load(game, id, race_split_screen != 0);
    marker_count = 0;
    last_state = -1;
}

static void marker(const Ship *s, int color)
{
    const int64_t world_x = mirrored ? -(int64_t)s->pos.vx : s->pos.vx;
    int x = 56 + (int)((world_x - plan.cx) * plan.scale >> 20);
    int y = 56 - (int)(((int64_t)s->pos.vz - plan.cz) * plan.scale >> 20);
    if (mirrored) x = 111 - x;
    if (x < 3 || y < 3 || x >= 109 || y >= 109) return;
    markers[marker_count].x = x;
    markers[marker_count++].y = y;
    const int radius = color == AMBER ? 2 : 3;
    for (int j = -radius; j <= radius; ++j)
        for (int i = -radius; i <= radius; ++i) {
            int distance = i*i + j*j;
            if (distance <= radius*radius) dot(MX+x+i, MY+y+j, distance > (radius-1)*(radius-1) ? INK : color);
        }
}

static void race_map(int player)
{
    if (!plan.scale) return;
    for (int k = 0; k < marker_count; ++k) {
        int x = markers[k].x, y = markers[k].y;
        const int r = k == marker_count - 1 || race_split_screen ? 3 : 2;
        for (int j = y-r; j <= y+r; ++j)
            for (int i = x-r; i <= x+r; ++i)
                if ((x-i)*(x-i) + (y-j)*(y-j) <= r*r) dot(MX+i, MY+j, track_pixel(i, j));
    }
    marker_count = 0;
    for (int i = 0; i < race_racer_count; ++i) {
        if (i == player || (race_ships[i].flags_ec & 0x8000)) continue;
        marker(&race_ships[i], race_split_screen && i == race_secondary_racer->ship_index ? RED : AMBER);
    }
    marker(&race_ships[player], CYAN);
}

static void number(int x, int y, int value, int total)
{
    char buf[16];
    snprintf(buf, sizeof buf, "%d/%d", value, total);
    panel(x, y, x == 144 ? 60 : 48, 14, BLACK);
    label(x, y, buf, 2, PAPER);
}

void dashboard_race(const ShipGame *game, bool paused)
{
    const ShipGameRace *race = &game->race;
    int state = paused ? 1 : ship_racers_disabled(race_racers, race->wrecks, race_racer_count) ? 2 : 0;
    const int player = race_primary_racer->ship_index;
    const Ship *s = &race_ships[player];
    int laps = race->limits[game->entry.speed_class];
    int lap = s->lap_number > 0 ? s->lap_number : 1;
    if (lap > laps) lap = laps;
    bool change = last_state != state;
    if (change) {
        last_state = state;
        memset(&shown, 0xff, sizeof shown);
        panel(140, 31, 116, 129, BLACK);
        panel(0, 168, 256, 24, BLACK);
        label(144, 35, FRONTEND_LABEL(game, "POSITION", DS_POSITION), 1, CYAN);
        label(208, 35, FRONTEND_LABEL(game, "LAP", DS_LAP), 1, CYAN);
        if (state) {
            label(144, 73, state == 1 ? FRONTEND_LABEL(game, "PAUSED", DS_PAUSED) :
                  FRONTEND_LABEL(game, "RESULTS", DS_RESULTS), 1, AMBER);
            for (int i = 0; i < laps && i < 5; ++i) {
                char line[] = "L1";
                line[1] += i;
                label(144, 89 + i * 14, line, 1, MUTED);
                time_label(172, 89 + i * 14, s->lap_times[i], 1);
            }
            label(12, 176, FRONTEND_LABEL(game, "RACE TIME", DS_RACE_TIME), 1, CYAN);
            time_label(84, 176, s->race_time, 1);
        } else {
            label(144, 73, FRONTEND_LABEL(game, "SPEED", DS_SPEED), 1, CYAN);
            label(210, 91, FRONTEND_LABEL(game, "KM/H", DS_KM_H), 1, MUTED);
            label(144, 116, FRONTEND_LABEL(game, "LAST", DS_LAST), 1, MUTED);
            label(144, 132, FRONTEND_LABEL(game, "BEST", DS_BEST), 1, MUTED);
            label(12, 176, FRONTEND_LABEL(game, "ENERGY", DS_ENERGY), 1, MUTED);
        }
    }
    if (!state || change) race_map(player);
    /* The simulation keeps all 15 slots, even in a one-ship time trial. */
    int field = 0;
    for (int i = 0; i < 15; ++i) field += !(race_ships[i].flags_ec & 0x8000);
    if (shown.position != race_primary_racer->place || shown.field != field) {
        shown.position = race_primary_racer->place;
        shown.field = field;
        number(144, 48, shown.position, field);
    }
    if (shown.lap != lap) {
        shown.lap = lap;
        number(208, 48, lap, laps);
    }
    if (state) return;
    char buf[16];
    int speed = race->speed_scale ? (s->update_displacement * 32 / race->speed_scale) * 3 / 100 : 0;
    if (speed != shown.speed) {
        shown.speed = speed;
        panel(144, 85, 64, 21, BLACK);
        snprintf(buf, sizeof buf, "%03d", speed);
        label(144, 85, buf, 3, PAPER);
    }
    int last = 0, best = 0;
    for (int i = 0; i < lap - 1 && i < 5; ++i) {
        last = s->lap_times[i];
        if (!best || last < best) best = last;
    }
    if (last != shown.last || best != shown.best) {
        shown.last = last;
        shown.best = best;
        panel(184, 116, 72, 24, BLACK);
        time_label(184, 116, last, 1);
        time_label(184, 132, best, 1);
    }
    int energy = 100 - race->energy[player];
    if (energy != shown.energy) {
        shown.energy = energy;
        for (int i = 0; i < 20; ++i) panel(56 + 4*i, 175, 4, 9, i * 5 < energy ? (energy <= 25 ? RED : CYAN) : GRID);
        snprintf(buf, sizeof buf, "%d%%", energy);
        panel(140, 176, 32, 7, BLACK);
        label(140, 176, buf, 1, PAPER);
    }
    if (shown.pickup != s->pickup) {
        static const char *const weapons[] = {"--", "AUTOPILOT", "CLOAK", "DRAIN", "MISSILE", "SHIELD",
            "MINES", "MULTI", "PLASMA", "FT", "QUAKE", "REFLECTOR", "E-PAK", "ROCKETS"};
        shown.pickup = s->pickup;
        panel(176, 172, 72, 15, PANEL);
        label(184, 176, s->pickup < 14 ? weapons[s->pickup] : "ROCKETS", 1, AMBER);
    }
}
#endif

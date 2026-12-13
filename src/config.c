#define _POSIX_C_SOURCE 200809L
#include "wipe/file_replace.h"
#include "wipe/config.h"
#include "wipe/platform.h"
#include "wipe/link.h"
#include "wipe/scene.h"
#include "wipe/pad.h"

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_keyboard.h>
#ifdef __ANDROID__
#include <SDL3/SDL_system.h>
#endif
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *const r_fps_names[R_FPS_COUNT] = {
    [R_FPS_DISPLAY] = "display", [R_FPS_PAL] = "pal", [R_FPS_60] = "60", [R_FPS_120] = "120",
    [R_FPS_144] = "144", [R_FPS_240] = "240", [R_FPS_UNCAPPED] = "uncapped",
};

static const VideoProfile video_presets[VIDEO_CUSTOM] = {
    [VIDEO_CLASSIC] = {
        .fps = R_FPS_PAL, .steps = 0, .color = COLOUR_DITHER, .aspect = ASPECT_4_3,
        .vsync = true, .input_lag_original = true, .draw_distance = SCENE_DRAW_ORIGINAL,
    },
    [VIDEO_IMPROVED] = {
        .fps = R_FPS_DISPLAY, .steps = 0, .color = COLOUR_TRUE, .aspect = ASPECT_4_3,
        .vsync = true, .draw_distance = SCENE_DRAW_ORIGINAL,
    },
    [VIDEO_MODERN] = {
        .fps = R_FPS_DISPLAY, .steps = 1, .color = COLOUR_TRUE, .aspect = ASPECT_OFF,
        .vsync = true, .draw_distance = SCENE_DRAW_ORIGINAL,
    },
    [VIDEO_REMASTERED] = {
        .fps = R_FPS_DISPLAY, .steps = 0, .color = COLOUR_TRUE, .aspect = ASPECT_OFF,
        .vsync = true, .draw_distance = SCENE_DRAW_ALL,
    },
    [VIDEO_RIDICULOUS] = {
        .fps = R_FPS_UNCAPPED, .steps = 8, .color = COLOUR_TRUE, .aspect = ASPECT_OFF,
        .vsync = R_VSYNC_REQUIRED, .draw_distance = SCENE_DRAW_ALL, .resolution = R_SCALE_MAX,
    },
};

VideoProfile video_preset(VideoPreset preset)
{
    return video_presets[preset];
}

VideoPreset video_match(const VideoProfile *profile, unsigned renderer)
{
    const VideoPreset first = renderer == TIMING_M ? VIDEO_CLASSIC : VIDEO_MODERN;
    const VideoPreset end = renderer == TIMING_M ? VIDEO_MODERN : VIDEO_CUSTOM;
    for (VideoPreset preset = first; preset < end; preset++) {
        const VideoProfile *p = &video_presets[preset];
        if (profile->fps != p->fps || profile->steps != p->steps || profile->color != p->color ||
            profile->aspect != p->aspect || profile->vsync != p->vsync ||
            profile->input_lag_original != p->input_lag_original) continue;
        if (renderer == TIMING_R && (profile->draw_distance != p->draw_distance ||
            profile->resolution != p->resolution || profile->box != p->box)) continue;
        return preset;
    }
    return VIDEO_CUSTOM;
}

static const char *const action_names[LINK_MAP_PLAYER_ACTIONS] = {
    "up", "down", "left", "right", "start", "accelerate", "fire", "change-view",
    "drop", "left-airbrake", "right-airbrake", "hyperthrust", "rear-view", "analog-pitch", "analog-steer",
};
static const char *const hotkey_names[LINK_HOTKEYS] = {
    "pause", "frame-advance", "turbo", "fast-forward", "switch-renderer", "osd", "fullscreen", "screenshot",
    "replay-camera", "toggle-hud", "cycle-box", "resolution-down", "resolution-up",
};
static const char *const menu_names[LINK_MENU_ACTIONS] = {
    "up", "down", "left", "right", "confirm", "back", "start", "cancel", "delete", "previous", "next",
};
/* The old button defaults, written as the action keys they stood for:
 * cross, circle, triangle and square become accelerate, fire, view and drop. */
static const uint16_t key_defaults[2][RACE_ACTIONS] = {
    {SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
     SDL_SCANCODE_RETURN, SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_S,
     SDL_SCANCODE_A, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT, SDL_SCANCODE_W, SDL_SCANCODE_Q},
    {SDL_SCANCODE_KP_8, SDL_SCANCODE_KP_2, SDL_SCANCODE_KP_4, SDL_SCANCODE_KP_6,
     SDL_SCANCODE_KP_ENTER, SDL_SCANCODE_KP_0, SDL_SCANCODE_KP_PERIOD, SDL_SCANCODE_KP_9,
     SDL_SCANCODE_KP_7, SDL_SCANCODE_KP_MULTIPLY, SDL_SCANCODE_KP_MINUS, SDL_SCANCODE_KP_3,
     SDL_SCANCODE_KP_1},
};
#define BUTTON(b) (SDL_GAMEPAD_BUTTON_##b + 1)
#define AXIS(a) (PAD_BIND_AXIS | (SDL_GAMEPAD_AXIS_##a + 1))
static const uint16_t pad_defaults[RACE_ACTIONS] = {
    BUTTON(DPAD_UP), BUTTON(DPAD_DOWN), BUTTON(DPAD_LEFT), BUTTON(DPAD_RIGHT), BUTTON(START),
    BUTTON(SOUTH), BUTTON(EAST), BUTTON(NORTH), BUTTON(WEST),
    AXIS(LEFT_TRIGGER), AXIS(RIGHT_TRIGGER), BUTTON(RIGHT_SHOULDER), BUTTON(LEFT_SHOULDER),
};
#define KEY(k) {MAP_KEYBOARD, SDL_SCANCODE_##k}
#define PAD(b) {MAP_PAD_ANY, BUTTON(b)}
#define PAD_AXIS(a, sign) {MAP_PAD_ANY, AXIS(a) | (sign)}
static const InputMapping hotkey_defaults[LINK_HOTKEYS][LINK_MAP_SLOTS] = {
    [LINK_HOTKEY_PAUSE] = {KEY(P)}, [LINK_HOTKEY_FRAME_ADVANCE] = {KEY(N)}, [LINK_HOTKEY_TURBO] = {KEY(SPACE)},
    [LINK_HOTKEY_FAST_FORWARD] = {KEY(TAB)}, [LINK_HOTKEY_SWITCH_RENDERER] = {KEY(F7)},
    [LINK_HOTKEY_OSD] = {KEY(F1)}, [LINK_HOTKEY_FULLSCREEN] = {KEY(F11)}, [LINK_HOTKEY_SCREENSHOT] = {KEY(F12)},
    [LINK_HOTKEY_REPLAY_CAMERA] = {KEY(F8)}, [LINK_HOTKEY_TOGGLE_HUD] = {KEY(F9)},
    [LINK_HOTKEY_BOX] = {KEY(F4)}, [LINK_HOTKEY_RESOLUTION_DOWN] = {KEY(F5)}, [LINK_HOTKEY_RESOLUTION_UP] = {KEY(F6)},
};
static const InputMapping menu_defaults[LINK_MENU_ACTIONS][LINK_MAP_SLOTS] = {
    [LINK_MENU_UP] = {KEY(UP), PAD(DPAD_UP), PAD_AXIS(LEFTY, PAD_BIND_NEGATIVE)},
    [LINK_MENU_DOWN] = {KEY(DOWN), PAD(DPAD_DOWN), PAD_AXIS(LEFTY, 0)},
    [LINK_MENU_LEFT] = {KEY(LEFT), PAD(DPAD_LEFT), PAD_AXIS(LEFTX, PAD_BIND_NEGATIVE)},
    [LINK_MENU_RIGHT] = {KEY(RIGHT), PAD(DPAD_RIGHT), PAD_AXIS(LEFTX, 0)},
    [LINK_MENU_CONFIRM] = {KEY(Z), PAD(SOUTH)}, [LINK_MENU_BACK] = {KEY(S), PAD(NORTH)},
    [LINK_MENU_START] = {KEY(RETURN), KEY(KP_ENTER), PAD(START)},
    [LINK_MENU_CANCEL] = {KEY(BACKSPACE), PAD(BACK)},
    [LINK_MENU_DELETE] = {KEY(A), KEY(DELETE), PAD(WEST)},
    [LINK_MENU_PREVIOUS] = {KEY(Q), KEY(PAGEUP), PAD(LEFT_SHOULDER)},
    [LINK_MENU_NEXT] = {KEY(W), KEY(PAGEDOWN), PAD(RIGHT_SHOULDER)},
};
#undef KEY
#undef PAD
#undef PAD_AXIS
#undef BUTTON
#undef AXIS

const char *config_pad_name(uint16_t code, bool *negative)
{
    *negative = (code & PAD_BIND_NEGATIVE) != 0;
    const int index = (code & PAD_BIND_CODE) - 1;
    if (index < 0) return "none";
    return code & PAD_BIND_AXIS ? SDL_GetGamepadStringForAxis((SDL_GamepadAxis)index)
                               : SDL_GetGamepadStringForButton((SDL_GamepadButton)index);
}

unsigned config_map_rows(unsigned page)
{
    return page < LINK_MAP_HOTKEYS ? LINK_MAP_PLAYER_ACTIONS : page == LINK_MAP_HOTKEYS ? LINK_HOTKEYS : LINK_MENU_ACTIONS;
}

void config_map_reset(Config *cfg, unsigned page)
{
    InputMapping (*rows)[LINK_MAP_SLOTS] = cfg->map[page];
    memset(rows, 0, sizeof cfg->map[page]);
    if (page == LINK_MAP_HOTKEYS) memcpy(rows, hotkey_defaults, sizeof hotkey_defaults);
    else if (page == LINK_MAP_MENU) memcpy(rows, menu_defaults, sizeof menu_defaults);
    else {
        const uint8_t pad = (uint8_t)(MAP_PAD_1 + page);
        for (unsigned a = 0; a < RACE_ACTIONS; a++) {
            rows[a][0] = (InputMapping){MAP_KEYBOARD, key_defaults[page][a]};
            rows[a][1] = (InputMapping){pad, pad_defaults[a]};
        }
        rows[LINK_MAP_PITCH][0] = (InputMapping){pad, PAD_BIND_AXIS | (SDL_GAMEPAD_AXIS_LEFTY + 1)};
        rows[LINK_MAP_STEER][0] = (InputMapping){pad, PAD_BIND_AXIS | (SDL_GAMEPAD_AXIS_LEFTX + 1)};
    }
}

bool config_map_keyboard(const Config *cfg, unsigned device)
{
    return device == MAP_KEYBOARD ||
        (device >= MAP_DEVICE_FIRST && device < MAP_DEVICE_FIRST + CONFIG_MAP_DEVICES &&
         cfg->map_devices[device - MAP_DEVICE_FIRST].keyboard);
}

static bool device_used(const Config *cfg, unsigned device)
{
    for (unsigned p = 0; p < LINK_MAP_PAGES; p++)
        for (unsigned r = 0; r < LINK_MAP_ROWS; r++)
            for (unsigned s = 0; s < LINK_MAP_SLOTS; s++)
                if (cfg->map[p][r][s].device == device) return true;
    return cfg->legacy_pad[0] == device || cfg->legacy_pad[1] == device;
}

unsigned config_map_device(Config *cfg, bool keyboard, const char *id, const char *label)
{
    if (!*id || strlen(id) >= CONFIG_DEVICE_ID) return MAP_NONE;
    int free_slot = -1;
    for (unsigned i = 0; i < CONFIG_MAP_DEVICES; i++) {
        MapDevice *d = &cfg->map_devices[i];
        if (d->id[0] && d->keyboard == keyboard && !strcmp(d->id, id)) {
            if (label && *label) snprintf(d->label, sizeof d->label, "%s", label);
            return MAP_DEVICE_FIRST + i;
        }
        if (free_slot < 0 && (!d->id[0] || !device_used(cfg, MAP_DEVICE_FIRST + i))) free_slot = (int)i;
    }
    if (free_slot < 0) return MAP_NONE;
    MapDevice *d = &cfg->map_devices[free_slot];
    *d = (MapDevice){.keyboard = keyboard};
    strcpy(d->id, id);
    snprintf(d->label, sizeof d->label, "%s", label && *label ? label : keyboard ? "KEYBOARD" : "CONTROLLER");
    return MAP_DEVICE_FIRST + (unsigned)free_slot;
}

static void map_compact(InputMapping row[LINK_MAP_SLOTS])
{
    unsigned n = 0;
    for (unsigned s = 0; s < LINK_MAP_SLOTS; s++)
        if (row[s].device) row[n++] = row[s];
    while (n < LINK_MAP_SLOTS) row[n++] = (InputMapping){0};
}

void config_map_add(InputMapping row[LINK_MAP_SLOTS], InputMapping mapping)
{
    map_compact(row);
    if (row[LINK_MAP_SLOTS - 1].device) {
        memmove(row, row + 1, (LINK_MAP_SLOTS - 1) * sizeof *row);
        row[LINK_MAP_SLOTS - 1] = (InputMapping){0};
    }
    for (unsigned s = 0; s < LINK_MAP_SLOTS; s++)
        if (!row[s].device) {
            row[s] = mapping;
            return;
        }
}

void config_map_delete_newest(InputMapping row[LINK_MAP_SLOTS])
{
    for (unsigned s = LINK_MAP_SLOTS; s-- > 0;)
        if (row[s].device) {
            row[s] = (InputMapping){0};
            return;
        }
}
static int pad_bind_code(const char *name)
{
    if (!strcmp(name, "none")) return 0;
    const SDL_GamepadButton button = SDL_GetGamepadButtonFromString(name);
    if (button != SDL_GAMEPAD_BUTTON_INVALID) return button + 1;
    char axis_name[24];
    size_t len = strlen(name);
    if (!len || len >= sizeof axis_name) return -1;
    const bool negative = name[len - 1] == '-';
    if (negative || name[len - 1] == '+') len--;
    memcpy(axis_name, name, len);
    axis_name[len] = '\0';
    const SDL_GamepadAxis axis = SDL_GetGamepadAxisFromString(axis_name);
    if (axis == SDL_GAMEPAD_AXIS_INVALID || (negative && axis >= SDL_GAMEPAD_AXIS_LEFT_TRIGGER)) return -1;
    return PAD_BIND_AXIS | (negative ? PAD_BIND_NEGATIVE : 0) | (axis + 1);
}


/* Escape always leaves capture, menus and fullscreen. */
bool config_key_bindable(unsigned scancode)
{
    return scancode != SDL_SCANCODE_ESCAPE && scancode < SDL_SCANCODE_COUNT &&
        *SDL_GetScancodeName((SDL_Scancode)scancode);
}

static bool stick_code(int code)
{
    return code > 0 && (code & PAD_BIND_AXIS) && !(code & PAD_BIND_NEGATIVE) &&
        (code & PAD_BIND_CODE) <= SDL_GAMEPAD_AXIS_RIGHTY + 1;
}

static bool controller_identity(const char *value)
{
    const size_t len = strlen(value);
    return len && strchr("spg", value[0]) && len == (value[0] == 'g' ? 33u : 49u) &&
        strspn(value + 1, "0123456789abcdef") == len - 1;
}

/* `port-N-map-ACTION-S`, `hotkey-ACTION-S` or `menu-ACTION-S`, S = 1..3. */
static bool map_key(const char *key, unsigned *page, unsigned *row, unsigned *slot)
{
    const char *name;
    const char *const *names;
    if (!strncmp(key, "port-", 5) && (key[5] == '1' || key[5] == '2') && !strncmp(key + 6, "-map-", 5)) {
        *page = (unsigned)(key[5] - '1');
        name = key + 11;
        names = action_names;
    } else if (!strncmp(key, "hotkey-", 7)) {
        *page = LINK_MAP_HOTKEYS;
        name = key + 7;
        names = hotkey_names;
    } else if (!strncmp(key, "menu-", 5)) {
        *page = LINK_MAP_MENU;
        name = key + 5;
        names = menu_names;
    } else return false;
    const size_t len = strlen(name);
    if (len < 3 || name[len - 2] != '-' || name[len - 1] < '1' || name[len - 1] > '0' + LINK_MAP_SLOTS) return false;
    *slot = (unsigned)(name[len - 1] - '1');
    for (unsigned r = 0; r < config_map_rows(*page); r++)
        if (strlen(names[r]) == len - 2 && !strncmp(name, names[r], len - 2)) {
            *row = r;
            return true;
        }
    return false;
}

/* `key CODE`, `pad CODE`, `pad-1 CODE`, `pad-2 CODE`, `device-N CODE`, or `none`. */
static bool map_value(const Config *cfg, const char *value, unsigned page, unsigned row, InputMapping *out)
{
    *out = (InputMapping){0};
    if (!strcmp(value, "none")) return true;
    const char *code = strchr(value, ' ');
    if (!code || !code[1]) return false;
    const size_t len = (size_t)(code++ - value);
    unsigned device;
    if (len == 3 && !strncmp(value, "key", 3)) device = MAP_KEYBOARD;
    else if (len == 3 && !strncmp(value, "pad", 3)) device = MAP_PAD_ANY;
    else if (len == 5 && !strncmp(value, "pad-", 4) && (value[4] == '1' || value[4] == '2'))
        device = MAP_PAD_1 + (unsigned)(value[4] - '1');
    else if (len > 7 && !strncmp(value, "device-", 7)) {
        const unsigned index = (unsigned)atoi(value + 7);
        if (index < 1 || index > CONFIG_MAP_DEVICES || !cfg->map_devices[index - 1].id[0]) return false;
        device = MAP_DEVICE_FIRST + index - 1;
    } else return false;
    const bool stick = page < LINK_MAP_HOTKEYS && row >= LINK_MAP_PITCH;
    int value_code;
    if (config_map_keyboard(cfg, device)) {
        value_code = (int)SDL_GetScancodeFromName(code);
        if (stick || !config_key_bindable((unsigned)value_code)) return false;
    } else {
        value_code = pad_bind_code(code);
        if (value_code <= 0 || (stick && !stick_code(value_code))) return false;
    }
    *out = (InputMapping){(uint8_t)device, (uint16_t)value_code};
    return true;
}

/* The old per-port keys stand for one device's mapping of an action: replace that mapping. */
static void legacy_map(Config *cfg, unsigned port, unsigned row, unsigned device, uint16_t remove, int code)
{
    if (device == MAP_NONE) return;
    InputMapping *slots = cfg->map[port][row];
    for (unsigned s = 0; s < LINK_MAP_SLOTS; s++) {
        const uint16_t kind = slots[s].code & PAD_BIND_AXIS ? PAD_BIND_AXIS : 1;
        if (slots[s].device == device && (kind & remove)) slots[s] = (InputMapping){0};
    }
    if (code > 0) config_map_add(slots, (InputMapping){(uint8_t)device, (uint16_t)code});
}

/* `~` at the front of a path is the user's home, as config_set already did
 * for assets. */
static void set_path(char *dst, size_t cap, const char *value)
{
    const char *home = getenv("HOME");
    if (value[0] == '~' && value[1] == '/' && home)
        snprintf(dst, cap, "%s%s", home, value + 1);
    else
        snprintf(dst, cap, "%s", value);
}

void config_local_directory(char *out, size_t size, const char *leaf)
{
#ifdef __SWITCH__
    const char *root = "sdmc:", *suffix = "/switch/ship3out/";
#elif defined(__ANDROID__)
    const char *root = SDL_GetAndroidInternalStoragePath(), *suffix = "/";
#elif defined(_WIN32)
    const char *root = getenv("LOCALAPPDATA"), *suffix = "/ship3out/";
#elif defined(__APPLE__)
    const char *root = getenv("HOME"), *suffix = "/Library/Application Support/ship3out/";
#else
    const char *root = getenv("XDG_DATA_HOME"), *suffix = "/ship3out/";
    if (!root || !*root) { root = getenv("HOME"); suffix = "/.local/share/ship3out/"; }
#endif
    if (root && *root) snprintf(out, size, "%s%s%s", root, suffix, leaf);
    else {
        const char *base = SDL_GetBasePath();
        snprintf(out, size, "%s%s", base ? base : "", leaf);
    }
}

static const char *const osd_modes[OSD_MODES] = {
    [OSD_OFF] = "off", [OSD_CURRENT] = "dev", [OSD_FPS] = "fps",
    [OSD_GRAPH] = "graph", [OSD_FULL] = "detailed",
};

bool config_resolve_assets(const char *root, char *out, size_t size)
{
    char path[sizeof ((Config *)0)->assets + sizeof "/manifest.txt"];
    const size_t length = strlen(root);
    if (!length || length >= size || length >= sizeof ((Config *)0)->assets ||
        snprintf(path, sizeof path, "%s/manifest.txt", root) >= (int)sizeof path)
        return false;
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(path, &info) || info.type != SDL_PATHTYPE_FILE) return false;
    memmove(out, root, length + 1);
    return true;
}

static bool default_source(const char *root)
{
    char path[sizeof ((Config *)0)->assets + sizeof "/disc-source"];
    SDL_PathInfo info;
    return snprintf(path, sizeof path, "%s/disc-source", root) < (int)sizeof path &&
           SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE;
}

void config_defaults(Config *cfg)
{
    config_local_directory(cfg->assets, sizeof cfg->assets, "assets");
    char candidate[sizeof cfg->assets], resolved[sizeof cfg->assets];
    if (!default_source(cfg->assets) && !config_resolve_assets(cfg->assets, resolved, sizeof resolved)) {
        const char *base = SDL_GetBasePath();
        if (default_source("assets") || config_resolve_assets("assets", resolved, sizeof resolved))
            strcpy(cfg->assets, "assets");
        else if (base && snprintf(candidate, sizeof candidate, "%sassets", base) < (int)sizeof candidate &&
                 (default_source(candidate) || config_resolve_assets(candidate, resolved, sizeof resolved)))
            strcpy(cfg->assets, candidate);
    }
    /* Stereo unless the player picks mono. A host default, not M's: M boots
     * with retail's mono so legacy playback and comparisons match E. */
    cfg->original = (LinkOriginal){.present = 1u << LINK_ORIGINAL_MONO};
    cfg->disc[0] = cfg->bios[0] = cfg->exe[0] = cfg->core[0] = '\0';
    cfg->core_option_count = 0;
    const char *home = getenv("HOME");
    if (home)
        snprintf(cfg->bios, sizeof cfg->bios, "%s/.config/goosestation/bios", home);
    cfg->video[TIMING_M] = video_preset(VIDEO_CLASSIC);
    cfg->video[TIMING_R] = video_preset(VIDEO_REMASTERED);
    for (unsigned i = 0; i < SDL_arraysize(cfg->video); i++) {
        cfg->custom[i] = cfg->video[i];
        cfg->has_custom[i] = false;
    }
    cfg->scale = SCALE_DEFAULT;
    cfg->view = (ViewList){ .machines = { MACHINE_M }, .count = 1, .cells = { { 0, true } }, .cell_count = 1 };
    cfg->fullscreen = false;
    cfg->music = true;
    cfg->skip_movies = false;
    cfg->language = 0;
    cfg->startup_updates = -1;
    cfg->last_update_check = 0;
    cfg->osd_mode = OSD_OFF;
    cfg->touch_overlay = TOUCH_OVERLAY_AUTO;
    cfg->touch_digital = false;
    cfg->turbo = false;
    cfg->recording = RECORD_ENABLED;
    cfg->pads = 1;
    memset(cfg->map_devices, 0, sizeof cfg->map_devices);
    memset(cfg->map_set, 0, sizeof cfg->map_set);
    for (unsigned page = 0; page < LINK_MAP_PAGES; page++) config_map_reset(cfg, page);
    for (unsigned p = 0; p < 2; p++) {
        cfg->analog_airbrakes[p] = false;
        cfg->trigger_feedback[p] = 0;
        cfg->legacy_pad[p] = (uint8_t)(MAP_PAD_1 + p);
    }
    cfg->gpu_adapter = -1;
    cfg->video_driver[0] = '\0';
    cfg->audio_driver[0] = '\0';
}

static const char *config_directory(void)
{
#ifdef __ANDROID__
    const char *root = SDL_GetAndroidInternalStoragePath();
    return root ? root : ".";
#else
    static char directory[1024];
#ifdef __SWITCH__
    snprintf(directory, sizeof directory, "sdmc:/switch/ship3out");
#elif defined(_WIN32)
    const char *appdata = getenv("APPDATA");
    if (appdata && *appdata) snprintf(directory, sizeof directory, "%s/ship3out", appdata);
    else return ".";
#elif defined(__APPLE__)
    const char *home = getenv("HOME");
    if (!home || !*home) return ".";
    snprintf(directory, sizeof directory, "%s/Library/Application Support/ship3out", home);
#else
    const char *xdg = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");
    if (xdg && *xdg) snprintf(directory, sizeof directory, "%s/ship3out", xdg);
    else if (home && *home) snprintf(directory, sizeof directory, "%s/.config/ship3out", home);
    else return ".";
#endif
    return directory;
#endif
}

const char *config_default_path(void)
{
    static char path[1040];
    snprintf(path, sizeof path, "%s/ship3out.cfg", config_directory());
    return path;
}

const char *config_load_path(void)
{
    const char *user = config_default_path();
    if (access(user, F_OK) == 0 || errno != ENOENT) return user;
    static char path[1040];
    const char *base = SDL_GetBasePath();
    if (base && snprintf(path, sizeof path, "%sship3out.cfg", base) < (int)sizeof path &&
        access(path, F_OK) == 0) return path;
    return user;
}
const char *machine_name(MachineKind kind)
{
    switch (kind) {
    case MACHINE_E:     return "e";
    case MACHINE_M:     return "m";
    case MACHINE_COUNT: break;
    }
    return "unknown";
}

static bool view_name(const char *text, size_t len, MachineKind *out, ViewCell *cell)
{
    while (len && isspace((unsigned char)*text)) { text++; len--; }
    while (len && isspace((unsigned char)text[len - 1])) len--;
    char name[16];
    if (!len || len >= sizeof name) return false;
    for (size_t i = 0; i < len; i++) name[i] = (char)tolower((unsigned char)text[i]);
    name[len] = 0;
    if (!strcmp(name, "m")) *out = MACHINE_M;
#ifndef __EMSCRIPTEN__
    else if (!strcmp(name, "e") || !strcmp(name, "emulator") || !strcmp(name, "goose"))
        *out = MACHINE_E;
#endif
    else if (!strcmp(name, "r")) cell->r = true;
    else if (!strcmp(name, "mr")) cell->mr = true;
    else return false;
    return true;
}

/* Comma-separated names; spaces around each are allowed.  A name appears at
 * most once: a second copy would only repeat the same run. */
static bool view_from_text(const char *value, ViewList *out)
{
    ViewList list = { 0 };
    bool has_r = false, has_mr = false;
    const char *p = value;
    for (;;) {
        const char *comma = strchr(p, ',');
        size_t len = comma ? (size_t)(comma - p) : strlen(p);
        if (list.cell_count == VIEW_CELLS_MAX) return false;
        ViewCell *cell = &list.cells[list.cell_count++];
        MachineKind kind = MACHINE_M;
        if (!view_name(p, len, &kind, cell)) return false;
        if (cell->r || cell->mr) {
            if ((cell->r && has_r) || (cell->mr && has_mr)) return false;
            has_r |= cell->r;
            has_mr |= cell->mr;
        } else {
            for (unsigned i = 0; i < list.count; i++)
                if (list.machines[i] == kind) return false;
            if (list.count == VIEW_MACHINES_MAX) return false;
            cell->machine = list.count;
            list.machines[list.count++] = kind;
        }
        if (!comma) break;
        p = comma + 1;
    }
#ifndef SHIP_PROCESSES
    if (has_r && has_mr) return false;
#endif
    /* Only M can be parked at the start line. For MR comparisons, keep
     * E as the clock reference regardless of where its pane is drawn. */
    if (has_mr && list.count == 2 && list.machines[0] == MACHINE_M) {
        list.machines[0] = MACHINE_E;
        list.machines[1] = MACHINE_M;
        for (unsigned c = 0; c < list.cell_count; c++)
            list.cells[c].machine = 1 - list.cells[c].machine;
    }
    if (has_r || has_mr) {
        unsigned m = 0;
        while (m < list.count && list.machines[m] != MACHINE_M) m++;
        if (m == list.count) list.machines[list.count++] = MACHINE_M;
        for (unsigned c = 0; c < list.cell_count; c++)
            if (list.cells[c].r || list.cells[c].mr) list.cells[c].machine = m;
    }
    *out = list;
    return list.count != 0;
}

static bool parse_bool(const char *word, bool *out)
{
    static const char *const yes[] = { "on", "yes", "true", "1" };
    static const char *const no[] = { "off", "no", "false", "0" };
    for (size_t i = 0; i < 4; i++) {
        if (!strcmp(word, yes[i])) { *out = true; return true; }
        if (!strcmp(word, no[i])) { *out = false; return true; }
    }
    return false;
}

/* The game's own options (LinkOriginal): a word or number per value field,
 * shown as the game's menus show them, then names and button rows. */
typedef struct { const char *word; uint8_t value; } OriginalWord;
static const OriginalWord off_on_words[] = {{"off", 0}, {"on", 1}, {"no", 0}, {"yes", 1},
                                            {"false", 0}, {"true", 1}, {"0", 0}, {"1", 1}, {NULL, 0}};
static const OriginalWord sound_words[] = {{"stereo", 0}, {"mono", 1}, {NULL, 0}};
static const OriginalWord view_words[] = {{"internal", 0}, {"external", 1}, {"cockpit", 2}, {NULL, 0}};
static const OriginalWord opponent_words[] = {{"off", 1}, {"4", 4}, {"8", 8}, {"12", 12}, {NULL, 0}};
static const OriginalWord split_words[] = {{"horizontal", 0}, {"vertical", 1}, {NULL, 0}};
static const OriginalWord race_aspect_words[] = {{"4:3", 0}, {"16:9", 1}, {NULL, 0}};
/* Numbers are `raw - offset` in min..max raw; min > max takes words only. */
static const struct { const char *key; const OriginalWord *words; uint8_t min, max, offset; } original_keys[] = {
    [LINK_ORIGINAL_MUSIC_VOLUME] = {"music-volume", NULL, 0, 100, 0},
    [LINK_ORIGINAL_SFX_VOLUME] = {"sfx-volume", NULL, 0, 100, 0},
    [LINK_ORIGINAL_MONO] = {"sound", sound_words, 1, 0, 0},
    [LINK_ORIGINAL_MUSIC_TRACK] = {"music-track", NULL, 0, 0, 0},
    [LINK_ORIGINAL_VIEW] = {"game-view", view_words, 1, 0, 0},
    [LINK_ORIGINAL_OPPONENTS] = {"opponents", opponent_words, 1, 0, 0},
    [LINK_ORIGINAL_WEAPONS] = {"weapons", off_on_words, 1, 0, 0},
    [LINK_ORIGINAL_CHECKPOINTS] = {"checkpoints", off_on_words, 1, 0, 0},
    [LINK_ORIGINAL_FLIP_TRACKS] = {"flip-tracks", off_on_words, 1, 0, 0},
    [LINK_ORIGINAL_SPLIT_VERTICAL] = {"split-screen", split_words, 1, 0, 0},
    [LINK_ORIGINAL_WIDESCREEN] = {"race-aspect", race_aspect_words, 1, 0, 0},
    [LINK_ORIGINAL_OFFSET_X] = {"screen-x", NULL, 0, 32, 16},
    [LINK_ORIGINAL_OFFSET_Y] = {"screen-y", NULL, 2, 34, 18},
};
_Static_assert(sizeof original_keys / sizeof *original_keys == LINK_ORIGINAL_VALUES, "a key per value field");

/* The field `key` names with its value set from `text`, or -1. */
static int original_set(LinkOriginal *o, const char *key, const char *value)
{
    for (unsigned field = 0; field < LINK_ORIGINAL_VALUES; field++) {
        if (strcmp(key, original_keys[field].key)) continue;
        if (field == LINK_ORIGINAL_MUSIC_TRACK) {
            uint32_t track = 1;
            if (strcmp(value, "shuffle")) {
                char *end;
                errno = 0;
                const unsigned long n = strtoul(value, &end, 10);
                if (*value < '0' || *value > '9' || *end || errno || n < 2 || n > UINT32_MAX) return -1;
                track = (uint32_t)n;
            }
            link_original_set_music_track(o, track);
            return (int)field;
        }
        for (const OriginalWord *w = original_keys[field].words; w && w->word; w++)
            if (!strcmp(value, w->word)) { o->value[field] = w->value; return (int)field; }
        char *end;
        errno = 0;
        const long n = strtol(value, &end, 10) + original_keys[field].offset;
        if (end == value || *end || errno || n < original_keys[field].min || n > original_keys[field].max) return -1;
        o->value[field] = (uint8_t)n;
        return (int)field;
    }
    if (!strcmp(key, "player-1-name") || !strcmp(key, "player-2-name")) {
        const size_t len = strlen(value);
        if (len > 8) return -1;
        for (size_t i = 0; i < len; i++)
            if (value[i] < ' ' || value[i] > '~' || value[i] == '"') return -1;
        char *name = o->names[key[7] - '1'];
        memset(name, 0, sizeof o->names[0]);
        memcpy(name, value, len);
        return LINK_ORIGINAL_NAME + key[7] - '1';
    }
    return -1;
}

/* The key and value config_save writes for `field`; false when not present. */
static bool original_get(const LinkOriginal *o, unsigned field, char key[32], char value[16])
{
    if (!(o->present & (1u << field))) return false;
    if (field < LINK_ORIGINAL_VALUES) {
        snprintf(key, 32, "%s", original_keys[field].key);
        if (field == LINK_ORIGINAL_MUSIC_TRACK) {
            const uint32_t track = link_original_music_track(o);
            if (track == 1) snprintf(value, 16, "shuffle");
            else snprintf(value, 16, "%u", (unsigned)track);
            return true;
        }
        const uint8_t raw = o->value[field];
        for (const OriginalWord *w = original_keys[field].words; w && w->word; w++)
            if (w->value == raw) { snprintf(value, 16, "%s", w->word); return true; }
        snprintf(value, 16, "%d", raw - original_keys[field].offset);
        return true;
    }
    if (field < LINK_ORIGINAL_BUTTON) {
        const unsigned player = field - LINK_ORIGINAL_NAME;
        snprintf(key, 32, "player-%u-name", player + 1);
        snprintf(value, 16, "\"%.8s\"", o->names[player]);
        return true;
    }
    return false; /* the game's button options are not ship3out settings */
}

/* Core options are not ship3out settings: they keep the core's key and value
 * verbatim, and main exports them for E to read when the core asks. */
static bool core_option_set(Config *cfg, const char *key, const char *value)
{
    static const char prefix[] = "goosestation_";
    if (strncmp(key, prefix, sizeof prefix - 1)) return false;
    for (const char *p = key + sizeof prefix - 1; *p; p++)
        if (!isalnum((unsigned char)*p) && *p != '_') return false;
    size_t key_len = strlen(key), value_len = strlen(value);
    if (key_len == sizeof prefix - 1 || key_len >= sizeof cfg->core_options[0].key
        || !value_len || value_len >= sizeof cfg->core_options[0].value) return false;
    for (unsigned i = 0; i < cfg->core_option_count; i++) {
        if (strcmp(cfg->core_options[i].key, key)) continue;
        memcpy(cfg->core_options[i].value, value, value_len + 1);
        return true;
    }
    if (cfg->core_option_count == CONFIG_CORE_OPTIONS_MAX) return false;
    ConfigCoreOption *o = &cfg->core_options[cfg->core_option_count++];
    memcpy(o->key, key, key_len + 1);
    memcpy(o->value, value, value_len + 1);
    return true;
}

static bool set_video(VideoProfile *profile, unsigned renderer, const char *key, const char *value)
{
    if (!strcmp(key, "color")) {
        if (!strcmp(value, "auto")) profile->color = renderer == TIMING_M ? COLOUR_DITHER : COLOUR_TRUE;
        else if (!strcmp(value, "16bit") || !strcmp(value, "off")) profile->color = COLOUR_TRUNCATE;
        else if (!strcmp(value, "16bit-dithered") || !strcmp(value, "on")) profile->color = COLOUR_DITHER;
        else if (!strcmp(value, "32bit") || !strcmp(value, "truecolour") || !strcmp(value, "truecolor"))
            profile->color = COLOUR_TRUE;
        else return false;
        return true;
    }
    if (!strcmp(key, "aspect")) {
        if (!strcmp(value, "4:3")) profile->aspect = ASPECT_4_3;
        else if (!strcmp(value, "16:9")) profile->aspect = ASPECT_16_9;
        else if (!strcmp(value, "auto") || !strcmp(value, "off")) profile->aspect = ASPECT_OFF;
        else return false;
        return true;
    }
    if (!strcmp(key, "input-lag")) {
        if (!strcmp(value, "original")) profile->input_lag_original = true;
        else if (!strcmp(value, "reduced")) profile->input_lag_original = false;
        else return false;
        return true;
    }
    if (!strcmp(key, "fps")) {
        for (unsigned i = 0; i < R_FPS_COUNT; i++) {
            if (strcmp(value, r_fps_names[i])) continue;
            profile->fps = (RFpsMode)i;
            return true;
        }
        return false;
    }
    if (!strcmp(key, "vsync")) {
        bool enabled;
        if (!parse_bool(value, &enabled)) return false;
        profile->vsync = R_VSYNC_REQUIRED || enabled;
        return true;
    }
    if (!strcmp(key, "sim-steps")) {
        char *end;
        const long steps = strtol(value, &end, 10);
        if (end == value || *end || steps < 0 || steps > LINK_RACE_MAX_STEPS) return false;
        profile->steps = (unsigned)steps;
        return true;
    }
    if (renderer != TIMING_R) return false;
    if (!strcmp(key, "draw-distance")) {
        if (!strcmp(value, "full") || !strcmp(value, "all")) profile->draw_distance = SCENE_DRAW_ALL;
        else if (!strcmp(value, "original")) profile->draw_distance = SCENE_DRAW_ORIGINAL;
        else return false;
        return true;
    }
    if (!strcmp(key, "resolution") || !strcmp(key, "box")) {
        const bool box = !strcmp(key, "box");
        unsigned *scale = box ? &profile->box : &profile->resolution;
        if (!strcmp(value, box ? "off" : "auto")) { *scale = 0; return true; }
        char *end;
        long n = strtol(value, &end, 10);
        if (*end == 'x') end++;
        if (end == value || *end || n < 1 || n > R_SCALE_MAX) return false;
        *scale = (unsigned)n;
        return true;
    }
    return false;
}

bool config_set(Config *cfg, const char *key, const char *value)
{
    if (!strcmp(key, "assets")) {
        set_path(cfg->assets, sizeof cfg->assets, value);
        return *value != '\0';
    }
    if (!strcmp(key, "disc")) {
        set_path(cfg->disc, sizeof cfg->disc, value);
        return *value != '\0';
    }
    if (!strcmp(key, "bios")) {
        set_path(cfg->bios, sizeof cfg->bios, value);
        return *value != '\0';
    }
    if (!strcmp(key, "exe")) {
        set_path(cfg->exe, sizeof cfg->exe, value);
        return *value != '\0';
    }
    if (!strcmp(key, "core") || !strcmp(key, "emulator-core")) {
        set_path(cfg->core, sizeof cfg->core, value);
        return *value != '\0';
    }
    if ((key[0] == 'm' || key[0] == 'r') && key[1] == '-') {
        const unsigned renderer = key[0] == 'm' ? TIMING_M : TIMING_R;
        key += 2;
        if (strncmp(key, "custom-", 7)) return set_video(&cfg->video[renderer], renderer, key, value);
        if (!set_video(&cfg->custom[renderer], renderer, key + 7, value)) return false;
        cfg->has_custom[renderer] = true;
        return true;
    }
    if (!strcmp(key, "colour") || !strcmp(key, "dither")) key = "color";
    if (!strcmp(key, "color") || !strcmp(key, "aspect") || !strcmp(key, "input-lag"))
        return set_video(&cfg->video[TIMING_M], TIMING_M, key, value) &&
               set_video(&cfg->video[TIMING_R], TIMING_R, key, value);
    if (!strcmp(key, "scale")) {
        if (!strcmp(value, "free")) { cfg->scale = SCALE_DEFAULT; return true; }
        char *end;
        long n = strtol(value, &end, 10);
        if (*end == 'x') end++;
        if (end == value || *end || n < 1 || n > SCALE_MAX) return false;
        cfg->scale = (int)n;
        return true;
    }
    if (!strcmp(key, "view")) {
        ViewList view;
        if (!view_from_text(value, &view)) return false;
        cfg->view = view;
        return true;
    }
    if (!strcmp(key, "presentation")) {
        const bool remastered = !strcmp(value, "remastered");
        if (!remastered && strcmp(value, "original")) return false;
        if (cfg->view.cell_count == 1 && cfg->view.machines[0] == MACHINE_M)
            cfg->view.cells[0] = (ViewCell){.r = remastered};
        return true;
    }
    if (!strcmp(key, "fullscreen")) return parse_bool(value, &cfg->fullscreen);
    if (!strcmp(key, "music")) return parse_bool(value, &cfg->music);
    if (!strcmp(key, "skip-movies")) return parse_bool(value, &cfg->skip_movies);
    if (!strcmp(key, "startup-updates")) {
        if (!strcmp(value, "ask")) cfg->startup_updates = -1;
        else {
            bool on;
            if (!parse_bool(value, &on)) return false;
            cfg->startup_updates = on;
        }
        return true;
    }
    if (!strcmp(key, "last-update-check")) {
        char *end;
        errno = 0;
        long long timestamp = strtoll(value, &end, 10);
        if (errno || end == value || *end || timestamp < 0) return false;
        cfg->last_update_check = timestamp;
        return true;
    }
    if (!strcmp(key, "language")) {
        if (!strcmp(value, "ask")) cfg->language = 0;
        else if (value[0] >= '1' && value[0] <= '5' && !value[1]) cfg->language = (unsigned)(value[0] - '0');
        else return false;
        return true;
    }
    const bool port_key = !strncmp(key, "port-", 5) && (key[5] == '1' || key[5] == '2') && key[6] == '-';
    const unsigned port = port_key ? (unsigned)(key[5] - '1') : 0;
    const char *field = port_key ? key + 7 : key;
    const unsigned end_port = port_key ? port + 1 : 2;
    if (!strcmp(field, "analog-airbrakes")) {
        bool enabled;
        if (!parse_bool(value, &enabled)) return false;
        for (unsigned p = port; p < end_port; p++) cfg->analog_airbrakes[p] = enabled;
        return true;
    }
    if ((port_key && !strcmp(field, "trigger-feedback")) || !strcmp(key, "adaptive-airbrakes")) {
        unsigned mode;
        if (!strcmp(value, "off")) mode = 0;
        else if (!strcmp(value, "light")) mode = 1;
        else if (!strcmp(value, "strong")) mode = 2;
        else return false;
        for (unsigned p = port; p < end_port; p++) cfg->trigger_feedback[p] = mode;
        return true;
    }
    if (!strcmp(key, "overlay")) {
        for (unsigned mode = 0; mode < OSD_MODES; ++mode) {
            if (!strcmp(value, osd_modes[mode])) {
                cfg->osd_mode = (OsdMode)mode;
                return true;
            }
        }
        bool enabled;
        if (!parse_bool(value, &enabled)) return false;
        cfg->osd_mode = enabled ? OSD_FPS : OSD_OFF;
        return true;
    }
    /* Retired with Classic in Background; the next save drops it. */
    if (!strcmp(key, "classic-background")) return true;
    if (!strcmp(key, "touch-overlay")) {
        if (!strcmp(value, "auto")) cfg->touch_overlay = TOUCH_OVERLAY_AUTO;
        else if (!strcmp(value, "on")) cfg->touch_overlay = TOUCH_OVERLAY_ON;
        else if (!strcmp(value, "off")) cfg->touch_overlay = TOUCH_OVERLAY_OFF;
        else return false;
        return true;
    }
    if (!strcmp(key, "touch-steering")) {
        if (!strcmp(value, "analog")) cfg->touch_digital = false;
        else if (!strcmp(value, "digital")) cfg->touch_digital = true;
        else return false;
        return true;
    }
    if (!strcmp(key, "turbo")) return parse_bool(value, &cfg->turbo);
    if (!strcmp(key, "auto-record")) {
        bool on;
        if (!parse_bool(value, &on)) return false;
        cfg->recording = on ? RECORD_AUTOSAVED : RECORD_ENABLED;
        return true;
    }
    if (!strcmp(key, "recording")) {
        if (!strcmp(value, "enabled")) cfg->recording = RECORD_ENABLED;
        else if (!strcmp(value, "autosaved")) cfg->recording = RECORD_AUTOSAVED;
        else if (!strcmp(value, "off")) cfg->recording = RECORD_OFF;
        else return false;
        return true;
    }
    if (!strcmp(key, "pads")) {
        if (strcmp(value, "1") && strcmp(value, "2")) return false;
        cfg->pads = (unsigned)(value[0] - '0');
        return true;
    }
    unsigned map_page, map_row, map_slot;
    if (map_key(key, &map_page, &map_row, &map_slot)) {
        InputMapping mapping;
        if (!map_value(cfg, value, map_page, map_row, &mapping)) return false;
        InputMapping *slots = cfg->map[map_page][map_row];
        if (!cfg->map_set[map_page][map_row]) {
            memset(slots, 0, sizeof cfg->map[map_page][map_row]);
            cfg->map_set[map_page][map_row] = 1;
        }
        slots[map_slot] = mapping;
        return true;
    }
    if (!strncmp(key, "device-", 7)) {
        const unsigned index = (unsigned)atoi(key + 7);
        const char *label = strchr(value, ' ');
        if (index < 1 || index > CONFIG_MAP_DEVICES || !label || !label[1]) return false;
        const size_t len = (size_t)(label++ - value);
        MapDevice device = {.keyboard = len == 8 && !strncmp(value, "keyboard", 8)};
        if (device.keyboard) {
            if (strlen(label) >= sizeof device.id) return false;
            strcpy(device.id, label);
        } else {
            if (len >= sizeof device.id) return false;
            memcpy(device.id, value, len);
            if (!controller_identity(device.id)) return false;
        }
        /* A long keyboard name keeps only the start of its label. */
        memcpy(device.label, label, SDL_min(strlen(label), sizeof device.label - 1));
        cfg->map_devices[index - 1] = device;
        return true;
    }
    if (port_key) {
        /* Older files: a gamepad choice and one keyboard, pad and axis binding per action. */
        if (!strcmp(field, "controller")) {
            const unsigned old = cfg->legacy_pad[port];
            unsigned device = MAP_PAD_1 + port;
            if (!strcmp(value, "none")) device = MAP_NONE;
            else if (strcmp(value, "auto")) {
                if (!controller_identity(value)) return false;
                device = config_map_device(cfg, false, value, "CONTROLLER");
                if (device == MAP_NONE) return false;
            }
            for (unsigned r = 0; r < LINK_MAP_PLAYER_ACTIONS && old != MAP_NONE; r++) {
                for (unsigned s = 0; s < LINK_MAP_SLOTS; s++)
                    if (cfg->map[port][r][s].device == old) cfg->map[port][r][s].device = (uint8_t)device;
                map_compact(cfg->map[port][r]);
            }
            cfg->legacy_pad[port] = (uint8_t)device;
            return true;
        }
        if (!strcmp(field, "input"))
            return !strcmp(value, "keyboard") || !strcmp(value, "auto") || !strcmp(value, "controller");
        const unsigned pad_device = cfg->legacy_pad[port];
        const bool steer = !strcmp(field, "steering-axis");
        if (steer || !strcmp(field, "pitch-axis")) {
            const int code = pad_bind_code(value);
            if (code < 0 || (code && !stick_code(code & ~PAD_BIND_NEGATIVE))) return false;
            legacy_map(cfg, port, steer ? LINK_MAP_STEER : LINK_MAP_PITCH, pad_device, PAD_BIND_AXIS | 1,
                       code & ~PAD_BIND_NEGATIVE);
            return true;
        }
        const bool legacy = !strncmp(field, "pad-", 4);
        const bool axis = !strncmp(field, "axis-", 5), digital = !strncmp(field, "button-", 7);
        const bool pad = legacy || axis || digital;
        if (pad || !strncmp(field, "key-", 4)) {
            const int code = pad ? pad_bind_code(value) :
                !strcmp(value, "none") ? 0 : (int)SDL_GetScancodeFromName(value);
            if (code < 0 || (!pad && (code ? !config_key_bindable((unsigned)code) : strcmp(value, "none"))))
                return false;
            for (unsigned a = 0; a < RACE_ACTIONS; a++) {
                if (strcmp(field + (axis ? 5 : digital ? 7 : 4), action_names[a])) continue;
                if (code && ((axis && !(code & PAD_BIND_AXIS)) || (digital && (code & PAD_BIND_AXIS)))) return false;
                if (!pad) legacy_map(cfg, port, a, MAP_KEYBOARD, 1, code);
                else if (a < RACE_PAUSE && (axis || (code & PAD_BIND_AXIS))) {
                    if (code && !stick_code(code & ~PAD_BIND_NEGATIVE)) return false;
                    legacy_map(cfg, port, a < RACE_LEFT ? LINK_MAP_PITCH : LINK_MAP_STEER, pad_device,
                               PAD_BIND_AXIS | 1, code & ~PAD_BIND_NEGATIVE);
                } else {
                    /* An empty axis or button key clears only its own kind. */
                    const uint16_t remove = code || legacy ? PAD_BIND_AXIS | 1 : axis ? PAD_BIND_AXIS : 1;
                    legacy_map(cfg, port, a, pad_device, remove, code);
                }
                return true;
            }
            return false;
        }
    }
    if (!strcmp(key, "gpu-adapter")) {
        char *end;
        errno = 0;
        const long index = strtol(value, &end, 10);
        if (end == value || *end || errno || index < 0 || index > 4096) return false;
        cfg->gpu_adapter = (int)index;
        return true;
    }
    if (!strcmp(key, "video-driver") || !strcmp(key, "audio-driver")) {
        bool video = !strcmp(key, "video-driver");
        char *dst = video ? cfg->video_driver : cfg->audio_driver;
        size_t cap = video ? sizeof cfg->video_driver : sizeof cfg->audio_driver;
        size_t len = strlen(value);
        if (!len || len >= cap) return false;
        memcpy(dst, value, len + 1);
        return true;
    }
    if (!strncmp(key, "goosestation_", 13)) return core_option_set(cfg, key, value);
    LinkOriginal original = cfg->original;
    const int original_field = original_set(&original, key, value);
    if (original_field < 0) return false;
    original.present |= 1u << original_field;
    cfg->original = original;
    return true;
}

static char *trim(char *s)
{
    while (isspace((unsigned char)*s)) s++;
    char *end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1])) *--end = '\0';
    return s;
}

bool config_load(Config *cfg, const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        if (errno == ENOENT) return true;
        fprintf(stderr, "%s: %s\n", path, strerror(errno));
        return false;
    }
    char line[1200];
    for (int lineno = 1; fgets(line, sizeof line, f); lineno++) {
        bool quoted = false;
        for (char *p = line; *p; p++) {
            if (*p == '"') quoted = !quoted;
            else if (*p == '#' && !quoted) { *p = '\0'; break; }
        }
        char *key = trim(line);
        if (!*key) continue;
        char *eq = strchr(key, '=');
        if (!eq) {
            fprintf(stderr, "%s:%d: expected key = value\n", path, lineno);
            continue;
        }
        *eq = '\0';
        key = trim(key);
        char *value = trim(eq + 1);
        size_t len = strlen(value);
        if (len >= 2 && value[0] == '"' && value[len - 1] == '"') {
            value[len - 1] = '\0';
            value++;
        }
        if (!config_set(cfg, key, value))
            fprintf(stderr, "%s:%d: ignoring %s = \"%s\"\n", path, lineno, key, value);
    }
    fclose(f);
    return true;
}

typedef struct {
    const char *key;
    const char *value;
} SavedSetting;

static bool saved_key(const char *line, const SavedSetting *settings, size_t count)
{
    const char *key = line + strspn(line, " \t\v\f\r");
    const size_t len = strcspn(key, " \t\v\f\r\n=#");
    const char *end = key + len;
    if (!len || end[strspn(end, " \t\v\f\r")] != '=') return false;
    if (len > 2 && (key[0] == 'm' || key[0] == 'r') && key[1] == '-') {
        const size_t prefix = len > 9 && !strncmp(key + 2, "custom-", 7) ? 9 : 2;
        static const char *const fields[] = {
            "color", "aspect", "input-lag", "fps", "vsync", "sim-steps", "draw-distance", "resolution", "box",
        };
        for (size_t i = 0; i < SDL_arraysize(fields); i++)
            if (strlen(fields[i]) == len - prefix && !strncmp(key + prefix, fields[i], len - prefix)) return true;
    }
    if (len == 5 && !strncmp(key, "color", len)) return true;
    if (len == 6 && (!strncmp(key, "colour", len) || !strncmp(key, "dither", len) || !strncmp(key, "aspect", len))) return true;
    if (len == 9 && !strncmp(key, "input-lag", len)) return true;
    if (len == sizeof "auto-record" - 1 && !strncmp(key, "auto-record", len)) return true;
    /* Written only when set, so an unset adapter removes an older selection. */
    if (len == 11 && !strncmp(key, "gpu-adapter", len)) return true;
    /* Global brake settings are read for migration only; classic-background is retired. */
    if ((len == sizeof "analog-airbrakes" - 1 && !strncmp(key, "analog-airbrakes", len)) ||
        (len == sizeof "adaptive-airbrakes" - 1 && !strncmp(key, "adaptive-airbrakes", len)) ||
        (len == sizeof "classic-background" - 1 && !strncmp(key, "classic-background", len))) return true;
    for (size_t i = 0; i < count; i++)
        if (!strncmp(key, settings[i].key, len) && settings[i].key[len] == '\0') return true;
    if ((len > 7 && !strncmp(key, "device-", 7)) || (len > 7 && !strncmp(key, "hotkey-", 7)) ||
        (len > 5 && !strncmp(key, "menu-", 5))) return true;
    if (len > 7 && (!strncmp(key, "port-1-", 7) || !strncmp(key, "port-2-", 7))) {
        const char *field = key + 7;
        const size_t n = len - 7;
        if ((n == 5 && !strncmp(field, "input", n)) || (n == 10 && !strncmp(field, "controller", n)) ||
            (n > 4 && !strncmp(field, "map-", 4))) return true;
        if (n > 4 && (!strncmp(field, "key-", 4) || !strncmp(field, "pad-", 4))) return true;
        if ((n > 5 && !strncmp(field, "axis-", 5)) || (n > 7 && !strncmp(field, "button-", 7)) ||
            (n == 13 && !strncmp(field, "steering-axis", 13)) ||
            (n == 10 && !strncmp(field, "pitch-axis", 10))) return true;
        for (unsigned a = 0; a < RACE_ACTIONS; a++)
            if (strlen(action_names[a]) == n && !strncmp(field, action_names[a], n)) return true;
    }
    return false;
}

/* One line with its newline, however long; -1 at the end. Windows has no getline. */
static ssize_t read_line(char **line, size_t *capacity, FILE *in)
{
    size_t length = 0;
    for (;;) {
        if (*capacity - length < 2) {
            const size_t grown = *capacity ? *capacity * 2 : 256;
            char *bigger = realloc(*line, grown);
            if (!bigger) return -1;
            *line = bigger;
            *capacity = grown;
        }
        if (!fgets(*line + length, (int)(*capacity - length), in)) return length ? (ssize_t)length : -1;
        length += strlen(*line + length);
        if ((*line)[length - 1] == '\n') return (ssize_t)length;
    }
}

/* Keep hand-written boot/core options and standalone comments verbatim. */
static bool copy_config(FILE *out, const char *path, const SavedSetting *settings, size_t count)
{
    FILE *in = fopen(path, "r");
    if (!in) return errno == ENOENT;
    char *line = NULL;
    size_t capacity = 0;
    ssize_t length;
    bool ok = true, newline = true;
    while ((length = read_line(&line, &capacity, in)) >= 0) {
        if (saved_key(line, settings, count)) continue;
        if (fwrite(line, 1, (size_t)length, out) != (size_t)length) { ok = false; break; }
        newline = line[length - 1] == '\n';
    }
    if (ferror(in)) ok = false;
    if (ok && !newline) ok = fputc('\n', out) != EOF;
    free(line);
    fclose(in);
    return ok;
}

static bool write_video(FILE *f, const char *prefix, const VideoProfile *p)
{
    static const char *const colors[] = {
        [COLOUR_TRUNCATE] = "16bit", [COLOUR_DITHER] = "16bit-dithered", [COLOUR_TRUE] = "32bit"
    };
    const char *aspect = p->aspect == ASPECT_4_3 ? "4:3" : p->aspect == ASPECT_16_9 ? "16:9" : "auto";
    if (fprintf(f, "%scolor = %s\n%saspect = %s\n%sfps = %s\n%ssim-steps = %u\n%svsync = %s\n%sinput-lag = %s\n",
                prefix, colors[p->color], prefix, aspect, prefix, r_fps_names[p->fps], prefix, p->steps,
                prefix, p->vsync ? "on" : "off", prefix, p->input_lag_original ? "original" : "reduced") < 0)
        return false;
    if (*prefix != 'r') return true;
    char resolution[16] = "auto", box[16] = "off";
    if (p->resolution) snprintf(resolution, sizeof resolution, "%ux", p->resolution);
    if (p->box) snprintf(box, sizeof box, "%ux", p->box);
    const char *distance = p->draw_distance == SCENE_DRAW_ORIGINAL ? "original" : "full";
    return fprintf(f, "%sdraw-distance = %s\n%sresolution = %s\n%sbox = %s\n",
                   prefix, distance, prefix, resolution, prefix, box) >= 0;
}

static bool write_config(const Config *cfg, const SavedSetting *settings, size_t count)
{
    const char *directory = config_directory();
    if (!SDL_CreateDirectory(directory)) {
        fprintf(stderr, "%s: %s\n", directory, SDL_GetError());
        return false;
    }
    const char *path = config_default_path();
    char tmp[1056];
    snprintf(tmp, sizeof tmp, "%s.XXXXXX", path);
    int fd = mkstemp(tmp);
    if (fd < 0) {
        fprintf(stderr, "%s: %s\n", path, strerror(errno));
        return false;
    }
    FILE *f = fdopen(fd, "w");
    if (!f) {
        fprintf(stderr, "%s: %s\n", path, strerror(errno));
        close(fd);
        unlink(tmp);
        return false;
    }
    bool ok = copy_config(f, config_load_path(), settings, count);
    for (size_t i = 0; i < count && ok; i++)
        ok = fprintf(f, "%s = %s\n", settings[i].key, settings[i].value) >= 0;
    for (unsigned i = 0; i < SDL_arraysize(cfg->video) && ok; i++) {
        ok = write_video(f, i == TIMING_M ? "m-" : "r-", &cfg->video[i]);
        if (ok && cfg->has_custom[i])
            ok = write_video(f, i == TIMING_M ? "m-custom-" : "r-custom-", &cfg->custom[i]);
    }
    for (unsigned i = 0; i < CONFIG_MAP_DEVICES && ok; i++) {
        const MapDevice *d = &cfg->map_devices[i];
        if (!d->id[0] || !device_used(cfg, MAP_DEVICE_FIRST + i)) continue;
        ok = fprintf(f, "device-%u = \"%s %s\"\n", i + 1, d->keyboard ? "keyboard" : d->id,
                     d->keyboard ? d->id : d->label) >= 0;
    }
    for (unsigned page = 0; page < LINK_MAP_PAGES && ok; page++) {
        for (unsigned row = 0; row < config_map_rows(page) && ok; row++) {
            char key[48];
            if (page < LINK_MAP_HOTKEYS) snprintf(key, sizeof key, "port-%u-map-%s", page + 1, action_names[row]);
            else snprintf(key, sizeof key, "%s-%s", page == LINK_MAP_HOTKEYS ? "hotkey" : "menu",
                          page == LINK_MAP_HOTKEYS ? hotkey_names[row] : menu_names[row]);
            const InputMapping *slots = cfg->map[page][row];
            unsigned written = 0;
            for (unsigned s = 0; s < LINK_MAP_SLOTS && ok; s++) {
                const InputMapping m = slots[s];
                if (!m.device) continue;
                char device[16];
                if (m.device == MAP_KEYBOARD) strcpy(device, "key");
                else if (m.device == MAP_PAD_ANY) strcpy(device, "pad");
                else if (m.device < MAP_DEVICE_FIRST) snprintf(device, sizeof device, "pad-%u", m.device - MAP_PAD_1 + 1);
                else snprintf(device, sizeof device, "device-%u", m.device - MAP_DEVICE_FIRST + 1);
                bool negative;
                const bool keyboard = config_map_keyboard(cfg, m.device);
                const char *code = keyboard ? SDL_GetScancodeName((SDL_Scancode)m.code) : config_pad_name(m.code, &negative);
                const char *sign = keyboard || !(m.code & PAD_BIND_AXIS) ||
                    (page < LINK_MAP_HOTKEYS && row >= LINK_MAP_PITCH) ? "" : negative ? "-" : "+";
                ok = fprintf(f, "%s-%u = \"%s %s%s\"\n", key, ++written, device, code, sign) >= 0;
            }
            if (!written && ok) ok = fprintf(f, "%s-1 = none\n", key) >= 0;
        }
    }
    if (fclose(f) != 0) ok = false;
    if (ok && ship_file_replace(tmp, path)) return true;
    fprintf(stderr, "%s: %s\n", path, strerror(errno));
    unlink(tmp);
    return false;
}

bool config_save(const Config *cfg)
{
    char scale[16], language[16] = "ask", adapter[16];
    snprintf(scale, sizeof scale, "%d", cfg->scale);
    if (cfg->language) snprintf(language, sizeof language, "%u", cfg->language);
    const char *const off_on[] = {"off", "on"};
    char last_check[24];
    snprintf(last_check, sizeof last_check, "%lld", (long long)cfg->last_update_check);
    const char *const feedback[] = {"off", "light", "strong"};
    const char *const touch_policies[] = {"auto", "on", "off"};
    const SavedSetting base_settings[] = {
        {"presentation", cfg->view.cells[0].r ? "remastered" : "original"},
        {"fullscreen", off_on[cfg->fullscreen]}, {"scale", scale},
        {"music", off_on[cfg->music]}, {"skip-movies", off_on[cfg->skip_movies]},
        {"overlay", osd_modes[cfg->osd_mode]},
        {"touch-overlay", touch_policies[cfg->touch_overlay]}, {"touch-steering", cfg->touch_digital ? "digital" : "analog"},
        {"recording", cfg->recording == RECORD_ENABLED ? "enabled" :
                      cfg->recording == RECORD_AUTOSAVED ? "autosaved" : "off"}, {"language", language},
        {"startup-updates", cfg->startup_updates < 0 ? "ask" : off_on[cfg->startup_updates]},
        {"last-update-check", last_check},
        {"port-1-analog-airbrakes", off_on[cfg->analog_airbrakes[0]]},
        {"port-2-analog-airbrakes", off_on[cfg->analog_airbrakes[1]]},
        {"port-1-trigger-feedback", feedback[cfg->trigger_feedback[0]]},
        {"port-2-trigger-feedback", feedback[cfg->trigger_feedback[1]]},
    };
    SavedSetting settings[SDL_arraysize(base_settings) + 1 + LINK_ORIGINAL_FIELDS];
    memcpy(settings, base_settings, sizeof base_settings);
    size_t count = SDL_arraysize(base_settings);
    if (cfg->gpu_adapter >= 0) {
        snprintf(adapter, sizeof adapter, "%d", cfg->gpu_adapter);
        settings[count++] = (SavedSetting){"gpu-adapter", adapter};
    }
    char original_keys_text[LINK_ORIGINAL_FIELDS][32], original_values[LINK_ORIGINAL_FIELDS][16];
    for (unsigned field = 0; field < LINK_ORIGINAL_FIELDS; field++)
        if (original_get(&cfg->original, field, original_keys_text[field], original_values[field]))
            settings[count++] = (SavedSetting){original_keys_text[field], original_values[field]};
    return write_config(cfg, settings, count);
}

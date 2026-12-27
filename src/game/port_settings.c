#include "game_main.h"
#include "language_catalog.h"
#include "settings_game.h"
#include "sound_init.h"
#include "wipe/config.h"
#include "wipe/pad.h"
#include "wipe/scene.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "record_name.h"
#include "game_state.h"

/* 801006e4's carousel: End, space, letters/digits, Erase. */
extern const char challenge_alphabet_e[40];
enum { NAME_ERASE = 37 };

enum {
    WINDOW, SCALE, ASPECT, MUSIC, DITHER, RESOLUTION, BOX, DISTANCE, FPS, VSYNC, ADAPTER, SIM_RATE, INPUT_LAG,
    OVERLAY, TURBO, AUTO_RECORD, SKIP_MOVIES, MUSIC_VOLUME, SFX_VOLUME, AUDIO_MODE, MUSIC_TRACK,
    SPLIT_LAYOUT, RACE_ASPECT, OFFSET_X, OFFSET_Y, OFFSET_RESET,
    AUDIO_PAGE, VIDEO_PAGE, GAME_PAGE, MISC_PAGE, PAD_1, PAD_2, POSITION_PAGE, NAME_1, NAME_2, RECORDS, LOAD_SAVE,
    INPUT_DEVICE, KEYBOARD_PAGE, KEY_BUTTON, KEY_CAPTURE, KEY_RESET, CONTROL_RESET, NAME_COLUMN,
    CONTROLLERS_PAGE, ACTION_PORT_1, ACTION_PORT_2, CONTROLLER_CHOICE, BIND_KEYS, BIND_PAD, BIND_AXIS,
    PRESET, PRESENTATION, ANALOG_AIRBRAKES, ADAPTIVE_AIRBRAKES, RUMBLE, TOUCH_OVERLAY, TOUCH_STEERING,
    REWIND,
    MAPPINGS_PAGE, HOTKEYS_PAGE, MENU_CONTROLS_PAGE, DISC_FILES, ADD_MUSIC, REMOVE_MUSIC, STARTUP_UPDATES, LANGUAGE, DONE,
    GAME_FIRST, CONTROL_FIRST = GAME_FIRST + SHIP_GAME_OPTION_COUNT,
};

static const uint8_t legacy_rows[] = {
    WINDOW, SCALE, ASPECT, MUSIC, DITHER, RESOLUTION, BOX, DISTANCE, FPS, VSYNC,
    INPUT_LAG, OVERLAY, TURBO, AUTO_RECORD, DONE,
};
static const uint8_t old_misc_rows[] = {RECORDS, LOAD_SAVE, OVERLAY, TURBO, AUTO_RECORD, DONE};
static const uint8_t options_rows[] = {AUDIO_PAGE, VIDEO_PAGE, GAME_PAGE, MISC_PAGE, DISC_FILES, DONE};
static const uint8_t audio_rows[] = {MUSIC_VOLUME, SFX_VOLUME, AUDIO_MODE, MUSIC_TRACK, MUSIC, ADD_MUSIC, REMOVE_MUSIC, DONE};
static const uint8_t recorded_video_rows[] = {
    ADAPTER, PRESENTATION, WINDOW, SCALE, ASPECT, SPLIT_LAYOUT, RACE_ASPECT, POSITION_PAGE,
    DITHER, RESOLUTION, BOX, DISTANCE, FPS, VSYNC, DONE,
};
static const uint8_t video_rows[] = {
    ADAPTER, PRESENTATION, WINDOW, SCALE, ASPECT, SPLIT_LAYOUT,
    DITHER, RESOLUTION, BOX, DISTANCE, FPS, VSYNC, DONE,
};
static const uint8_t preset_video_rows[] = {
    PRESET, PRESENTATION, ADAPTER, WINDOW, RESOLUTION, BOX, ASPECT, DITHER, DISTANCE,
    FPS, VSYNC, SIM_RATE, INPUT_LAG, SCALE, SPLIT_LAYOUT, DONE,
};
enum { PRESET_VIDEO_COUNT = sizeof preset_video_rows / sizeof *preset_video_rows };
static const uint8_t position_rows[] = {OFFSET_X, OFFSET_Y, OFFSET_RESET, DONE};
static const uint8_t game_rows[] = {
    GAME_FIRST + SHIP_GAME_OPTION_VIEW, GAME_FIRST + SHIP_GAME_OPTION_OPPONENTS,
    GAME_FIRST + SHIP_GAME_OPTION_WEAPONS, GAME_FIRST + SHIP_GAME_OPTION_CHECKPOINTS,
    GAME_FIRST + SHIP_GAME_OPTION_FLIP_TRACKS,
    PAD_1, PAD_2, ANALOG_AIRBRAKES, ADAPTIVE_AIRBRAKES, NAME_1, NAME_2, SIM_RATE, INPUT_LAG, LANGUAGE, DONE,
};
_Static_assert(SHIP_CONTROL_OPTION_COUNT == 8, "controller menu rows");
static const uint8_t control_rows[] = {
    INPUT_DEVICE, KEYBOARD_PAGE,
    CONTROL_FIRST, CONTROL_FIRST + 1, CONTROL_FIRST + 2, CONTROL_FIRST + 3,
    CONTROL_FIRST + 4, CONTROL_FIRST + 5, CONTROL_FIRST + 6, CONTROL_FIRST + 7,
    CONTROL_RESET, DONE,
};
static const uint8_t keyboard_rows[] = {KEY_BUTTON, KEY_CAPTURE, KEY_RESET, DONE};
static const uint8_t name_rows[] = {
    NAME_COLUMN, NAME_COLUMN, NAME_COLUMN, NAME_COLUMN, NAME_COLUMN, NAME_COLUMN, NAME_COLUMN, NAME_COLUMN, DONE,
};
static const uint8_t misc_rows[] = {RECORDS, LOAD_SAVE, OVERLAY, AUTO_RECORD, SKIP_MOVIES, STARTUP_UPDATES, REWIND, DONE};
static const uint8_t action_options_rows[] = {AUDIO_PAGE, VIDEO_PAGE, GAME_PAGE, MISC_PAGE, CONTROLLERS_PAGE, DISC_FILES, DONE};
static const uint8_t control_setup_options_rows[] = {AUDIO_PAGE, VIDEO_PAGE, CONTROLLERS_PAGE, GAME_PAGE, MISC_PAGE, DISC_FILES, DONE};
static const uint8_t action_game_rows[] = {
    GAME_FIRST + SHIP_GAME_OPTION_VIEW, GAME_FIRST + SHIP_GAME_OPTION_OPPONENTS,
    GAME_FIRST + SHIP_GAME_OPTION_WEAPONS, GAME_FIRST + SHIP_GAME_OPTION_CHECKPOINTS,
    GAME_FIRST + SHIP_GAME_OPTION_FLIP_TRACKS, NAME_1, NAME_2, SIM_RATE, INPUT_LAG, LANGUAGE, DONE,
};
static const uint8_t controllers_rows[] = {ACTION_PORT_1, ACTION_PORT_2, ANALOG_AIRBRAKES, ADAPTIVE_AIRBRAKES, DONE};
static const uint8_t action_port_rows[] = {CONTROLLER_CHOICE, BIND_KEYS, BIND_PAD, BIND_AXIS, DONE};
static const uint8_t player_controls_rows[] = {ACTION_PORT_1, ACTION_PORT_2, TOUCH_OVERLAY, TOUCH_STEERING, DONE};
static const uint8_t player_settings_rows[] = {
    CONTROLLER_CHOICE, BIND_KEYS, BIND_PAD, BIND_AXIS, ANALOG_AIRBRAKES, ADAPTIVE_AIRBRAKES, DONE,
};
static const uint8_t mapping_controls_rows[] = {
    ACTION_PORT_1, ACTION_PORT_2, HOTKEYS_PAGE, MENU_CONTROLS_PAGE, TOUCH_OVERLAY, TOUCH_STEERING, DONE,
};
static const uint8_t mapping_player_rows[] = {MAPPINGS_PAGE, ANALOG_AIRBRAKES, ADAPTIVE_AIRBRAKES, RUMBLE, DONE};
static const ShipPortText action_labels[RACE_ACTIONS] = {
    PORT_INPUT_PITCH_UP, PORT_INPUT_PITCH_DOWN, PORT_INPUT_STEER_LEFT, PORT_INPUT_STEER_RIGHT, PORT_INPUT_PAUSE,
    PORT_INPUT_ACCELERATE, PORT_INPUT_FIRE, PORT_INPUT_CHANGE_VIEW, PORT_INPUT_DROP, PORT_INPUT_BRAKE_LEFT,
    PORT_INPUT_BRAKE_RIGHT, PORT_INPUT_HYPERTHRUST, PORT_INPUT_REAR_VIEW,
};

enum { BIND_RESET_ROW = RACE_ACTIONS, BIND_DONE_ROW, BIND_ROWS, LEGACY_BIND_VISIBLE = 9 };

static const char *binding_action_label(unsigned kind, unsigned action, bool control_setup, bool dense, unsigned language)
{
    if (kind == LINK_BIND_STICK)
        return ship_port_text(language, !dense ? PORT_INPUT_STEERING_AXIS :
                              action == RACE_DOWN ? PORT_INPUT_ANALOG_PITCH : PORT_INPUT_ANALOG_STEER);
    if (control_setup && action == RACE_HYPERTHRUST) return ship_port_text(language, PORT_INPUT_BOOSTER);
    if (control_setup && action == RACE_REAR_VIEW) return ship_port_text(language, PORT_INPUT_BACK_VIEW);
    return ship_port_text(language, action_labels[action]);
}

/* LINK_INPUT_MAPPINGS pages: rows are the page's actions, then RESET DEFAULTS and DONE. */
enum { MAP_HOLD_FRAMES = 30, MAP_VISIBLE = 12, MAP_TEXT = LINK_MAP_SLOTS * (LINK_INPUT_LABEL + 3),
       MAP_ROWS = LINK_MAP_ROWS + 2 };
static const uint8_t map_player_order[LINK_MAP_PLAYER_ACTIONS] = {
    RACE_UP, RACE_DOWN, LINK_MAP_PITCH, RACE_LEFT, RACE_RIGHT, LINK_MAP_STEER, RACE_PAUSE,
    RACE_ACCELERATE, RACE_FIRE, RACE_VIEW, RACE_DROP, RACE_BRAKE_LEFT, RACE_BRAKE_RIGHT,
    RACE_HYPERTHRUST, RACE_REAR_VIEW,
};
static const ShipPortText map_hotkey_labels[LINK_HOTKEYS] = {
    PORT_INPUT_PAUSE_EMULATION, PORT_INPUT_FRAME_ADVANCE, PORT_TURBO, PORT_INPUT_FAST_FORWARD,
    PORT_INPUT_SWITCH_RENDERER, PORT_INPUT_CYCLE_OSD, PORT_FULLSCREEN, PORT_INPUT_SCREENSHOT,
    PORT_INPUT_REPLAY_CAMERA, PORT_INPUT_TOGGLE_HUD, PORT_INPUT_CYCLE_BOX,
    PORT_INPUT_RESOLUTION_DOWN, PORT_INPUT_RESOLUTION_UP,
    PORT_INPUT_QUICK_SAVE, PORT_INPUT_QUICK_LOAD, PORT_INPUT_REWIND, PORT_INPUT_REWIND_FAST,
    PORT_INPUT_STEP_BACK, PORT_INPUT_STEP_FORWARD, PORT_INPUT_STATE_SLOT, PORT_INPUT_STATE_RATE,
};
/* Compact menus omit ALTERNATE and both triggers. */
static const ShipPortText legacy_map_menu_labels[] = {
    PORT_INPUT_UP, PORT_INPUT_DOWN, PORT_INPUT_LEFT, PORT_INPUT_RIGHT, PORT_INPUT_CONFIRM, PORT_BACK,
    PORT_INPUT_START, PORT_INPUT_CANCEL, PORT_INPUT_DELETE, PORT_INPUT_ALTERNATE, PORT_INPUT_PREVIOUS,
    PORT_INPUT_NEXT, PORT_INPUT_LEFT_TRIGGER, PORT_INPUT_RIGHT_TRIGGER,
};
_Static_assert(sizeof legacy_map_menu_labels / sizeof *legacy_map_menu_labels <= LINK_MAP_ROWS,
               "map pages fit MAP_ROWS");

static unsigned map_count(unsigned map, const ShipPortSettings *page)
{
    if (map == LINK_MAP_HOTKEYS && page->input_menu.legacy_hotkeys) return LINK_HOTKEY_QUICK_SAVE;
    if (map == LINK_MAP_MENU && !(page->values.input_devices & LINK_INPUT_COMPACT_MENU))
        return sizeof legacy_map_menu_labels / sizeof *legacy_map_menu_labels;
    return map <= LINK_MAP_PLAYER_2 ? LINK_MAP_PLAYER_ACTIONS : map == LINK_MAP_HOTKEYS ? LINK_HOTKEYS : LINK_MENU_ACTIONS;
}

static unsigned map_action(unsigned map, unsigned row)
{
    return map <= LINK_MAP_PLAYER_2 ? map_player_order[row] : row;
}

static const char *map_label(unsigned map, unsigned action, uint32_t devices, unsigned language)
{
    if (map == LINK_MAP_HOTKEYS) return ship_port_text(language, map_hotkey_labels[action]);
    if (map == LINK_MAP_MENU) {
        if ((devices & LINK_INPUT_COMPACT_MENU) && action >= LINK_MENU_PREVIOUS) ++action;
        return ship_port_text(language, legacy_map_menu_labels[action]);
    }
    if (action >= RACE_ACTIONS)
        return binding_action_label(LINK_BIND_STICK, action == LINK_MAP_PITCH ? RACE_DOWN : RACE_RIGHT, true, true, language);
    return binding_action_label(LINK_BIND_KEY, action, true, true, language);
}

/* The action's input labels, oldest first. */
static unsigned map_join(const LinkInputMenu *menu, unsigned map, unsigned action, char out[MAP_TEXT])
{
    unsigned used = 0;
    int length = 0;
    out[0] = 0;
    for (unsigned slot = 0; slot < LINK_MAP_SLOTS; ++slot) {
        const char *label = menu->map_labels[map][action][slot];
        if (!*label) continue;
        const int face = ship_text_face_button(label);
        if (face >= 0)
            length += snprintf(out + length, MAP_TEXT - (size_t)length, "%s%c", used++ ? " / " : "", face + 1);
        else
            length += snprintf(out + length, MAP_TEXT - (size_t)length, "%s%.*s", used++ ? " / " : "",
                               LINK_INPUT_LABEL, label);
    }
    return used;
}

/* The menu's first CANCEL input, else its first DELETE input: both delete by holding. */
static const char *map_delete_label(const LinkInputMenu *menu)
{
    static const uint8_t actions[] = {LINK_MENU_CANCEL, LINK_MENU_DELETE};
    for (unsigned i = 0; i < sizeof actions; ++i)
        for (unsigned slot = 0; slot < LINK_MAP_SLOTS; ++slot)
            if (menu->map_labels[LINK_MAP_MENU][actions[i]][slot][0])
                return menu->map_labels[LINK_MAP_MENU][actions[i]][slot];
    return NULL;
}

static unsigned action_player(ShipSettingsPage section)
{
    return section == SHIP_SETTINGS_ACTION_PORT_2 || section == SHIP_SETTINGS_BIND_KEYS_2 ||
           section == SHIP_SETTINGS_BIND_PAD_2 || section == SHIP_SETTINGS_BIND_AXIS_2;
}

static unsigned action_kind(ShipSettingsPage section)
{
    return section >= SHIP_SETTINGS_BIND_AXIS_1 ? LINK_BIND_AXIS : section >= SHIP_SETTINGS_BIND_PAD_1 ? LINK_BIND_PAD : LINK_BIND_KEY;
}

static const char *controller_name(const LinkInputMenu *menu, unsigned choice, char out[32], unsigned language)
{
    if (choice == LINK_PAD_AUTO) return ship_port_text(language, PORT_AUTO);
    if (choice == LINK_PAD_NONE) return ship_port_text(language, PORT_NONE);
    if (choice >= LINK_PAD_FIRST + LINK_PAD_SLOTS || !menu->devices[choice - LINK_PAD_FIRST][0])
        return ship_port_text(language, PORT_INPUT_DISCONNECTED);
    snprintf(out, 32, "%u %s", choice - LINK_PAD_FIRST + 1, menu->devices[choice - LINK_PAD_FIRST]);
    return out;
}

static const char *message(const ShipGame *game, unsigned id)
{
    return (const char *)game->language.strings[id];
}

const char *ship_settings_title(const ShipGame *game, ShipSettingsPage page)
{
    const ShipPortSettings *settings = &game->port_settings;
    const bool digital = (settings->values.input_devices & (LINK_INPUT_SPLIT_BINDINGS | LINK_INPUT_UNIFIED_BINDINGS)) ==
                         LINK_INPUT_SPLIT_BINDINGS;
    const unsigned language = game->display_mode;
    switch (page) {
    case SHIP_SETTINGS_OPTIONS: return message(game, 124);
    case SHIP_SETTINGS_AUDIO: return message(game, 118);
    case SHIP_SETTINGS_VIDEO: return message(game, 119);
    case SHIP_SETTINGS_GAME: return message(game, 116);
    case SHIP_SETTINGS_MISC: case SHIP_SETTINGS_CONTROLLERS: return ship_settings_category(settings, page, language);
    case SHIP_SETTINGS_ACTION_PORT_1: return ship_port_text(language, PORT_PLAYER_1);
    case SHIP_SETTINGS_ACTION_PORT_2: return ship_port_text(language, PORT_PLAYER_2);
    case SHIP_SETTINGS_BIND_KEYS_1: case SHIP_SETTINGS_BIND_KEYS_2:
    case SHIP_SETTINGS_KEYS_1: case SHIP_SETTINGS_KEYS_2: return ship_port_text(language, PORT_BIND_KEYS);
    case SHIP_SETTINGS_BIND_PAD_1: case SHIP_SETTINGS_BIND_PAD_2:
        return ship_port_text(language, digital ? PORT_BIND_DIGITAL : PORT_BIND_PAD);
    case SHIP_SETTINGS_BIND_AXIS_1: case SHIP_SETTINGS_BIND_AXIS_2: return ship_port_text(language, PORT_BIND_AXIS);
    case SHIP_SETTINGS_MAP_1: return ship_port_text(language, PORT_MAP_1);
    case SHIP_SETTINGS_MAP_2: return ship_port_text(language, PORT_MAP_2);
    case SHIP_SETTINGS_HOTKEYS: return ship_port_text(language, PORT_HOTKEYS);
    case SHIP_SETTINGS_MENU_CONTROLS: return ship_port_text(language, PORT_MENU_CONTROLS);
    case SHIP_SETTINGS_PAD_1: return message(game, 130);
    case SHIP_SETTINGS_PAD_2: return message(game, 131);
    case SHIP_SETTINGS_POSITION: return message(game, 157);
    case SHIP_SETTINGS_NAME_1: return message(game, 249);
    case SHIP_SETTINGS_NAME_2: return message(game, 250);
    default: return ship_settings_category(settings, SHIP_SETTINGS_LEGACY, language);
    }
}

static const uint8_t *settings_rows(ShipSettingsPage page, const LinkSettings *values)
{
    const bool actions = (values->input_devices & LINK_INPUT_ACTION_MENU) != 0;
    const bool mappings = (values->input_devices & LINK_INPUT_MAPPINGS) != 0;
    switch (page) {
    case SHIP_SETTINGS_OPTIONS:
        if (values->input_devices & LINK_INPUT_CONTROL_SETUP) return control_setup_options_rows;
        return actions ? action_options_rows : options_rows;
    case SHIP_SETTINGS_AUDIO: return audio_rows;
    case SHIP_SETTINGS_VIDEO:
        if (values->video_preset) return preset_video_rows;
        return link_video_v3(values->input_devices) ? video_rows : recorded_video_rows;
    case SHIP_SETTINGS_GAME: return actions ? action_game_rows : game_rows;
    case SHIP_SETTINGS_MISC: return values->flags & LINK_SETTINGS_VIDEO_V2 ? misc_rows : old_misc_rows;
    case SHIP_SETTINGS_POSITION: return position_rows;
    case SHIP_SETTINGS_PAD_1: case SHIP_SETTINGS_PAD_2: return control_rows;
    case SHIP_SETTINGS_KEYS_1: case SHIP_SETTINGS_KEYS_2: return keyboard_rows;
    case SHIP_SETTINGS_CONTROLLERS:
        if (mappings) return mapping_controls_rows;
        return values->input_devices & LINK_INPUT_PLAYER_BRAKES ? player_controls_rows : controllers_rows;
    case SHIP_SETTINGS_ACTION_PORT_1: case SHIP_SETTINGS_ACTION_PORT_2:
        if (mappings) return mapping_player_rows;
        return values->input_devices & LINK_INPUT_PLAYER_BRAKES ? player_settings_rows : action_port_rows;
    case SHIP_SETTINGS_NAME_1: case SHIP_SETTINGS_NAME_2: return name_rows;
    default: return legacy_rows;
    }
}

static bool row_visible(const ShipGame *game, ShipSettingsPage section, unsigned row, bool paused)
{
    const LinkSettings *values = &game->port_settings.values;
    if (row == DISC_FILES) return !paused && game->port_settings.input_menu.disc != LINK_DISC_NONE;
    if (row == ADD_MUSIC || row == REMOVE_MUSIC) {
#ifdef __EMSCRIPTEN__
        if (row == REMOVE_MUSIC) return false; /* the page's own music dialog manages browser storage */
#endif
        return game->port_settings.music_source_status != LINK_MUSIC_UNAVAILABLE;
    }
    if (row == BIND_AXIS && (values->input_devices & (LINK_INPUT_SPLIT_BINDINGS | LINK_INPUT_UNIFIED_BINDINGS)) !=
        LINK_INPUT_SPLIT_BINDINGS) return false;
    if (row == PRESENTATION && !(values->flags & LINK_SETTINGS_PRESENTATION)) return false;
    if (row == ADAPTER && !game->port_settings.adapters.count) return false;
    if (row == SCALE && (values->flags & LINK_SETTINGS_VIDEO_V2) &&
        (values->flags & LINK_SETTINGS_FULLSCREEN)) return false;
    if ((row == WINDOW || row == SCALE) && (values->input_devices & LINK_INPUT_FIXED_DISPLAY)) return false;
    if ((row == TOUCH_OVERLAY || row == TOUCH_STEERING) && !(values->input_devices & LINK_INPUT_TOUCH)) return false;
    if (row == REWIND) return !paused && values->rewind_mode != LINK_REWIND_UNAVAILABLE;
    if (row == SKIP_MOVIES && !(values->flags & LINK_SETTINGS_MOVIE_OPTION)) return false;
    if (row == LANGUAGE)
        return (values->input_devices & LINK_INPUT_PLAYER_BRAKES) && (values->flags & LINK_SETTINGS_LANGUAGE_OPTION);
    if (row == STARTUP_UPDATES)
        return (values->input_devices & LINK_INPUT_PLAYER_BRAKES) && (values->flags & LINK_SETTINGS_UPDATE_OPTION);
    if ((row == INPUT_DEVICE || row == KEYBOARD_PAGE) &&
        !(values->input_devices & LINK_INPUT_DEVICE_SELECT)) return false;
    if ((row == ANALOG_AIRBRAKES || row == ADAPTIVE_AIRBRAKES) &&
        !(values->flags & LINK_SETTINGS_GAME_MENU)) return false;
    if (row == ADAPTIVE_AIRBRAKES && (values->input_devices & LINK_INPUT_ADAPTIVE_PORTS) &&
        !(game->port_settings.input_menu.port_features & (LINK_PORT_ADAPTIVE << action_player(section)))) return false;
    if (row == RUMBLE && !(game->port_settings.input_menu.port_features & (LINK_PORT_RUMBLE << action_player(section))))
        return false;
    if (row == RACE_ASPECT && (values->flags & LINK_SETTINGS_R_PROJECTION)) return false;
    if (row >= GAME_FIRST && row < CONTROL_FIRST)
        return ship_settings_game_available(game, (ShipGameOption)(row - GAME_FIRST), paused);
    if (row == FPS || row == VSYNC) {
        if (!(values->flags & LINK_SETTINGS_SIM_RATE) && !values->r_box_limit) return false;
    } else if (row == RESOLUTION || row == BOX) {
        if (!values->video_preset) return values->draw_distance != 0;
        /* Classic recordings from before this option have zero resolution.
         * Keep their old row order and leave Legacy unchanged. */
        if (!(values->flags & LINK_SETTINGS_R_PROJECTION))
            return row == RESOLUTION && values->draw_distance && values->r_resolution;
    } else if (row == DISTANCE && !values->draw_distance) return false;
    if (section == SHIP_SETTINGS_GAME && values->video_preset && (row == SIM_RATE || row == INPUT_LAG)) return false;
    if (row == INPUT_LAG && !(values->flags & LINK_SETTINGS_INPUT_LAG)) return false;
    if (row == SIM_RATE && !(values->flags & LINK_SETTINGS_SIM_RATE)) return false;
    if (paused && (row == RECORDS || row == LOAD_SAVE || row == RACE_ASPECT || row == SPLIT_LAYOUT)) return false;
    if (row == LOAD_SAVE && game->host->frontend.card_auto) return false;
    return true;
}

static bool row_disabled(const LinkSettings *values, unsigned row)
{
    return (row == VSYNC && R_VSYNC_REQUIRED) ||
           ((row == PRESET || row == SIM_RATE) && (values->input_devices & LINK_INPUT_SIM_LOCKED));
}

static int audio_level(int value, int direction)
{
    const int level = value + direction * 10;
    return level < 0 ? 0 : level > 100 ? 100 : level;
}

static unsigned focused_row(const uint8_t *rows, const ShipGame *game, ShipSettingsPage section,
                            unsigned index, bool paused)
{
    unsigned visible = 0;
    for (unsigned i = 0; ; ++i) {
        if (rows[i] == DONE || (row_visible(game, section, rows[i], paused) && visible++ == index))
            return rows[i];
    }
}

/* Keep focus and tap IDs tied to the setting, not the visible line: F7 can
 * remove Remastered-only rows between drawing the menu and handling input.
 * A zero step resolves the current focus, skipping hidden or locked rows. */
static unsigned video_focus(const ShipGame *game, bool paused, unsigned index, int step)
{
    if (index >= PRESET_VIDEO_COUNT) index = PRESET_VIDEO_COUNT - 1;
    for (;;) {
        index = (index + PRESET_VIDEO_COUNT + step) % PRESET_VIDEO_COUNT;
        const unsigned row = preset_video_rows[index];
        if (row_visible(game, SHIP_SETTINGS_VIDEO, row, paused) && !row_disabled(&game->port_settings.values, row))
            return index;
        if (!step) step = 1;
    }
}

/* Video uses stable row IDs; the other pages count only visible rows. */
static unsigned settings_selection(const ShipGame *game, ShipSettingsPage section, bool paused)
{
    const ShipPortSettings *page = &game->port_settings;
    switch (section) {
    case SHIP_SETTINGS_OPTIONS: return page->option_row;
    case SHIP_SETTINGS_GAME: return page->game_row;
    case SHIP_SETTINGS_VIDEO:
        return page->values.video_preset ? video_focus(game, paused, page->video_row, 0) : page->video_row;
    default: return page->row;
    }
}

static void preset_step(LinkSettings *values, int direction)
{
    const unsigned custom = values->video_preset & VIDEO_HAS_CUSTOM;
    const bool remastered = (values->flags & LINK_SETTINGS_R_PROJECTION) != 0;
    unsigned preset = values->video_preset & ~VIDEO_HAS_CUSTOM;
    do {
        preset = (preset - 1 + VIDEO_CUSTOM + direction) % VIDEO_CUSTOM + 1;
    } while (preset == VIDEO_CUSTOM ? !custom :
             !(values->flags & LINK_SETTINGS_PRESENTATION) && (preset >= VIDEO_MODERN) != remastered);
    values->video_preset = preset | custom;
}

static uint32_t distance_step(uint32_t current, int direction)
{
    static const uint32_t presets[] = {
        15000, 30000, 45000, 60000, 90000, 120000, 180000,
        262144, 524288, SCENE_DRAW_ALL,
    };
    if (direction > 0) {
        for (unsigned i = 0; i < sizeof presets / sizeof *presets; i++)
            if (presets[i] > current) return presets[i];
    } else {
        for (unsigned i = sizeof presets / sizeof *presets; i > 0; i--)
            if (presets[i - 1] < current) return presets[i - 1];
    }
    return current;
}

static ShipSettingsAction name_save(ShipGame *game, unsigned player, bool paused)
{
    ship_settings_name_set(game, player, game->port_settings.name);
    /* Retail's front-end Default Names editor (800d4538) commits through
     * 801006e4, which checks the name against the cheat codes. */
    if (!paused) {
        const uint8_t *codes[15];
        for (unsigned i = 0; i < 15; ++i)
            codes[i] = ship_executable_at(&game->executable,
                                          ship_executable_word(&game->executable, 0x80173a3c + i * 4), 9);
        uint8_t code[9] = {0};
        memcpy(code, game->port_settings.name, 8);
        const uint32_t matched = ship_cheat_codes(code, codes, &race_cheat_flags, &player_profile);
        if (matched & SHIP_CHEAT_MOVIES) return SHIP_SETTINGS_NAME_MOVIES;
        if (matched) game->host->frontend.name_flash = true;
    }
    ship_sound_effect_play(&game->sound, &game->spatial, 7, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
    return SHIP_SETTINGS_BACK;
}

enum { BIND_SEPARATE_STEERING = 1, BIND_SEPARATE_PITCH_AND_STEERING = 2 };

static unsigned binding_extra_rows(const ShipPortSettings *page, unsigned kind)
{
    if (kind != LINK_BIND_PAD || !(page->values.input_devices & LINK_INPUT_UNIFIED_BINDINGS)) return 0;
    return page->values.input_devices & LINK_INPUT_PAIRED_AXES ? BIND_SEPARATE_PITCH_AND_STEERING : BIND_SEPARATE_STEERING;
}

static LinkInputCommand binding_target(unsigned port, unsigned kind, unsigned row, unsigned extra)
{
    LinkInputCommand command = {0, port, kind, row};
    if (!extra) return command;
    command.kind = LINK_BIND_GAMEPAD;
    if (extra == BIND_SEPARATE_PITCH_AND_STEERING) {
        if (row == RACE_DOWN + 1 || row == RACE_RIGHT + 2) {
            command.kind = LINK_BIND_STICK;
            command.value = row == RACE_DOWN + 1 ? RACE_DOWN : RACE_RIGHT;
        } else {
            command.value = row - (row > RACE_DOWN + 1) - (row > RACE_RIGHT + 2);
            if (command.value < RACE_PAUSE) command.kind = LINK_BIND_PAD;
        }
    } else if (row == RACE_ACTIONS) {
        command.kind = LINK_BIND_STICK;
        command.value = RACE_RIGHT;
    } else if (row == RACE_LEFT || row == RACE_RIGHT) command.kind = LINK_BIND_PAD;
    return command;
}
static ShipSettingsAction binding_input(ShipGame *game, ShipSettingsPage section, const ShipMenuInput *input)
{
    ShipPortSettings *page = &game->port_settings;
    const unsigned port = action_player(section), kind = action_kind(section);
    const LinkInputMenu *menu = &page->input_menu;
    const bool back = ship_menu_input(input, 4);
    const bool confirm = ship_menu_input(input, 5) || ship_menu_input(input, 6);
    const bool clear = ship_menu_input(input, 9);
    const unsigned extra = binding_extra_rows(page, kind);
    LinkInputCommand target = binding_target(port, kind, page->row, extra);
    const bool active = menu->status && menu->port == port && menu->kind == target.kind;
    unsigned op = 0, sound = 7;
    if (active && menu->status == LINK_CAPTURE_CONFLICT) {
        if (back) op = LINK_BIND_CANCEL;
        else if (confirm) op = page->bind_yes ? LINK_BIND_ACCEPT : LINK_BIND_CANCEL;
        else if (ship_menu_input(input, 2) || ship_menu_input(input, 3)) {
            page->bind_yes = ship_menu_input(input, 3) != 0;
            sound = 22;
        } else return SHIP_SETTINGS_STAY;
    } else if (active) {
        if (!back && !ship_menu_input(input, 7)) return SHIP_SETTINGS_STAY;
        op = LINK_BIND_CANCEL;
    } else if (back || (confirm && page->row == BIND_DONE_ROW + extra)) {
        page->row = 1 + kind;
        ship_sound_effect_play(&game->sound, &game->spatial, 7, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
        return SHIP_SETTINGS_BACK;
    } else if (ship_menu_input(input, 0) || ship_menu_input(input, 1)) {
        page->row = (page->row + BIND_ROWS + extra + (ship_menu_input(input, 0) ? -1 : 1)) % (BIND_ROWS + extra);
        sound = 22;
    } else if (confirm && page->row == BIND_RESET_ROW + extra) op = LINK_BIND_RESET;
    else if (page->row < RACE_ACTIONS + extra && clear) op = LINK_BIND_CLEAR;
    else if (page->row < RACE_ACTIONS + extra && confirm && (kind == LINK_BIND_KEY || menu->active[port] >= LINK_PAD_FIRST)) {
        page->bind_yes = false;
        op = LINK_BIND_BEGIN;
    } else return SHIP_SETTINGS_STAY;
    if (op) {
        target.op = op;
        page->input_command = target;
    }
    ship_sound_effect_play(&game->sound, &game->spatial, sound, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
    return SHIP_SETTINGS_STAY;
}

/* The menu's held pad bits, from the racers ship_menu_input reads presses from. */
static uint16_t menu_held(const ShipMenuInput *state)
{
    uint16_t held = 0;
    for (unsigned i = 0; i < state->count; ++i) {
        const Racer *racer = &state->racers[i];
        if ((racer->local_view_slot || (int32_t)i == state->primary) &&
            (state->frontend || state->countdown->halt != 1 ||
             (int8_t)state->countdown->pause_owner == (int32_t)i || state->countdown->run_on))
            held |= racer->held_pad_buttons;
    }
    return held;
}

static ShipSettingsAction map_input(ShipGame *game, ShipSettingsPage section, const ShipMenuInput *input)
{
    ShipPortSettings *page = &game->port_settings;
    const LinkInputMenu *menu = &page->input_menu;
    const unsigned map = section - SHIP_SETTINGS_MAP_1, count = map_count(map, page);
    const bool back = ship_menu_input(input, 4);
    const bool confirm = ship_menu_input(input, 5) || ship_menu_input(input, 6);
    const bool active = menu->status && menu->port == map && menu->kind == LINK_BIND_MAP;
    if (map == LINK_MAP_MENU && !active) ++page->map_scroll_fields;
    const unsigned action = page->row < count ? map_action(map, page->row) : 0;
    const char (*slots)[LINK_INPUT_LABEL] = menu->map_labels[map][action];
    /* Holding the menu's CANCEL (Select) or DELETE (Square) input deletes the newest mapping. */
    const bool holding = !active && page->row < count && (slots[0][0] | slots[1][0] | slots[2][0]) &&
                         (menu_held(input) & (PAD_SELECT | PAD_SQUARE));
    if (!holding) {
        page->map_hold = 0;
        page->map_hold_release = false;
    }
    LinkInputCommand command = {0, map, LINK_BIND_MAP, action};
    unsigned sound = 7;
    if (active && menu->status == LINK_CAPTURE_CONFLICT) {
        command.value = menu->action;
        if (back) command.op = LINK_BIND_CANCEL;
        else if (confirm) command.op = page->bind_yes ? LINK_BIND_ACCEPT : LINK_BIND_CANCEL;
        else if (ship_menu_input(input, 2) || ship_menu_input(input, 3)) {
            page->bind_yes = ship_menu_input(input, 3) != 0;
            sound = 22;
        } else return SHIP_SETTINGS_STAY;
    } else if (active) {
        if (!back) return SHIP_SETTINGS_STAY;
        command.value = menu->action;
        command.op = LINK_BIND_CANCEL;
    } else if (back || (confirm && page->row == count + 1)) {
        /* The parent's row that opened this page. */
        page->row = map <= LINK_MAP_PLAYER_2 ? 0 : map == LINK_MAP_HOTKEYS ? 2 : 3;
        ship_sound_effect_play(&game->sound, &game->spatial, 7, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
        return SHIP_SETTINGS_BACK;
    } else if (ship_menu_input(input, 0) || ship_menu_input(input, 1)) {
        page->row = (page->row + count + 2 + (ship_menu_input(input, 0) ? -1 : 1)) % (count + 2);
        page->map_scroll_fields = 0;
        page->map_hold = 0;
        sound = 22;
    } else if (ship_menu_input(input, 10) || ship_menu_input(input, 11)) {
        /* PREVIOUS/NEXT page a window at a time, stopping at either end. */
        const unsigned last = count + 1;
        const unsigned row = page->row;
        page->row = ship_menu_input(input, 10) ? (row > MAP_VISIBLE ? row - MAP_VISIBLE : 0) :
                                                 (row + MAP_VISIBLE < last ? row + MAP_VISIBLE : last);
        if (page->row == row) return SHIP_SETTINGS_STAY;
        page->map_scroll_fields = 0;
        page->map_hold = 0;
        sound = 22;
    } else if (confirm && page->row == count) {
        command.op = LINK_BIND_RESET;
        command.value = 0;
    } else if (confirm && page->row < count) {
        page->bind_yes = false;
        command.op = LINK_BIND_BEGIN;
    } else if (holding && !page->map_hold_release && ++page->map_hold >= MAP_HOLD_FRAMES) {
        page->map_hold = 0;
        page->map_hold_release = true;
        command.op = LINK_BIND_CLEAR;
    } else return SHIP_SETTINGS_STAY;
    if (command.op) page->input_command = command;
    ship_sound_effect_play(&game->sound, &game->spatial, sound, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
    return SHIP_SETTINGS_STAY;
}

/* The host scrolls the list; the marquee restarts when the list or its focus changes. */
static ShipSettingsAction music_picker_input(ShipGame *game, const ShipMenuInput *input, bool paused)
{
    ShipPortSettings *page = &game->port_settings;
    const LinkMusicPicker *picker = &page->music_picker;
    if (page->music_picker_revision != picker->revision || page->music_picker_selected != picker->selected) {
        page->music_picker_revision = picker->revision;
        page->music_picker_selected = picker->selected;
        page->music_picker_fields = 0;
    } else ++page->music_picker_fields;
    const unsigned view = paused ? SHIP_MENU_PAUSE_MUSIC_PICKER : SHIP_MENU_MUSIC_PICKER;
    const int tap = ship_menu_tapped_row(input->tap, view);
    LinkInputCommand command = {.kind = picker->revision};
    unsigned sound = 7;
    if (ship_menu_input(input, 4)) {
        command.op = LINK_MUSIC_BACK;
    } else if ((input->tap & ~255u) == (LINK_MENU_WHEEL | (view << 8))) {
        const bool up = (input->tap & 255) == 1;
        if (up ? !picker->first : picker->first + LINK_MUSIC_PICK_ROWS >= picker->count) return SHIP_SETTINGS_STAY;
        command.op = LINK_MUSIC_MOVE;
        command.value = up ? LINK_MUSIC_STEP_SCROLL_UP : LINK_MUSIC_STEP_SCROLL_DOWN;
        sound = 22;
    } else if (tap >= 0 && picker->first + (unsigned)tap < picker->count) {
        command.op = LINK_MUSIC_PICK;
        command.value = (uint8_t)tap;
    } else if (ship_menu_input(input, 5) || ship_menu_input(input, 6)) {
        command.op = LINK_MUSIC_PICK;
        command.value = (uint8_t)(picker->selected - picker->first);
    } else if (ship_menu_input(input, 0) || ship_menu_input(input, 1) ||
               ship_menu_input(input, 10) || ship_menu_input(input, 11)) {
        command.op = LINK_MUSIC_MOVE;
        command.value = ship_menu_input(input, 0) ? LINK_MUSIC_STEP_UP : ship_menu_input(input, 1) ? LINK_MUSIC_STEP_DOWN :
                        ship_menu_input(input, 10) ? LINK_MUSIC_STEP_PAGE_UP : LINK_MUSIC_STEP_PAGE_DOWN;
        sound = 22;
    } else return SHIP_SETTINGS_STAY;
    page->input_command = command;
    ship_sound_effect_play(&game->sound, &game->spatial, sound, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
    return SHIP_SETTINGS_STAY;
}

ShipSettingsAction ship_port_settings_input(ShipGame *game, ShipSettingsPage section,
                                           const ShipMenuInput *input, bool paused)
{
    ShipPortSettings *page = &game->port_settings;
    LinkSettings *values = &page->values;
    if (section == SHIP_SETTINGS_AUDIO && page->music_picker.count) return music_picker_input(game, input, paused);
    const unsigned view = (paused ? SHIP_MENU_PAUSE_SETTINGS : SHIP_MENU_SETTINGS) + section;
    ShipMenuInput touch_input;
    const bool binding = section >= SHIP_SETTINGS_BIND_KEYS_1 && section <= SHIP_SETTINGS_BIND_AXIS_2;
    if (binding || section >= SHIP_SETTINGS_MAP_1) {
        const unsigned count = binding ? BIND_ROWS + binding_extra_rows(page, action_kind(section)) :
            map_count(section - SHIP_SETTINGS_MAP_1, page) + 2;
        const int target = ship_menu_tapped_row(input->tap, view);
        if (!page->input_menu.status && (input->tap & ~255u) == (LINK_MENU_WHEEL | (view << 8))) {
            const unsigned visible = binding ? LEGACY_BIND_VISIBLE : MAP_VISIBLE;
            const bool up = (input->tap & 255) == 1;
            /* Focus anchors the bottom of the scrolling window. */
            if (count <= visible || (binding && (values->input_devices & LINK_INPUT_CONTROL_SETUP)))
                return SHIP_SETTINGS_STAY;
            if (up ? page->row < visible : page->row + 1 >= count) return SHIP_SETTINGS_STAY;
            if (!up && page->row < visible) page->row = visible - 1;
            touch_input = *input;
            touch_input.touch_confirm = up ? 1 : 2;
            input = &touch_input;
        } else if (!page->input_menu.status && (unsigned)target < count) {
            page->row = target;
            page->map_hold = page->map_scroll_fields = 0;
            touch_input = *input;
            touch_input.touch_confirm = 6;
            input = &touch_input;
        }
        return binding ? binding_input(game, section, input) : map_input(game, section, input);
    }
    RosterEntry *entry = &game->entry;
    const uint8_t *rows = settings_rows(section, values);
    const bool presets = rows == preset_video_rows;
    unsigned *selection = section == SHIP_SETTINGS_OPTIONS ? &page->option_row :
                          section == SHIP_SETTINGS_GAME ? &page->game_row :
                          section == SHIP_SETTINGS_VIDEO ? &page->video_row : &page->row;
    const bool reverse = input->tap & LINK_MENU_REVERSE;
    const int target = ship_menu_tapped_row(input->tap & ~LINK_MENU_REVERSE, view);
    bool advance = false;
    if (target >= 0 && !ship_settings_name_editor(page, section)) {
        unsigned index = 0;
        for (unsigned i = 0; ; ++i) {
            const unsigned row = rows[i];
            if (!row_visible(game, section, row, paused)) continue;
            if ((presets ? i : index++) == (unsigned)target) {
                if (!row_disabled(values, row)) {
                    if (reverse && (row == CONTROL_RESET || row == OFFSET_RESET)) break;
                    if (*selection != (unsigned)target) {
                        page->disc_confirm = false;
                        page->pad_choosing = false;
                        if (section == SHIP_SETTINGS_AUDIO) page->music_scroll_fields = 0;
                    }
                    *selection = target;
                    touch_input = *input;
                    touch_input.touch_confirm = reverse ? 3 : 6;
                    advance = input->tap & LINK_MENU_CLICK;
                    if (advance && (row == MUSIC_TRACK ||
                        (row == CONTROLLER_CHOICE && !page->pad_choosing))) touch_input.touch_confirm = 4;
                    input = &touch_input;
                }
                break;
            }
            if (row == DONE) break;
        }
    }
    const bool confirm = ship_menu_input(input, 5) || ship_menu_input(input, 6);
    const unsigned player = section == SHIP_SETTINGS_PAD_2 || section == SHIP_SETTINGS_NAME_2;
    if (ship_settings_name_editor(page, section)) {
        /* Typed keys edit the name as confirm and Erase do: End is Enter. */
        for (unsigned key; (key = ship_text_take(&game->text)); ) {
            if (key == SHIP_TEXT_ENTER) return name_save(game, player, paused);
            if (key == SHIP_TEXT_BACKSPACE) {
                if (!page->name_length) continue;
                page->name[--page->name_length] = 0;
            } else {
                const int32_t index = ship_text_index(key, (const uint8_t *)challenge_alphabet_e, NAME_ERASE);
                if (index < 0 || page->name_length >= 8) continue;
                page->name[page->name_length++] = challenge_alphabet_e[index];
            }
            page->name_exit = page->name_length == 8;
            ship_sound_effect_play(&game->sound, &game->spatial, 7, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
        }
        if (ship_menu_input(input, 4)) return SHIP_SETTINGS_BACK;
        unsigned sound;
        if (confirm) {
            sound = 7;
            if (page->name_exit) return name_save(game, player, paused);
            if (page->name_character == NAME_ERASE) {
                if (page->name_length) page->name[--page->name_length] = 0;
            } else {
                page->name[page->name_length++] = challenge_alphabet_e[page->name_character];
                page->name_exit = page->name_length == 8;
            }
        } else if (!page->name_exit && (ship_menu_input(input, 2) || ship_menu_input(input, 3))) {
            const int next = (int)page->name_character + (ship_menu_input(input, 2) ? -1 : 1);
            page->name_character = next < 1 ? NAME_ERASE : next > NAME_ERASE ? 1 : (unsigned)next;
            sound = 6;
        } else if (ship_menu_input(input, 1) && !page->name_exit) {
            page->name_exit = true;
            sound = 22;
        } else if (ship_menu_input(input, 0) && page->name_exit) {
            if (page->name_length == 8) {
                page->name_character = (unsigned)(strchr(challenge_alphabet_e, page->name[7]) - challenge_alphabet_e);
                page->name[--page->name_length] = 0;
            }
            page->name_exit = false;
            sound = 22;
        } else {
            return SHIP_SETTINGS_STAY;
        }
        ship_sound_effect_play(&game->sound, &game->spatial, sound, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
        return SHIP_SETTINGS_STAY;
    }
    if (presets) {
        const unsigned previous = *selection;
        *selection = video_focus(game, paused, previous, 0);
        /* Don't apply an edit meant for a row that just disappeared. */
        if (*selection != previous && (confirm || ship_menu_input(input, 2) || ship_menu_input(input, 3)))
            return SHIP_SETTINGS_STAY;
    }
    const unsigned row = presets ? rows[*selection] : focused_row(rows, game, section, *selection, paused);
    if (row == MUSIC_TRACK) ++page->music_scroll_fields;
    if (presets) page->adapter_scroll_fields = row == ADAPTER ? page->adapter_scroll_fields + 1 : 0;
    ShipSettingsAction action = SHIP_SETTINGS_STAY;
    int32_t effect;
    if (row != DISC_FILES || ship_menu_input(input, 0) || ship_menu_input(input, 1))
        page->disc_confirm = false;
    if (row == DISC_FILES) {
        const unsigned disc = page->input_menu.disc;
        if (page->disc_confirm && ship_menu_input(input, 4)) {
            page->disc_confirm = false;
            goto action_effect;
        }
        if (confirm) {
            unsigned op = 0;
            if (disc == LINK_DISC_IMAGE || disc == LINK_DISC_EXTRACT_FAILED) op = LINK_DISC_EXTRACT;
            else if (disc >= LINK_DISC_PROGRESS) op = LINK_DISC_CANCEL;
            else if (disc == LINK_DISC_EXTRACTED || disc == LINK_DISC_CLEANUP_FAILED) {
                if (page->disc_confirm) op = LINK_DISC_CLEANUP;
                page->disc_confirm = !page->disc_confirm;
            }
            if (op) page->input_command = (LinkInputCommand){.op = op};
            goto action_effect;
        }
    }
    if ((row == ADD_MUSIC || row == REMOVE_MUSIC) && confirm) {
        if (page->music_source_status != LINK_MUSIC_BUSY && page->music_source_status != LINK_MUSIC_REMOVING)
            page->input_command = (LinkInputCommand){.op = row == ADD_MUSIC ? LINK_MUSIC_ADD : LINK_MUSIC_REMOVE};
        goto action_effect;
    }
    if ((section == SHIP_SETTINGS_ACTION_PORT_1 || section == SHIP_SETTINGS_ACTION_PORT_2) &&
        !(values->input_devices & LINK_INPUT_MAPPINGS)) {
        const unsigned port = action_player(section);
        const int step = ship_menu_input(input, 2) ? -1 : ship_menu_input(input, 3) ? 1 : 0;
        if (page->pad_preview_revision != page->input_menu.devices_revision)
            page->pad_choosing = false;
        if (page->pad_choosing && ship_menu_input(input, 4)) {
            page->pad_choosing = false;
            goto action_effect;
        }
        if (page->pad_choosing && (ship_menu_input(input, 0) || ship_menu_input(input, 1)))
            page->pad_choosing = false;
        if (row == CONTROLLER_CHOICE && step) {
            unsigned choice = page->pad_choosing ? page->pad_preview : page->input_menu.choice[port];
            const unsigned count = LINK_PAD_FIRST + LINK_PAD_SLOTS;
            if (choice >= count) choice = step < 0 ? 0 : count - 1;
            do {
                choice = (choice + count + step) % count;
            } while (choice >= LINK_PAD_FIRST && !page->input_menu.devices[choice - LINK_PAD_FIRST][0]);
            page->pad_preview = (uint8_t)choice;
            page->pad_preview_revision = page->input_menu.devices_revision;
            page->pad_choosing = true;
            goto action_effect;
        }
        if (row == CONTROLLER_CHOICE && confirm && page->pad_choosing) {
            page->input_command = (LinkInputCommand){LINK_PAD_CHOOSE, port, page->pad_preview_revision, page->pad_preview};
            page->pad_choosing = false;
            goto action_effect;
        }
        if (confirm && (row == BIND_KEYS || row == BIND_PAD || row == BIND_AXIS)) {
            page->page = (ShipSettingsPage)((row == BIND_KEYS ? SHIP_SETTINGS_BIND_KEYS_1 : row == BIND_PAD ? SHIP_SETTINGS_BIND_PAD_1 : SHIP_SETTINGS_BIND_AXIS_1) + port);
            page->row = 0;
            goto action_effect;
        }
    }
    if (confirm && (row == CONTROLLERS_PAGE || row == ACTION_PORT_1 || row == ACTION_PORT_2)) {
        page->page = row == CONTROLLERS_PAGE ? SHIP_SETTINGS_CONTROLLERS :
            (ShipSettingsPage)(SHIP_SETTINGS_ACTION_PORT_1 + (row == ACTION_PORT_2));
        page->row = 0;
        page->open = true;
        page->pad_choosing = false;
        goto action_effect;
    }
    if (confirm && (row == MAPPINGS_PAGE || row == HOTKEYS_PAGE || row == MENU_CONTROLS_PAGE)) {
        page->page = row == HOTKEYS_PAGE ? SHIP_SETTINGS_HOTKEYS : row == MENU_CONTROLS_PAGE ? SHIP_SETTINGS_MENU_CONTROLS :
            (ShipSettingsPage)(SHIP_SETTINGS_MAP_1 + action_player(section));
        page->row = 0;
        page->map_hold = 0;
        page->map_scroll_fields = 0;
        page->map_hold_release = false;
        goto action_effect;
    }
    if ((section == SHIP_SETTINGS_ACTION_PORT_1 || section == SHIP_SETTINGS_ACTION_PORT_2) &&
        (ship_menu_input(input, 4) || (row == DONE && confirm)))
        page->row = action_player(section);
    if (ship_menu_input(input, 4) || (row == DONE && confirm)) {
        action = SHIP_SETTINGS_BACK;
        if (section == SHIP_SETTINGS_KEYS_1 || section == SHIP_SETTINGS_KEYS_2) page->row = 1;
        effect = 7;
    } else if (confirm && row >= AUDIO_PAGE && row <= LOAD_SAVE) {
        if (row == RECORDS) action = SHIP_SETTINGS_RECORDS;
        else if (row == LOAD_SAVE) action = SHIP_SETTINGS_LOAD_SAVE;
        else {
            static const ShipSettingsPage destinations[] = {
                SHIP_SETTINGS_AUDIO, SHIP_SETTINGS_VIDEO, SHIP_SETTINGS_GAME, SHIP_SETTINGS_MISC,
                SHIP_SETTINGS_PAD_1, SHIP_SETTINGS_PAD_2,
                SHIP_SETTINGS_POSITION, SHIP_SETTINGS_NAME_1, SHIP_SETTINGS_NAME_2,
            };
            page->page = destinations[row - AUDIO_PAGE];
            page->open = true;
            if (ship_settings_name_editor(page, page->page)) {
                ship_text_want(&game->text); /* the window starts typing before the editor's first pass */
                memset(page->name, 0, sizeof page->name);
                page->name_length = 0;
                page->name_character = 2; /* A */
                page->name_exit = false;
            }
            page->row = 0;
            if (page->page == SHIP_SETTINGS_AUDIO) page->music_scroll_fields = 0;
            if (page->page == SHIP_SETTINGS_GAME) page->game_row = 0;
            if (page->page == SHIP_SETTINGS_VIDEO) page->video_row = 0;
        }
        effect = 7;
    } else if (row == KEYBOARD_PAGE && confirm) {
        page->page = player ? SHIP_SETTINGS_KEYS_2 : SHIP_SETTINGS_KEYS_1;
        page->key_button = KEY_BIND_UP;
        page->row = 0;
        effect = 7;
    } else if (confirm && (row == KEY_CAPTURE || row == KEY_RESET)) {
        page->key_command = row == KEY_CAPTURE ? LINK_KEY_CAPTURE : LINK_KEY_RESET;
        effect = 7;
    } else if (ship_menu_input(input, 0) || ship_menu_input(input, 1)) {
        const int step = ship_menu_input(input, 0) ? -1 : 1;
        if (presets) {
            *selection = video_focus(game, paused, *selection, step);
        } else {
            unsigned count = 1;
            for (unsigned i = 0; rows[i] != DONE; ++i)
                count += row_visible(game, section, rows[i], paused);
            if (*selection >= count) *selection = count - 1;
            do {
                *selection = (*selection + count + step) % count;
            } while (row_disabled(values, focused_row(rows, game, section, *selection, paused)));
        }
        if (section == SHIP_SETTINGS_AUDIO) page->music_scroll_fields = 0;
        effect = 22;
    } else {
        if (row == MUSIC_TRACK) {
            if (!ship_game_music_choose(game, input)) return action;
            entry->saved_music_selection = entry->music_selection ? entry->music_selection : 1;
            effect = 6;
            goto play_sound;
        }
        const int direction = ship_menu_input(input, 2) ? -1 : ship_menu_input(input, 3) ? 1 :
                              advance ? 1 : 0;
        const bool accept = row == OFFSET_RESET || row == CONTROL_RESET || row == PRESENTATION ||
            row == REWIND ||
            row == TOUCH_STEERING || row == STARTUP_UPDATES || row == LANGUAGE || row == RUMBLE ||
            (row == OVERLAY && (values->input_devices & LINK_INPUT_OSD_MASK));
        if (row_disabled(values, row) || (!direction && !(accept && confirm))) return action;
        bool host = true;
        if (row >= CONTROL_FIRST) {
            if (!ship_settings_control_step(game, player, (ShipControlOption)(row - CONTROL_FIRST), direction))
                return action;
            host = false;
        } else if (row >= GAME_FIRST) {
            if (!ship_settings_game_step(game, (ShipGameOption)(row - GAME_FIRST), direction)) return action;
            host = false;
        } else switch (row) {
        case PRESET: preset_step(values, direction); break;
        case PRESENTATION: values->flags ^= LINK_SETTINGS_PRESENTATION_ORIGINAL; break;
        case INPUT_DEVICE: {
            const unsigned shift = player * LINK_INPUT_DEVICE_BITS;
            const unsigned old = (values->input_devices >> shift) & LINK_INPUT_DEVICE_MASK;
            const unsigned next = (old + INPUT_DEVICE_COUNT + direction) % INPUT_DEVICE_COUNT;
            values->input_devices = (values->input_devices & ~(LINK_INPUT_DEVICE_MASK << shift)) | (next << shift);
            break;
        }
        case KEY_BUTTON:
            page->key_button = (page->key_button + KEY_BIND_COUNT + direction) % KEY_BIND_COUNT;
            host = false;
            break;
        case WINDOW: values->flags ^= LINK_SETTINGS_FULLSCREEN; break;
        case SCALE:
            if (values->flags & LINK_SETTINGS_VIDEO_V2)
                values->scale = (values->scale + SCALE_MAX - 1 + direction) % SCALE_MAX + 1;
            else
                values->scale = (values->scale + SCALE_RECORDED_MAX + 1 + direction) % (SCALE_RECORDED_MAX + 1);
            break;
        case ASPECT:
            values->aspect = !(values->flags & LINK_SETTINGS_VIDEO_V2) && values->draw_distance
                ? (values->aspect == ASPECT_16_9 ? ASPECT_4_3 : ASPECT_16_9)
                : (values->aspect + ASPECT_OFF + 1 + direction) % (ASPECT_OFF + 1);
            break;
        case MUSIC: values->flags ^= LINK_SETTINGS_MUSIC; break;
        case DITHER: values->dither = (values->dither + COLOUR_TRUE + 1 + direction) % (COLOUR_TRUE + 1); break;
        case RESOLUTION: {
            if (values->video_preset && !(values->flags & LINK_SETTINGS_R_PROJECTION)) {
                const unsigned scale = classic_step_resolution(values->r_resolution, direction);
                if (scale == values->r_resolution) return action;
                values->r_resolution = scale;
                break;
            }
            if (values->r_box_limit && values->r_box > values->r_box_limit / 2) return action;
            values->r_resolution = r_step_resolution(values->r_resolution, values->r_box, values->r_box_limit, direction);
            break;
        }
        case BOX: {
            const unsigned max = values->r_box_limit ? values->r_box_limit / 2 : R_SCALE_MAX;
            const unsigned old = values->r_box;
            values->r_box = old <= max ? (old + max + 1 + direction) % (max + 1)
                                        : direction > 0 ? 0 : max;
            if (values->r_box_limit && values->r_box && values->r_resolution)
                values->r_resolution = r_box_raster(values->r_resolution, values->r_box, values->r_box_limit);
            break;
        }
        case DISTANCE: {
            if (link_video_v3(values->input_devices)) {
                values->draw_distance = values->draw_distance == SCENE_DRAW_ALL ? SCENE_DRAW_ORIGINAL : SCENE_DRAW_ALL;
                break;
            }
            const uint32_t distance = distance_step(values->draw_distance, direction);
            if (distance == values->draw_distance) return action;
            values->draw_distance = distance;
            break;
        }
        case FPS: values->r_fps = (values->r_fps + R_FPS_COUNT + direction) % R_FPS_COUNT; break;
        case VSYNC:
            values->flags ^= LINK_SETTINGS_R_VSYNC_OFF;
            break;
        case ADAPTER: {
            const unsigned count = page->adapters.count;
            if (count < 2) return action;
            const unsigned current = page->adapters.selected < count ? page->adapters.selected : 0;
            const unsigned next = (current + count + direction) % count;
            page->adapters.selected = next;
            page->adapter_edit = next;
            page->adapter_scroll_fields = 0;
            host = false;
            break;
        }
        case SIM_RATE: {
            const unsigned steps = (values->flags & LINK_SETTINGS_SIM_MASK) >> LINK_SETTINGS_SIM_SHIFT;
            /* 1 is reserved for old recordings, not a second live PAL mode. */
            unsigned next = (steps + LINK_RACE_MAX_STEPS + 1 + direction) % (LINK_RACE_MAX_STEPS + 1);
            if (next == 1) next = direction > 0 ? 2 : 0;
            values->flags = (values->flags & ~LINK_SETTINGS_SIM_MASK) | (next << LINK_SETTINGS_SIM_SHIFT);
            break;
        }
        case INPUT_LAG: values->flags ^= LINK_SETTINGS_INPUT_LAG_ORIGINAL; break;
        case TOUCH_OVERLAY: {
            const unsigned next = (link_touch_overlay(values->input_devices) + TOUCH_OVERLAY_COUNT + direction)
                % TOUCH_OVERLAY_COUNT;
            values->input_devices = (values->input_devices & ~LINK_INPUT_TOUCH_POLICY) | (next << LINK_INPUT_TOUCH_SHIFT);
            break;
        }
        case TOUCH_STEERING: values->input_devices ^= LINK_INPUT_TOUCH_DIGITAL; break;
        case OVERLAY:
            if (values->input_devices & LINK_INPUT_OSD_MASK) {
                link_set_osd_mode(values, osd_cycle(link_osd_mode(values), direction ? direction : 1));
            } else values->flags ^= LINK_SETTINGS_OVERLAY;
            break;
        case TURBO: values->flags ^= LINK_SETTINGS_TURBO; break;
        case AUTO_RECORD:
            if (values->flags & LINK_SETTINGS_NO_AUTO_RECORD) return action;
            if ((values->input_devices & (LINK_INPUT_MAPPINGS | LINK_INPUT_RECORDING_MODES)) ==
                (LINK_INPUT_MAPPINGS | LINK_INPUT_RECORDING_MODES)) {
                unsigned mode = values->input_devices & LINK_INPUT_RECORDING_OFF ? 2 :
                                !!(values->flags & LINK_SETTINGS_AUTO_RECORD);
                mode = (mode + 3 + (direction ? direction : 1)) % 3;
                values->input_devices = (values->input_devices & ~LINK_INPUT_RECORDING_OFF) |
                    (mode == 2 ? LINK_INPUT_RECORDING_OFF : 0);
                values->flags = (values->flags & ~LINK_SETTINGS_AUTO_RECORD) |
                    (mode == 1 ? LINK_SETTINGS_AUTO_RECORD : 0);
                break;
            }
            values->flags ^= LINK_SETTINGS_AUTO_RECORD;
            break;
        case REWIND:
            values->rewind_mode = values->rewind_mode == LINK_REWIND_ON ? LINK_REWIND_OFF : LINK_REWIND_ON;
            break;
        case SKIP_MOVIES: values->flags ^= LINK_SETTINGS_SKIP_MOVIES; break;
        case STARTUP_UPDATES: values->flags ^= LINK_SETTINGS_STARTUP_UPDATES; break;
        case LANGUAGE: ship_game_step_language(game, direction ? direction : 1, paused); break;
        case ANALOG_AIRBRAKES: case ADAPTIVE_AIRBRAKES: {
            const unsigned port = section == SHIP_SETTINGS_ACTION_PORT_2;
            unsigned brakes = link_settings_brakes(values, port);
            if (row == ANALOG_AIRBRAKES) brakes ^= LINK_BRAKE_ANALOG;
            else {
                const unsigned mode = (brakes >> LINK_BRAKE_FEEDBACK_SHIFT) + 3 + direction;
                brakes = (brakes & LINK_BRAKE_ANALOG) | ((mode % 3) << LINK_BRAKE_FEEDBACK_SHIFT);
            }
            if (values->input_devices & LINK_INPUT_PLAYER_BRAKES) {
                const unsigned shift = link_brake_shift(port);
                values->input_devices = (values->input_devices & ~((uint32_t)LINK_BRAKE_OPTIONS_MASK << shift)) |
                    (brakes << shift);
            } else {
                values->flags = (values->flags & ~(LINK_SETTINGS_ANALOG_AIRBRAKES | LINK_SETTINGS_ADAPTIVE_MASK)) |
                    ((brakes & LINK_BRAKE_ANALOG) ? LINK_SETTINGS_ANALOG_AIRBRAKES : 0) |
                    ((brakes >> LINK_BRAKE_FEEDBACK_SHIFT) << LINK_SETTINGS_ADAPTIVE_SHIFT);
            }
            break;
        }
        case RUMBLE: {
            const unsigned port = action_player(section);
            const bool on = (page->input_menu.port_features & (LINK_PORT_RUMBLE_ON << port)) != 0;
            page->input_command = (LinkInputCommand){.op = LINK_RUMBLE_SET, .port = port, .value = !on};
            host = false;
            break;
        }
        case SPLIT_LAYOUT: entry->split_vertical = !entry->split_vertical; host = false; break;
        case RACE_ASPECT: entry->widescreen = !entry->widescreen; host = false; break;
        case OFFSET_X:
            if ((direction < 0 && entry->display_offset_x <= 0) ||
                (direction > 0 && entry->display_offset_x >= 32)) return action;
            entry->display_offset_x += direction;
            host = false;
            break;
        case OFFSET_Y:
            if ((direction < 0 && entry->display_offset_y <= 2) ||
                (direction > 0 && entry->display_offset_y >= 34)) return action;
            entry->display_offset_y += direction;
            host = false;
            break;
        case OFFSET_RESET:
            entry->display_offset_x = 16;
            entry->display_offset_y = 18;
            if (!paused) {
                entry->split_vertical = 1;
                entry->widescreen = 0;
            }
            host = false;
            break;
        case CONTROL_RESET:
            ship_settings_control_reset(game, player);
            host = false;
            break;
        case NAME_COLUMN: {
            char name[9];
            memcpy(name, ship_settings_name_value(game, player), sizeof name);
            if (!ship_settings_name_step(name, *selection, direction)) return action;
            ship_settings_name_set(game, player, name);
            host = false;
            break;
        }
        case MUSIC_VOLUME:
            entry->music_volume = (int16_t)audio_level(entry->music_volume, direction);
            ship_sound_cd_volume(&game->sound, (uint8_t)(entry->music_volume * 255 / 100));
            host = false;
            break;
        case SFX_VOLUME:
            entry->sfx_volume = (int16_t)audio_level(entry->sfx_volume, direction);
            ship_sound_master_volume(&game->sound, (uint8_t)entry->sfx_volume, (uint8_t)entry->sfx_volume);
            host = false;
            break;
        case AUDIO_MODE:
            entry->mono_audio = !entry->mono_audio;
            game->sound_mode = entry->mono_audio ? 1 : 2;
            ship_sound_output_mode(&game->sound, game->sound_mode, (ShipSoundExternal){0});
            host = false;
            break;
        default: return action;
        }
        if (host) page->changed = true;
        effect = 6;
    }
    goto play_sound;

action_effect:
    effect = 7;
play_sound:
    ship_sound_effect_play(&game->sound, &game->spatial, effect, 255, 15, 15, 256, (ShipSoundPhase){0, 0});
    return action;
}

/* The menu has room for a short value: drop a driver's parenthesised suffix
 * and use the retail font's uppercase. */
static const char *adapter_display_name(const LinkAdapters *adapters, char *out, size_t cap)
{
    if (!adapters->count || adapters->selected >= adapters->count) return NULL;
    const char *name = adapters->names[adapters->selected];
    const char *cut = strstr(name, " (");
    if (!cut) cut = strstr(name, " [");
    const int length = cut ? (int)(cut - name) : (int)strlen(name);
    snprintf(out, cap, "%.*s", length, name);
    for (size_t i = 0; out[i]; i++) out[i] = (char)toupper((unsigned char)out[i]);
    return out;
}

static const char *settings_value(const ShipGame *game, unsigned row, unsigned brake_port, char number[32])
{
    const unsigned language = game->display_mode;
    static const char *const aspects[] = {"4:3", "16:9"};
    static const char *const fps[] = {NULL, "PAL", "60", "120", "144", "240", NULL, "30"}; /* (30: local RG DS Plus patch) */
    const LinkSettings *v = &game->port_settings.values;
    const RosterEntry *entry = &game->entry;
    const bool video_v2 = (v->flags & LINK_SETTINGS_VIDEO_V2) != 0;
    switch (row) {
    case PRESET: {
        static const ShipPortText names[] = {
            [VIDEO_CLASSIC] = PORT_CLASSIC, [VIDEO_IMPROVED] = PORT_IMPROVED, [VIDEO_MODERN] = PORT_MODERN,
            [VIDEO_REMASTERED] = PORT_REMASTERED, [VIDEO_RIDICULOUS] = PORT_RIDICULOUS, [VIDEO_CUSTOM] = PORT_CUSTOM,
        };
        const unsigned preset = v->video_preset & ~VIDEO_HAS_CUSTOM;
        return ship_port_text(language, names[preset]);
    }
    case PRESENTATION:
        if (!(v->flags & LINK_SETTINGS_PRESENTATION_ORIGINAL)) return ship_port_text(language, PORT_REMASTERED);
        return ship_port_text(language, v->video_preset ? PORT_CLASSIC : PORT_ORIGINAL);
    case WINDOW:
        if (v->video_preset) return ship_port_text(language, v->flags & LINK_SETTINGS_FULLSCREEN ? PORT_ON : PORT_OFF);
        return ship_port_text(language, v->flags & LINK_SETTINGS_FULLSCREEN ? PORT_FULLSCREEN : PORT_WINDOWED);
    case SCALE:
        if (!v->scale) return ship_port_text(language, PORT_FREE);
        snprintf(number, 16, "%uX", v->scale);
        return number;
    case ASPECT:
        if (v->aspect == ASPECT_OFF) {
            if (video_v2) return ship_port_text(language, PORT_AUTO);
            return v->draw_distance ? aspects[ASPECT_4_3] : ship_port_text(language, PORT_STRETCH);
        }
        return aspects[v->aspect];
    case MUSIC: return ship_port_text(language, v->flags & LINK_SETTINGS_MUSIC ? PORT_ON : PORT_OFF);
    case DITHER: {
        static const ShipPortText old[] = {PORT_NO_DITHER, PORT_DITHER, PORT_RGB};
        static const ShipPortText colors[] = {PORT_BITS_16, PORT_BITS_DITHER, PORT_BITS_32};
        return ship_port_text(language, (video_v2 ? colors : old)[v->dither]);
    }
    case RESOLUTION: {
        if (!v->r_resolution) return ship_port_text(language, PORT_AUTO);
        unsigned raster = v->r_resolution;
        if (v->r_box && v->r_box <= v->r_box_limit / 2)
            raster = r_box_raster(raster, v->r_box, v->r_box_limit);
        snprintf(number, 16, "%uX", raster);
        return number;
    }
    case BOX:
        if (!v->r_box) return ship_port_text(language, PORT_OFF);
        if (v->r_box_limit && v->r_box > v->r_box_limit / 2) {
            snprintf(number, 32, "%uX %s", v->r_box, ship_port_text(language, PORT_NA));
        } else snprintf(number, 32, "%uX", v->r_box);
        return number;
    case DISTANCE:
        if (v->draw_distance == SCENE_DRAW_ORIGINAL) return ship_port_text(language, PORT_ORIGINAL);
        if (v->draw_distance == SCENE_DRAW_ALL)
            return ship_port_text(language, link_video_v3(v->input_devices) ? PORT_FULL : PORT_ALL);
        snprintf(number, 16, "%u", v->draw_distance);
        return number;
    case FPS:
        if (!v->r_fps) return ship_port_text(language, PORT_DISPLAY);
        if (v->r_fps == R_FPS_UNCAPPED) return ship_port_text(language, PORT_UNCAPPED);
        return fps[v->r_fps];
    case VSYNC: return ship_port_text(language, !R_VSYNC_REQUIRED && (v->flags & LINK_SETTINGS_R_VSYNC_OFF) ? PORT_OFF : PORT_ON);
    case SIM_RATE: {
        const unsigned steps = (v->flags & LINK_SETTINGS_SIM_MASK) >> LINK_SETTINGS_SIM_SHIFT;
        if (steps <= 1) return ship_port_text(language, PORT_STOCK_PAL);
        snprintf(number, 16, "PAL %uX", steps);
        return number;
    }
    case INPUT_LAG:
        return ship_port_text(language, v->flags & LINK_SETTINGS_INPUT_LAG_ORIGINAL ? PORT_LAG_ORIGINAL : PORT_REDUCED);
    case OVERLAY: {
        static const ShipPortText modes[OSD_MODES] = {
            [OSD_OFF] = PORT_OFF, [OSD_CURRENT] = PORT_CONFIG, [OSD_FPS] = PORT_FPS,
            [OSD_GRAPH] = PORT_GRAPH, [OSD_FULL] = PORT_DETAILED,
        };
        if (v->input_devices & LINK_INPUT_OSD_MASK) return ship_port_text(language, modes[link_osd_mode(v)]);
        return ship_port_text(language, v->flags & LINK_SETTINGS_OVERLAY ? PORT_ON : PORT_OFF);
    }
    case TOUCH_OVERLAY: {
        static const ShipPortText modes[] = {PORT_AUTO, PORT_ON, PORT_OFF};
        return ship_port_text(language, modes[link_touch_overlay(v->input_devices)]);
    }
    case TOUCH_STEERING: return ship_port_text(language, v->input_devices & LINK_INPUT_TOUCH_DIGITAL ? PORT_DIGITAL : PORT_ANALOG);
    case TURBO: return ship_port_text(language, v->flags & LINK_SETTINGS_TURBO ? PORT_ON : PORT_OFF);
    case AUTO_RECORD:
        if (v->flags & LINK_SETTINGS_NO_AUTO_RECORD) return ship_port_text(language, PORT_UNAVAILABLE);
        if ((v->input_devices & (LINK_INPUT_MAPPINGS | LINK_INPUT_RECORDING_MODES)) ==
            (LINK_INPUT_MAPPINGS | LINK_INPUT_RECORDING_MODES))
            return ship_port_text(language, v->input_devices & LINK_INPUT_RECORDING_OFF ? PORT_OFF :
                                  v->flags & LINK_SETTINGS_AUTO_RECORD ? PORT_AUTOSAVED : PORT_ENABLED);
        return ship_port_text(language, v->flags & LINK_SETTINGS_AUTO_RECORD ? PORT_ON : PORT_OFF);
    case REWIND: return ship_port_text(language, v->rewind_mode == LINK_REWIND_ON ? PORT_ON : PORT_OFF);
    case SKIP_MOVIES: return ship_port_text(language, v->flags & LINK_SETTINGS_SKIP_MOVIES ? PORT_ON : PORT_OFF);
    case STARTUP_UPDATES: return ship_port_text(language, v->flags & LINK_SETTINGS_STARTUP_UPDATES ? PORT_ON : PORT_OFF);
    case LANGUAGE: return ship_port_text(language, PORT_LANGUAGE_NAME);
    case ANALOG_AIRBRAKES: return ship_port_text(language, link_settings_brakes(v, brake_port) & LINK_BRAKE_ANALOG ? PORT_ON : PORT_OFF);
    case ADAPTIVE_AIRBRAKES: {
        static const ShipPortText modes[] = {PORT_OFF, PORT_LIGHT, PORT_STRONG, PORT_OFF};
        const unsigned feedback = link_settings_brakes(v, brake_port) >> LINK_BRAKE_FEEDBACK_SHIFT;
        return ship_port_text(language, modes[feedback]);
    }
    case RUMBLE:
        return ship_port_text(language, game->port_settings.input_menu.port_features & (LINK_PORT_RUMBLE_ON << brake_port)
                                        ? PORT_ON : PORT_OFF);
    case MUSIC_VOLUME: case SFX_VOLUME:
        snprintf(number, 16, "%d", row == MUSIC_VOLUME ? entry->music_volume : entry->sfx_volume);
        return number;
    case AUDIO_MODE: return message(game, entry->mono_audio ? 151 : 150);
    case MUSIC_TRACK: {
        const unsigned track = ship_game_music_selected(game);
        if (!game->playlist.count) return ship_port_text(language, PORT_NO_TRACKS);
        if (!track && ship_music_track(&game->playlist, game->music_folder)) return ship_port_text(language, PORT_RANDOM_FOLDER);
        if (track <= 1 || track > game->playlist.count + 1) return ship_port_text(language, PORT_RANDOM_GLOBAL);
        return NULL;
    }
    case SPLIT_LAYOUT: return message(game, entry->split_vertical ? 154 : 153);
    case RACE_ASPECT: return aspects[entry->widescreen != 0];
    case OFFSET_X: case OFFSET_Y:
        snprintf(number, 16, "%d", row == OFFSET_X ? entry->display_offset_x - 16 : entry->display_offset_y - 18);
        return number;
    case NAME_1: case NAME_2: return ship_settings_name_value(game, row - NAME_1);
    default: return NULL;
    }
}

/* The capture's conflict prompt: the captured input, the question and NO/YES. */
static void conflict_draw(const ShipGame *game, ShipExtendedTextRenderer *text, const ShipMenuText *small,
                          int x, int y, int color, int shade)
{
    const ShipPortSettings *page = &game->port_settings;
    const char *candidate = page->input_menu.candidate;
    const int face = ship_text_face_button(candidate);
    if (face >= 0) ship_text_extended(text, 0x44 + face, x, y + 18, 8, 0x81, color);
    else ship_text_extended_string(text, (const uint8_t *)candidate, x, y + 18, 8, color, shade);
    const unsigned language = game->display_mode;
    const char *no = ship_port_text(language, PORT_NO);
    const char *yes = ship_port_text(language, PORT_YES);
    const char *prompt = ship_port_text(language, PORT_INPUT_CONFLICT);
    ship_text_extended_string(text, (const uint8_t *)prompt, x, y + 36, 8, color, shade);
    if (small) {
        ship_text_pause_small(small->text, (const uint8_t *)no, x, y + 54,
                              page->bind_yes ? SHIP_PAUSE_TEXT_NORMAL : SHIP_PAUSE_TEXT_SELECTED);
        ship_text_pause_small(small->text, (const uint8_t *)yes, x + 48, y + 54,
                              page->bind_yes ? SHIP_PAUSE_TEXT_SELECTED : SHIP_PAUSE_TEXT_NORMAL);
    } else {
        ship_text_extended_string(text, (const uint8_t *)no, x, y + 54, 8, page->bind_yes ? 8 : 7, shade);
        ship_text_extended_string(text, (const uint8_t *)yes, x + 48, y + 54, 8, page->bind_yes ? 7 : 8, shade);
    }
}

static void binding_draw(const ShipGame *game, ShipSettingsPage section, ShipExtendedTextRenderer *text,
                         const ShipMenuText *pause, int y)
{
    const ShipPortSettings *page = &game->port_settings;
    const unsigned language = game->display_mode;
    const unsigned port = action_player(section), kind = action_kind(section);
    const LinkInputMenu *menu = &page->input_menu;
    const int x = pause ? pause->columns[0] : 40;
    const int shade = game->text_shade;
    const bool control_setup = (page->values.input_devices & LINK_INPUT_CONTROL_SETUP) != 0;
    const bool device_labels = (page->values.input_devices & LINK_INPUT_DEVICE_LABELS) != 0;
    const bool paired = page->values.input_devices & LINK_INPUT_PAIRED_AXES;
    const unsigned extra = binding_extra_rows(page, kind);
    const unsigned target = binding_target(port, kind, page->row, extra).kind;
    const bool active = menu->status && menu->port == port && menu->kind == target;
    if (active) {
        const int prompt_color = pause && device_labels ? 7 : 8;
        const char *action = binding_action_label(target, menu->action, control_setup, paired, language);
        ship_text_extended_string(text, (const uint8_t *)action, x, y, 8,
                                  prompt_color, shade);
        if (menu->status == LINK_CAPTURE_CONFLICT) {
            conflict_draw(game, text, pause && device_labels ? pause : NULL, x, y, prompt_color, shade);
        } else {
            const ShipPortText instruction = target == LINK_BIND_STICK ?
                (!paired ? PORT_INPUT_STICK_RIGHT : menu->action == RACE_DOWN ?
                 PORT_INPUT_STICK_VERTICAL : PORT_INPUT_STICK_HORIZONTAL) :
                target == LINK_BIND_GAMEPAD ? PORT_INPUT_BUTTON_OR_AXIS :
                target == LINK_BIND_KEY ? PORT_INPUT_PRESS_KEY : target == LINK_BIND_AXIS ?
                PORT_INPUT_MOVE_AXIS : PORT_INPUT_PRESS_BUTTON;
            const char *prompt = ship_port_text(language, instruction);
            ship_text_extended_string(text, (const uint8_t *)prompt, x, y + 18, 8, prompt_color, shade);
            char cancel_hint[LINK_INPUT_LABEL + 32];
            const char *cancel;
            if (kind != LINK_BIND_KEY) cancel = ship_port_text(language, PORT_INPUT_CANCEL_BACKSPACE);
            else if (!device_labels) cancel = ship_port_text(language, PORT_INPUT_CANCEL_GAMEPAD);
            else if (!menu->cancel[port][0]) cancel = ship_port_text(language, PORT_INPUT_CANCEL_ESC);
            else {
                snprintf(cancel_hint, sizeof cancel_hint, ship_port_text(language, PORT_INPUT_CANCEL_CUSTOM),
                         menu->cancel[port]);
                cancel = cancel_hint;
            }
            ship_text_extended_string(text, (const uint8_t *)cancel, x, y + 36, 8, prompt_color, shade);
        }
        return;
    }
    const unsigned selection = page->row;
    const unsigned visible = control_setup ? BIND_ROWS + extra : LEGACY_BIND_VISIBLE;
    const unsigned first = selection < visible ? 0 : selection - visible + 1;
    const int dy = pause ? (extra ? 9 : control_setup ? 10 : 11) : (control_setup ? 8 : 9);
    if (control_setup) y -= pause ? 8 : 4;
    ShipTextRow rows[BIND_ROWS + BIND_SEPARATE_PITCH_AND_STEERING];
    const char *unassigned = ship_port_text(language, PORT_UNASSIGNED);
    for (unsigned i = first; i < first + visible; i++, y += dy) {
        if (!pause || game->host->frame.pause_menu) {
            const unsigned view = (pause ? SHIP_MENU_PAUSE_SETTINGS : SHIP_MENU_SETTINGS) + section;
            const int top = pause ? pause->rows[0] + 33 : 89;
            const int stride = paired ? ((pause ? 216 : 210) - top) / (int)visible : dy;
            ship_menu_target(view | (visible < BIND_ROWS + extra ? LINK_MENU_SCROLLABLE : 0),
                             i, x, paired ? top + (int)(i - first) * stride : y, 490 - x, stride);
        }
        const LinkInputCommand row = binding_target(port, kind, i, extra);
        const char *label, *value = NULL;
        if (i == BIND_DONE_ROW + extra) label = message(game, 219);
        else if (i == BIND_RESET_ROW + extra) label = ship_port_text(language, PORT_INPUT_RESET_DEFAULTS);
        else {
            const unsigned a = row.value;
            label = binding_action_label(row.kind, a, control_setup, paired, language);
            const char *axis = menu->axis_labels[port][a];
            value = row.kind == LINK_BIND_AXIS || row.kind == LINK_BIND_STICK ||
                (row.kind == LINK_BIND_GAMEPAD && strcmp(axis, "UNASSIGNED")) ?
                axis : menu->labels[port][kind][a];
            if (!strcmp(value, "UNASSIGNED")) value = unassigned;
        }
        if (paired) {
            rows[i - first] = (ShipTextRow){label, value, i == selection};
        } else if (pause) {
            const ShipPauseTextStyle style = i == selection ? SHIP_PAUSE_TEXT_SELECTED : SHIP_PAUSE_TEXT_NORMAL;
            ship_text_pause_small(pause->text, (const uint8_t *)label, x, y, style);
            if (value) ship_text_pause_small(pause->text, (const uint8_t *)value, 280, y, style);
        } else {
            const int color = i == selection ? 7 : 8;
            ship_text_extended_string(text, (const uint8_t *)label, x, y, 8, color, shade);
            if (value) ship_text_extended_string(text, (const uint8_t *)value, 280, y, 8, color, shade);
        }
    }
    if (paired) ship_text_fit_rows(pause ? pause->text : &text->base, NULL, rows, visible, NULL, 0, visible,
                                  x, pause ? pause->rows[0] + 33 : 89, 490, pause ? 216 : 210, !pause);
    char clear_hint[LINK_INPUT_LABEL + 48];
    const char *hint;
    if (kind != LINK_BIND_KEY && menu->active[port] < LINK_PAD_FIRST)
        hint = ship_port_text(language, PORT_INPUT_NO_GAMEPAD);
    else if (!device_labels) hint = ship_port_text(language, PORT_INPUT_CLEAR_SQUARE);
    else if (!menu->clear[port][0]) hint = ship_port_text(language, PORT_INPUT_CLEAR_KEY);
    else {
        snprintf(clear_hint, sizeof clear_hint, ship_port_text(language, PORT_INPUT_CLEAR_CUSTOM), menu->clear[port]);
        hint = clear_hint;
    }
    ship_text_extended_string(text, (const uint8_t *)hint, pause ? x : paired ? 111 : 107,
                              paired && pause ? 225 : 213, 8, pause ? 7 : 8, shade);
}

static void map_draw(const ShipGame *game, ShipSettingsPage section, ShipExtendedTextRenderer *text,
                     const ShipMenuText *pause, int y)
{
    const ShipPortSettings *page = &game->port_settings;
    const unsigned language = game->display_mode;
    const LinkInputMenu *menu = &page->input_menu;
    const unsigned map = section - SHIP_SETTINGS_MAP_1, count = map_count(map, page);
    const int x = pause ? pause->columns[0] : 40, shade = game->text_shade, color = pause ? 7 : 8;
    ShipTextRenderer *fit = pause ? pause->text : &text->base;
    if (menu->status && menu->port == map && menu->kind == LINK_BIND_MAP) {
        const char *label = menu->action < count ? map_label(map, menu->action, page->values.input_devices, language) : "";
        ship_text_extended_string(text, (const uint8_t *)label, x, y, 8, color, shade);
        if (menu->status == LINK_CAPTURE_CONFLICT) {
            conflict_draw(game, text, pause, x, y, color, shade);
            return;
        }
        const bool stick = map <= LINK_MAP_PLAYER_2 && menu->action >= LINK_MAP_PITCH;
        const char *prompt = ship_port_text(language, stick ? PORT_INPUT_MAP_STICK : PORT_INPUT_MAP_BUTTON);
        ship_text_extended_string(text, (const uint8_t *)prompt, x, y + 18, 8, color, shade);
        char cancel[24];
        snprintf(cancel, sizeof cancel, "%s - %u", ship_port_text(language, PORT_INPUT_MAP_CANCEL),
                 (unsigned)menu->capture_seconds);
        ship_text_extended_string(text, (const uint8_t *)cancel, x, y + 36, 8, color, shade);
        return;
    }
    const unsigned total = count + 2, selection = page->row < total ? page->row : total - 1;
    const unsigned first = selection < MAP_VISIBLE ? 0 : selection - MAP_VISIBLE + 1;
    ShipTextRow rows[MAP_ROWS];
    char values[MAP_ROWS][MAP_TEXT];
    const char *unassigned = ship_port_text(language, PORT_UNASSIGNED);
    for (unsigned row = 0; row < count; ++row) {
        const unsigned action = map_action(map, row);
        const char *label = map_label(map, action, page->values.input_devices, language);
        rows[row] = (ShipTextRow){label,
            map_join(menu, map, action, values[row]) ? values[row] : unassigned, row == selection};
    }
    rows[count] = (ShipTextRow){ship_port_text(language, PORT_INPUT_RESET_DEFAULTS), NULL, selection == count};
    rows[count + 1] = (ShipTextRow){message(game, 219), NULL, selection == count + 1};
    const int top = pause ? pause->rows[0] + 33 : 89, bottom = pause ? 211 : 200;
    ship_text_fit_rows(fit, text, rows, total, map == LINK_MAP_MENU ? &page->map_scroll_fields : NULL,
                       first, MAP_VISIBLE, x, top, 490, bottom, !pause);
    if (!pause || game->host->frame.pause_menu) {
        const unsigned view = (pause ? SHIP_MENU_PAUSE_SETTINGS : SHIP_MENU_SETTINGS) + section;
        const int stride = (bottom - top) / MAP_VISIBLE;
        for (unsigned i = first; i < total && i < first + MAP_VISIBLE; ++i)
            ship_menu_target(view | (total > MAP_VISIBLE ? LINK_MENU_SCROLLABLE : 0),
                             i, x, top + (int)(i - first) * stride, 490 - x, stride);
    }
    if (selection >= count) return;
    /* How to delete the focused action's newest mapping. */
    const unsigned action = map_action(map, selection);
    unsigned used = 0;
    for (unsigned slot = 0; slot < LINK_MAP_SLOTS; ++slot) used += menu->map_labels[map][action][slot][0] != 0;
    const char *remove = used ? map_delete_label(menu) : NULL;
    if (!remove) return;
    const int hint_x = pause ? x : 111, hint_y = pause ? 225 : 213;
    const int face = ship_text_face_button(remove);
    const char *hold = ship_port_text(language, PORT_INPUT_HOLD);
    const char *clear = ship_port_text(language, PORT_INPUT_TO_CLEAR);
    if (face >= 0) {
        const int width = ship_text_extended_string(text, (const uint8_t *)hold, hint_x, hint_y, 8, color, shade);
        ship_text_extended_button(text, game->host->fonts.layouts.widths[2], (const uint8_t *)clear,
                                  hint_x + width + 12, hint_y, face, color, shade);
        return;
    }
    char hint[32 + LINK_INPUT_LABEL];
    snprintf(hint, sizeof hint, "%s %.*s %s", hold, (int)LINK_INPUT_LABEL, remove, clear);
    ship_text_extended_string(text, (const uint8_t *)hint, hint_x, hint_y, 8, color, shade);
}

/* The mappings page's frame: the folder path, then one window of rows. The selected row's long
 * name scrolls like the music track; the path keeps its end in view. */
static void music_picker_draw(const ShipGame *game, ShipExtendedTextRenderer *text, const ShipMenuText *pause)
{
    const ShipPortSettings *page = &game->port_settings;
    const unsigned language = game->display_mode;
    const LinkMusicPicker *picker = &page->music_picker;
    ShipTextRenderer *fit = pause ? pause->text : &text->base;
    const int x = pause ? pause->columns[0] : 40, right = 490, top = pause ? pause->rows[0] + 33 : 89;
    const int stride = ((pause ? 211 : 200) - top) / (LINK_MUSIC_PICK_ROWS + 1);
    const int height = stride < 16 ? stride : 16;
    int path_right = right;
    if (picker->count > LINK_MUSIC_PICK_ROWS) {
        char position[24];
        snprintf(position, sizeof position, "%u/%u", (unsigned)picker->selected + 1, (unsigned)picker->count);
        const int width = ship_text_pause_width(fit, position, height);
        ship_text_pause_clip(fit, position, right - width, top, right, height, SHIP_PAUSE_TEXT_DISABLED, !pause, 0);
        path_right -= width + 14;
    }
    const char *path = picker->folder;
    const bool reading = picker->count == 1 && !strcmp(path, ship_port_text(2, PORT_READING));
    if (reading) path = ship_port_text(language, PORT_READING);
    else if (picker->choosing == 2) path = ship_port_text(language, PORT_SOURCE);
    for (int over = ship_text_pause_width(fit, path, height) - (path_right - x); over > 0 && *path; ++path)
        over -= ship_text_pause_width(fit, (const char[]){*path, '\0'}, height);
    ship_text_pause_clip(fit, path, x, top, path_right, height, SHIP_PAUSE_TEXT_DISABLED, !pause, 0);
    const unsigned view = (pause ? SHIP_MENU_PAUSE_MUSIC_PICKER : SHIP_MENU_MUSIC_PICKER) |
                          (picker->count > LINK_MUSIC_PICK_ROWS ? LINK_MENU_SCROLLABLE : 0);
    for (unsigned i = 0; i < LINK_MUSIC_PICK_ROWS && picker->first + i < picker->count; ++i) {
        const int y = top + (int)(i + 1) * stride;
        const char *label = picker->label[i];
        /* The picker protocol also carries real paths. Translate only its action rows. */
        const unsigned row = picker->first + i;
        ShipPortText action = PORT_NONE_SELECTED;
        if (reading || (picker->choosing && row + 1 == picker->count)) action = PORT_BACK;
        else if (picker->choosing) {
            if (picker->removing) action = picker->removing == LINK_MUSIC_REMOVE_COPY ? PORT_DELETE_FILES : PORT_UNLINK;
            else if (picker->choosing == 2) action = row ? PORT_COPY_ZIP : PORT_MUSIC_FOLDER;
            else action = row ? PORT_PLAY_IN_PLACE : PORT_COPY;
        } else if (row < 2 && !strcmp(label, ship_port_text(2, PORT_USE_FOLDER))) action = PORT_USE_FOLDER;
        else if (row == 1 && !strcmp(label, ship_port_text(2, PORT_REMOVE_FOLDER))) action = PORT_REMOVE_FOLDER;
        if (action) label = ship_port_text(language, action);
        const bool selected = picker->first + i == picker->selected;
        const unsigned fields = selected ? page->music_picker_fields : 0;
        const int offset = fields <= 60 ? 0 :
            ship_text_marquee_offset(ship_text_pause_width(fit, label, height) - (right - x), fields);
        ship_text_pause_clip(fit, label, x, y, right, height,
                             selected ? SHIP_PAUSE_TEXT_SELECTED : SHIP_PAUSE_TEXT_NORMAL, !pause, offset);
        if (!pause || game->host->frame.pause_menu) ship_menu_target(view, i, x, y, right - x, stride);
    }
}

void ship_port_settings_draw(const ShipGame *game, ShipSettingsPage section,
                             ShipExtendedTextRenderer *text, const ShipMenuText *pause)
{
    const ShipPortSettings *page = &game->port_settings;
    const unsigned language = game->display_mode;
    const int shade = game->text_shade;
    const bool legacy = section == SHIP_SETTINGS_LEGACY;
    const LinkSettings *values = &page->values;
    const bool video_v2 = (values->flags & LINK_SETTINGS_VIDEO_V2) != 0;
    const uint8_t *rows = settings_rows(section, values);
    const bool presets = rows == preset_video_rows;
    const unsigned selection = settings_selection(game, section, pause != NULL);
    static const ShipPortText labels[DONE + 1] = {
        [PRESET] = PORT_PRESET, [PRESENTATION] = PORT_RENDERER, [WINDOW] = PORT_FULLSCREEN,
        [SCALE] = PORT_SCALE, [ASPECT] = PORT_ASPECT, [MUSIC] = PORT_MUSIC, [DITHER] = PORT_COLOR,
        [RESOLUTION] = PORT_RESOLUTION, [BOX] = PORT_DOWNSAMPLE, [DISTANCE] = PORT_DISTANCE,
        [FPS] = PORT_FPS_LIMIT, [VSYNC] = PORT_VSYNC, [ADAPTER] = PORT_ADAPTER,
        [SIM_RATE] = PORT_SIM_RATE, [INPUT_LAG] = PORT_INPUT_LAG, [TURBO] = PORT_TURBO,
        [OVERLAY] = PORT_OSD, [TOUCH_OVERLAY] = PORT_TOUCH_OVERLAY, [TOUCH_STEERING] = PORT_TOUCH_STEERING,
        [REWIND] = PORT_INPUT_REWIND,
        [AUTO_RECORD] = PORT_RECORDING, [SKIP_MOVIES] = PORT_SKIP_MOVIES, [STARTUP_UPDATES] = PORT_STARTUP_UPDATES,
        [LANGUAGE] = PORT_LANGUAGE,
        [ANALOG_AIRBRAKES] = PORT_ANALOG_BRAKES, [ADAPTIVE_AIRBRAKES] = PORT_FEEDBACK,
        [RUMBLE] = PORT_RUMBLE,
        [AUDIO_MODE] = PORT_AUDIO_MODE, [MUSIC_TRACK] = PORT_MUSIC_TRACK,
        [ADD_MUSIC] = PORT_ADD_MUSIC, [REMOVE_MUSIC] = PORT_REMOVE_MUSIC,
        [SPLIT_LAYOUT] = PORT_SPLIT_LAYOUT, [RACE_ASPECT] = PORT_RACE_ASPECT,
        [OFFSET_X] = PORT_OFFSET_X, [OFFSET_Y] = PORT_OFFSET_Y, [OFFSET_RESET] = PORT_RESET_POSITION,
        [ACTION_PORT_1] = PORT_PLAYER_1, [ACTION_PORT_2] = PORT_PLAYER_2,
        [CONTROLLER_CHOICE] = PORT_GAMEPAD, [BIND_KEYS] = PORT_BIND_KEYS, [BIND_AXIS] = PORT_BIND_AXIS,
        [MAPPINGS_PAGE] = PORT_MAPPINGS, [HOTKEYS_PAGE] = PORT_HOTKEYS, [MENU_CONTROLS_PAGE] = PORT_MENU_CONTROLS,
        [INPUT_DEVICE] = PORT_INPUT_DEVICE, [KEYBOARD_PAGE] = PORT_BIND_KEYS, [KEY_BUTTON] = PORT_BUTTON,
        [KEY_CAPTURE] = PORT_KEY, [KEY_RESET] = PORT_RESET_KEYS, [NAME_1] = PORT_NAME_1, [NAME_2] = PORT_NAME_2,
        [DONE] = PORT_BACK,
    };
    const unsigned max = values->r_box_limit;
    const bool name_editor = ship_settings_name_editor(page, section);
    const bool picking_music = section == SHIP_SETTINGS_AUDIO && page->music_picker.count;
    const char *title = picking_music ? ship_port_text(language, page->music_picker.removing ? PORT_REMOVE_MUSIC : PORT_ADD_MUSIC) :
                        name_editor ? message(game, 254) : ship_settings_title(game, section);
    if (pause)
        ship_text_string(pause->text, (const uint8_t *)title, pause->columns[0],
                         pause->rows[0], 15, pause->link_mode, pause->font_override);
    else
        ship_text_extended_string(text, (const uint8_t *)title, 28, presets ? 63 : 65, 16, 11, shade);
    if (picking_music) {
        music_picker_draw(game, text, pause);
        return;
    }

    const bool input_lag = (values->flags & LINK_SETTINGS_INPUT_LAG) != 0;
    int y = pause ? (legacy ? pause->rows[2] - (max ? 17 : values->draw_distance ? 12 : 0) : pause->rows[2]) : 94;
    int dy = legacy ? (pause ? (input_lag ? 11 : max ? 12 : values->draw_distance ? 14 : 16)
                             : (input_lag ? 8 : max ? 9 : 10)) : pause ? 12 : 9;
    if (section >= SHIP_SETTINGS_BIND_KEYS_1 && section <= SHIP_SETTINGS_BIND_AXIS_2) {
        binding_draw(game, section, text, pause, y);
        return;
    }
    if (section >= SHIP_SETTINGS_MAP_1) {
        map_draw(game, section, text, pause, y);
        return;
    }
    /* A nine-row step puts the feet of Д, Ц and Щ directly on the
     * following capitals. Use the console's spacing when it fits. */
    const bool cyrillic = !legacy && !pause && ship_language_script(language) == SHIP_SCRIPT_CYRILLIC;
    if (cyrillic) dy = 11;
    if (presets || cyrillic) {
        int count = 1; /* Back */
        for (unsigned i = 0; rows[i] != DONE; ++i)
            count += row_visible(game, section, rows[i], pause != NULL);
        /* Leave a pixel before the hint. Tighten the gaps first, then move
         * the list up without shrinking the 10px pause or 8px frontend type. */
        const int bottom = pause ? 217 : 212;
        while (dy > (pause ? 10 : 8) && y + count * dy > bottom) --dy;
        if (y + count * dy > bottom) y = bottom - count * dy;
    }
    if (name_editor) {
        const int x = pause ? pause->columns[0] : 40;
        const uint8_t *name = (const uint8_t *)page->name;
        const uint8_t glyph[] = {page->name_character == 1 ? '_' :
            (uint8_t)challenge_alphabet_e[page->name_character], 0};
        const bool erase = page->name_character == NAME_ERASE;
        /* Erase is the retail backspace glyph: '#' in the menu font, as the record-name screen draws it, and
         * control 4 in the extended one (its codes 42..45 are the same four glyphs). */
        if (pause) {
            const int advance = ship_text_string(pause->text, name, x, y, 15, pause->link_mode, pause->font_override);
            if (!page->name_exit) {
                if (erase) ship_text_character(pause->text, '#', x + advance, y, 15);
                else ship_text_string(pause->text, glyph, x + advance, y, 15, pause->link_mode, pause->font_override);
            }
        } else {
            const int advance = ship_text_extended_string(text, name, x, y, 16, 11, shade);
            if (!page->name_exit)
                ship_text_extended_string(text, erase ? (const uint8_t *)"\x04" : glyph, x + advance, y, 16, 11, shade);
        }
        const char *help = message(game, section == SHIP_SETTINGS_NAME_1 ? 251 : 252);
        ship_text_extended_string(text, (const uint8_t *)help, x, y + 25, 8, pause ? 7 : 8, shade);
        const char *exit_label = message(game, 123);
        if (pause)
            ship_text_pause_small(pause->text, (const uint8_t *)exit_label, x, y + 48,
                                  page->name_exit ? SHIP_PAUSE_TEXT_SELECTED : SHIP_PAUSE_TEXT_NORMAL);
        else
            ship_text_extended_string(text, (const uint8_t *)exit_label, x, y + 48, 8, page->name_exit ? 7 : 8, shade);
        return;
    }
    const unsigned player = section == SHIP_SETTINGS_PAD_2 || section == SHIP_SETTINGS_NAME_2;
    const unsigned binding = 1 + page->key_button + (section == SHIP_SETTINGS_KEYS_2) * KEY_BIND_COUNT;
    const char *name = section == SHIP_SETTINGS_NAME_1 || section == SHIP_SETTINGS_NAME_2
        ? ship_settings_name_value(game, player) : NULL;
    const size_t name_length = name ? strlen(name) : 0;
    /* Align values across the page, leaving room for translated labels. */
    const int value_column = legacy ? 256 : section == SHIP_SETTINGS_AUDIO ? 248 :
                             section == SHIP_SETTINGS_MISC ? 328 : presets && !pause ? 232 : 288;
    if (name) {
        if (pause && video_v2)
            ship_text_fit_pause_label(pause->text, name, value_column, y - dy, 490, SHIP_PAUSE_TEXT_NORMAL);
        else
            ship_text_extended_string(text, (const uint8_t *)name, value_column, y - dy, 8, 7, shade);
    }
    unsigned index = 0;
    const char *disc_hint = NULL;
    bool music_folder = false;
    for (unsigned i = 0; ; ++i) {
        const unsigned row = rows[i];
        if (!row_visible(game, section, row, pause != NULL)) continue;
        const bool disabled = row_disabled(values, row);
        const unsigned slot = presets ? i : index;
        const bool selected = (slot == selection || (row == DONE && slot < selection)) && !disabled;
        index++;
        if (selected && row == MUSIC_TRACK && game->playlist.count) music_folder = true;
        char number[32], column[16], character[2] = {0}, adapter[40];
        char controller[32], active_controller[32], automatic[40];
        char song[sizeof(ShipMusicTags) + 4];
        const int row_value_column = row == CONTROLLER_CHOICE ? 236 : value_column;
        const char *label = NULL, *value;
        if (row == DISC_FILES) {
            const unsigned disc = page->input_menu.disc;
            label = ship_port_text(language, PORT_EXTRACT);
            value = NULL;
            if (disc >= LINK_DISC_PROGRESS) {
                label = ship_port_text(language, PORT_EXTRACTING);
                snprintf(number, sizeof number, "%u%%", disc - LINK_DISC_PROGRESS);
                value = number;
                if (selected) disc_hint = ship_port_text(language, PORT_H_STOP_EXTRACT);
            } else if (disc == LINK_DISC_CANCELLING) label = ship_port_text(language, PORT_CANCELLING);
            else if (disc == LINK_DISC_EXTRACTED_NEXT) {
                label = ship_port_text(language, PORT_EXTRACTED);
                if (selected) disc_hint = ship_port_text(language, PORT_H_EXTRACTED);
            } else if (disc == LINK_DISC_CLEANUP_NEXT) {
                label = ship_port_text(language, PORT_CLEANUP_NEXT);
                if (selected) disc_hint = ship_port_text(language, PORT_H_CLEANUP_NEXT);
            } else if (disc == LINK_DISC_EXTRACTED || disc == LINK_DISC_CLEANUP_FAILED) {
                label = ship_port_text(language, page->disc_confirm ? PORT_CONFIRM_CLEANUP : PORT_CLEANUP);
                if (selected && page->disc_confirm) disc_hint = ship_port_text(language, PORT_H_CONFIRM_CLEANUP);
                else if (selected && disc == LINK_DISC_CLEANUP_FAILED) disc_hint = ship_port_text(language, PORT_H_CLEANUP_FAILED);
            } else if (disc == LINK_DISC_EXTRACT_FAILED && selected) disc_hint = ship_port_text(language, PORT_H_EXTRACT_FAILED);
        } else if (row >= CONTROL_FIRST) {
            const ShipControlOption control = (ShipControlOption)(row - CONTROL_FIRST);
            label = ship_settings_control_label(control, language);
            value = ship_settings_control_value(game, player, control, language);
        } else if (row >= GAME_FIRST) {
            const ShipGameOption option = (ShipGameOption)(row - GAME_FIRST);
            label = ship_settings_game_label(option, language);
            value = ship_settings_game_value(game, option);
        } else if (row == NAME_COLUMN) {
            snprintf(column, sizeof column, "%s %u", ship_port_text(language, PORT_CHARACTER), index);
            character[0] = (index <= name_length && name[index - 1] != ' ') ? name[index - 1] : '-';
            label = column;
            value = character;
        } else {
            ShipPortText key = labels[row];
            switch (row) {
            case ASPECT: if (!video_v2 && values->draw_distance) key = PORT_WINDOW_SHAPE; break;
            case DITHER: if (!video_v2) key = PORT_PSX_COLOR; break;
            case MUSIC: if (legacy) key = PORT_LEGACY_MUSIC; break;
            case WINDOW: if (!presets) key = PORT_DISPLAY_MODE; break;
            case PRESENTATION: if (!presets) key = PORT_PRESENTATION; break;
            case BOX: if (!presets) key = PORT_BOX_OUTPUT; break;
            case OVERLAY: if (!(values->input_devices & LINK_INPUT_CLASSIC_OPTION)) key = PORT_OVERLAY; break;
            case AUTO_RECORD:
                if ((values->input_devices & (LINK_INPUT_MAPPINGS | LINK_INPUT_RECORDING_MODES)) !=
                    (LINK_INPUT_MAPPINGS | LINK_INPUT_RECORDING_MODES)) key = PORT_AUTO_RECORD;
                break;
            case ADAPTIVE_AIRBRAKES:
                if (!(values->input_devices & (LINK_INPUT_PLAYER_BRAKES | LINK_INPUT_MAPPINGS))) key = PORT_ADAPTIVE_BRAKES;
                break;
            case MUSIC_VOLUME: label = message(game, 148); break;
            case SFX_VOLUME: label = message(game, 149); break;
            case POSITION_PAGE: label = message(game, 157); break;
            case OFFSET_RESET: if (!pause) { key = PORT_NONE_SELECTED; label = message(game, 140); } break;
            case CONTROL_RESET: label = message(game, 140); break;
            case AUDIO_PAGE: label = ship_settings_title(game, SHIP_SETTINGS_AUDIO); break;
            case VIDEO_PAGE: label = ship_settings_title(game, SHIP_SETTINGS_VIDEO); break;
            case GAME_PAGE: label = ship_settings_title(game, SHIP_SETTINGS_GAME); break;
            case MISC_PAGE: label = ship_settings_title(game, SHIP_SETTINGS_MISC); break;
            case CONTROLLERS_PAGE: label = ship_settings_title(game, SHIP_SETTINGS_CONTROLLERS); break;
            case BIND_PAD: label = ship_settings_title(game, SHIP_SETTINGS_BIND_PAD_1); break;
            case PAD_1: case PAD_2: label = message(game, 130 + row - PAD_1); break;
            case RECORDS: label = message(game, 120); break;
            case LOAD_SAVE: label = message(game, 122); break;
            case DONE: if (!legacy) { key = PORT_NONE_SELECTED; label = message(game, 219); } break;
            }
            if (key) label = ship_port_text(language, key);
            if (row == INPUT_DEVICE) {
                static const ShipPortText devices[INPUT_DEVICE_COUNT] = {PORT_AUTO, PORT_KEYBOARD, PORT_CONTROLLER};
                const unsigned device = (values->input_devices >> (player * LINK_INPUT_DEVICE_BITS)) & LINK_INPUT_DEVICE_MASK;
                value = ship_port_text(language, devices[device]);
            } else if (row == CONTROLLER_CHOICE) {
                const unsigned port = action_player(section);
                const unsigned choice = page->pad_choosing && page->pad_preview_revision == page->input_menu.devices_revision
                    ? page->pad_preview : page->input_menu.choice[port];
                value = controller_name(&page->input_menu, choice, controller, language);
                if (choice == LINK_PAD_AUTO) {
                    const char *active = controller_name(&page->input_menu, page->input_menu.active[port], active_controller, language);
                    snprintf(automatic, sizeof automatic, "%.4s / %s", value, active);
                    value = automatic;
                }
            }
            else if (row == KEY_BUTTON) {
                static const ShipPortText buttons[KEY_BIND_COUNT] = {
                    [KEY_BIND_UP] = PORT_INPUT_UP, [KEY_BIND_DOWN] = PORT_INPUT_DOWN,
                    [KEY_BIND_LEFT] = PORT_INPUT_LEFT, [KEY_BIND_RIGHT] = PORT_INPUT_RIGHT,
                    [KEY_BIND_CROSS] = PORT_INPUT_CROSS, [KEY_BIND_CIRCLE] = PORT_INPUT_CIRCLE,
                    [KEY_BIND_SQUARE] = PORT_INPUT_SQUARE, [KEY_BIND_TRIANGLE] = PORT_INPUT_TRIANGLE,
                    [KEY_BIND_START] = PORT_INPUT_PAD_START, [KEY_BIND_SELECT] = PORT_INPUT_PAD_SELECT,
                    [KEY_BIND_L1] = PORT_INPUT_L1, [KEY_BIND_R1] = PORT_INPUT_R1,
                    [KEY_BIND_L2] = PORT_INPUT_L2, [KEY_BIND_R2] = PORT_INPUT_R2,
                };
                value = ship_port_text(language, buttons[page->key_button]);
            }
            else if (row == KEY_CAPTURE) value = page->key_label.binding == binding ? page->key_label.name : NULL;
            else if (row == ADAPTER) {
                value = adapter_display_name(&page->adapters, adapter, sizeof adapter);
                if (!value) value = ship_port_text(language, PORT_NONE);
            }
            else value = settings_value(game, row, section == SHIP_SETTINGS_ACTION_PORT_2, number);
            if (row == ADD_MUSIC) {
                switch (page->music_source_status) {
                case LINK_MUSIC_BUSY: value = ship_port_text(language, PORT_MUSIC_BUSY); break;
                case LINK_MUSIC_ADDED: value = ship_port_text(language, PORT_MUSIC_ADDED); break;
                case LINK_MUSIC_EMPTY: value = ship_port_text(language, PORT_MUSIC_EMPTY); break;
                case LINK_MUSIC_ERROR: value = ship_port_text(language, PORT_MUSIC_ERROR); break;
                case LINK_MUSIC_BAD_ZIP: value = ship_port_text(language, PORT_MUSIC_BAD_ZIP); break;
                case LINK_MUSIC_ZIP_EMPTY: value = ship_port_text(language, PORT_MUSIC_ZIP_EMPTY); break;
                default: break;
                }
            } else if (row == REMOVE_MUSIC) {
                switch (page->music_source_status) {
                case LINK_MUSIC_REMOVING: value = ship_port_text(language, PORT_MUSIC_REMOVING); break;
                case LINK_MUSIC_REMOVED: value = ship_port_text(language, PORT_MUSIC_REMOVED); break;
                case LINK_MUSIC_NONE_ADDED: value = ship_port_text(language, PORT_MUSIC_NONE_ADDED); break;
                case LINK_MUSIC_REMOVE_ERROR: value = ship_port_text(language, PORT_MUSIC_REMOVE_ERROR); break;
                default: break;
                }
            } else if (row == MUSIC_TRACK && ship_music_track(&game->playlist, ship_game_music_selected(game))) {
                const unsigned track = ship_game_music_selected(game);
                if (pause) ship_game_music_label(game, track, SHIP_MUSIC_TITLE, song, sizeof song);
                else ship_game_music_song(game, track, song, sizeof song, true);
                value = song;
            }
        }
        if (!disabled && slot < LINK_MENU_TARGETS && (!pause || game->host->frame.pause_menu)) {
            const unsigned view = (pause ? SHIP_MENU_PAUSE_SETTINGS : SHIP_MENU_SETTINGS) + section;
            const int x = pause ? pause->columns[0] : 34;
            const int right = value ? 496 : pause ? 432 : 274;
            ship_menu_target(view, slot, x, y, right - x, dy);
        }
        const bool marquee = row == MUSIC_TRACK || (presets && row == ADAPTER);
        const unsigned scroll = !selected ? 0 : row == ADAPTER ? page->adapter_scroll_fields : page->music_scroll_fields;
        if (pause && video_v2) {
            const ShipPauseTextStyle style = disabled ? SHIP_PAUSE_TEXT_DISABLED :
                                            selected ? SHIP_PAUSE_TEXT_SELECTED : SHIP_PAUSE_TEXT_NORMAL;
            ship_text_fit_pause_label(pause->text, label, pause->columns[0], y, value ? row_value_column - 14 : 490, style);
            if (value && marquee)
                ship_text_pause_marquee(pause->text, value, row_value_column, y, 490, style, scroll);
            else if (value)
                ship_text_fit_pause_label(pause->text, value, row_value_column, y, 490, style);
        } else if (pause) {
            const int mode = legacy ? (disabled ? 17 : selected ? 18 : 15) : (disabled ? 9 : selected ? 10 : 7);
            ship_text_string(pause->text, (const uint8_t *)label, pause->columns[0], y,
                             mode, pause->link_mode, pause->font_override);
            if (value)
                ship_text_string(pause->text, (const uint8_t *)value, legacy ? 316 : row_value_column, y,
                                 mode, pause->link_mode, pause->font_override);
        } else {
            const int color = disabled ? SHIP_TEXT_SIDE_DISABLED : selected ? 7 : 8;
            const int x = 40;
            const int width = ship_text_extended_string(text, (const uint8_t *)label, x, y, 8, color, shade);
            if (value) {
                /* Keep the same minimum gutter as the pause menu if a
                 * translation extends past the usual column boundary. */
                const int column = row_value_column < x + width + 14 ? x + width + 14 : row_value_column;
                if (marquee)
                    ship_text_side_marquee(text, (const uint8_t *)value, column, 490, y, color, shade, scroll);
                else
                    ship_text_extended_string(text, (const uint8_t *)value, column, y, 8, color, shade);
            }
        }
        if (row == DONE) break;
        y += dy;
    }
    if (disc_hint) ship_text_extended_string(text, (const uint8_t *)disc_hint, 40, y + 24, 8, 8, shade);
    char folder[64] = "";
    if (music_folder)
        ship_game_music_label(game, ship_game_music_selected(game), SHIP_MUSIC_FOLDER, folder, sizeof folder);
    /* The folder that previous/next step through, in the picker's compact font. Global shuffle has none. */
    if (folder[0]) {
        ShipTextRenderer *fit = pause ? pause->text : &text->base;
        const int x = pause ? pause->columns[0] : 40, right = 490, height = 10;
        const int offset = page->music_scroll_fields <= 60 ? 0 :
            ship_text_marquee_offset(ship_text_pause_width(fit, folder, height) - (right - x), page->music_scroll_fields);
        ship_text_pause_clip(fit, folder, x, y + 24, right, height, SHIP_PAUSE_TEXT_NORMAL, !pause, offset);
    }
}

static ShipPortText option_hint(const ShipPortSettings *page, unsigned row)
{
    static const ShipPortText presets[] = {
        [VIDEO_CLASSIC] = PORT_H_CLASSIC, [VIDEO_IMPROVED] = PORT_H_IMPROVED, [VIDEO_MODERN] = PORT_H_MODERN,
        [VIDEO_REMASTERED] = PORT_H_REMASTERED, [VIDEO_RIDICULOUS] = PORT_H_RIDICULOUS, [VIDEO_CUSTOM] = PORT_H_CUSTOM,
    };
    static const ShipPortText hints[CONTROL_FIRST] = {
        [PRESENTATION] = PORT_H_PRESENTATION, [ADAPTER] = PORT_H_ADAPTER, [WINDOW] = PORT_H_WINDOW,
        [RESOLUTION] = PORT_H_RESOLUTION, [BOX] = PORT_H_BOX, [ASPECT] = PORT_H_ASPECT,
        [DITHER] = PORT_H_DITHER, [DISTANCE] = PORT_H_DISTANCE, [FPS] = PORT_H_FPS,
        [VSYNC] = PORT_H_VSYNC, [SIM_RATE] = PORT_H_SIM_RATE, [INPUT_LAG] = PORT_H_INPUT_LAG,
        [SCALE] = PORT_H_SCALE, [SPLIT_LAYOUT] = PORT_H_SPLIT_LAYOUT,
        [MUSIC_VOLUME] = PORT_H_MUSIC_VOLUME, [SFX_VOLUME] = PORT_H_SFX_VOLUME,
        [AUDIO_MODE] = PORT_H_AUDIO_MODE, [MUSIC_TRACK] = PORT_H_MUSIC_TRACK, [MUSIC] = PORT_H_MUSIC,
        [ADD_MUSIC] = PORT_H_ADD_MUSIC, [REMOVE_MUSIC] = PORT_H_REMOVE_MUSIC,
        [GAME_FIRST + SHIP_GAME_OPTION_VIEW] = PORT_H_VIEW,
        [GAME_FIRST + SHIP_GAME_OPTION_OPPONENTS] = PORT_H_OPPONENTS,
        [GAME_FIRST + SHIP_GAME_OPTION_WEAPONS] = PORT_H_WEAPONS,
        [GAME_FIRST + SHIP_GAME_OPTION_CHECKPOINTS] = PORT_H_CHECKPOINTS,
        [GAME_FIRST + SHIP_GAME_OPTION_FLIP_TRACKS] = PORT_H_FLIP_TRACKS,
        [NAME_1] = PORT_H_NAME_1, [NAME_2] = PORT_H_NAME_2,
        [ACTION_PORT_1] = PORT_H_PLAYER_1, [ACTION_PORT_2] = PORT_H_PLAYER_2,
        [MAPPINGS_PAGE] = PORT_H_MAPPINGS, [HOTKEYS_PAGE] = PORT_H_HOTKEYS,
        [MENU_CONTROLS_PAGE] = PORT_H_MENU_CONTROLS, [ANALOG_AIRBRAKES] = PORT_H_ANALOG_BRAKES,
        [ADAPTIVE_AIRBRAKES] = PORT_H_FEEDBACK, [RUMBLE] = PORT_H_RUMBLE, [TOUCH_OVERLAY] = PORT_H_TOUCH_OVERLAY,
        [TOUCH_STEERING] = PORT_H_TOUCH_STEERING, [RECORDS] = PORT_H_RECORDS, [LOAD_SAVE] = PORT_H_LOAD_SAVE,
        [OVERLAY] = PORT_H_OVERLAY, [AUTO_RECORD] = PORT_H_RECORDING, [SKIP_MOVIES] = PORT_H_SKIP_MOVIES,
        [STARTUP_UPDATES] = PORT_H_UPDATES, [DONE] = PORT_H_DONE,
    };
    if (row == PRESET) return presets[page->values.video_preset & ~VIDEO_HAS_CUSTOM];
    if (row == CONTROLLER_CHOICE) return page->pad_choosing ? PORT_H_ASSIGN : PORT_H_CONTROLLER;
    return row < CONTROL_FIRST && hints[row] ? hints[row] : PORT_H_CHANGE;
}

/* One menu action's button and what it does: the connected gamepad's glyph or name, else the key's. */
static int hint_button(const ShipGame *game, ShipExtendedTextRenderer *text, LinkMenuAction action,
                       const char *before, const char *verb, int x, int y, int color)
{
    const char (*labels)[LINK_INPUT_LABEL] = game->port_settings.input_menu.map_labels[LINK_MAP_MENU][action];
    const char *name = labels[1][0] ? labels[1] : labels[0];
    if (!*name) return x;
    const int shade = game->text_shade;
    x += ship_text_extended_string(text, (const uint8_t *)before, x, y, 8, color, shade);
    const int face = ship_text_face_button(name);
    /* The retail button draws its glyph 5px left of x and pads 6px after the text. */
    if (face >= 0)
        return x + 5 + ship_text_extended_button(text, game->host->fonts.layouts.widths[2], (const uint8_t *)verb,
                                                 x + 5, y, face, color, shade) - 6;
    /* A space before lower case is two pixels; two of them keep the name off the verb. */
    char line[LINK_INPUT_LABEL + 24];
    snprintf(line, sizeof line, "%.*s%s%s", (int)LINK_INPUT_LABEL, name, *verb ? "  " : "", verb);
    return x + ship_text_extended_string(text, (const uint8_t *)line, x, y, 8, color, shade);
}

/* The focused option's description, plus contextual controls for music. */
void ship_port_settings_hint(const ShipGame *game, ShipExtendedTextRenderer *text, bool paused, int x, int y, int color)
{
    const ShipPortSettings *page = &game->port_settings;
    const ShipSettingsPage section = page->page;
    if (ship_settings_name_editor(page, section) || section >= SHIP_SETTINGS_BIND_KEYS_1) return;
    const int shade = game->text_shade;
    const LinkMusicPicker *picker = &page->music_picker;
    const unsigned language = game->display_mode;
    if (section == SHIP_SETTINGS_AUDIO && picker->count) {
        ShipPortText key = !picker->choosing ? PORT_H_OPEN : picker->choosing == 2 ? PORT_H_SOURCE :
                           !picker->removing ? PORT_H_COPY :
                           picker->removing == LINK_MUSIC_REMOVE_COPY ? PORT_H_DELETE_FILES : PORT_H_UNLINK;
        const char *hint = ship_port_text(language, key);
        ship_text_extended_string(text, (const uint8_t *)hint, x, y, 8, color, shade);
        return;
    }
    const uint8_t *rows = settings_rows(section, &page->values);
    const unsigned selection = settings_selection(game, section, paused);
    const unsigned row = rows == preset_video_rows ? rows[selection] : focused_row(rows, game, section, selection, paused);
    const bool locked = rows == preset_video_rows && row != DONE && (page->values.input_devices & LINK_INPUT_SIM_LOCKED);
    const char *hint = ship_port_text(language, locked ? PORT_H_LOCKED : option_hint(page, row));
    ship_text_extended_string(text, (const uint8_t *)hint, x, y, 8, color, shade);
    if (row != MUSIC_TRACK || !game->playlist.count) return;

    /* Remapped button names need their own line, above the pause help at y=236. */
    y += paused ? 9 : 10;
    const int start = x;
    x = hint_button(game, text, LINK_MENU_CONFIRM, "", ship_port_text(language, PORT_SHUFFLE), x, y, color);
    const int pair = x;
    const char *separator = x == start ? "" : " / ";
    x = hint_button(game, text, LINK_MENU_PREVIOUS, separator, "", x, y, color);
    hint_button(game, text, LINK_MENU_NEXT, x == pair ? separator : " ", ship_port_text(language, PORT_FOLDERS), x, y, color);
}

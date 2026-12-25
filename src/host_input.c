#include "host_input.h"
#include "wipe/race_action_pad.h"

#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_version.h>
#include <SDL3/SDL_gamepad.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#define PAD_THRESHOLD 16000

/* Retail menus use a byte-indexed font, not UTF-8. Keep only its common
 * alphabet and collapse an unsupported character to one dash. */
static void input_label(char *out, size_t cap, const char *name)
{
    size_t n = 0;
    for (const unsigned char *s = (const unsigned char *)name; *s && n + 1 < cap; s++) {
        unsigned c = *s;
        if ((c & 0xc0) == 0x80) continue;
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
        out[n++] = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ' ||
                   c == '/' || c == '-' ? (char)c : '-';
    }
    out[n] = '\0';
}

enum { PAD_GENERIC, PAD_PLAYSTATION, PAD_XBOX, PAD_SWITCH, PAD_GAMECUBE, PAD_STEAM, PAD_TRITON };

static unsigned pad_label_family(SDL_GamepadType type)
{
    switch (type) {
    case SDL_GAMEPAD_TYPE_PS3: case SDL_GAMEPAD_TYPE_PS4: case SDL_GAMEPAD_TYPE_PS5: return PAD_PLAYSTATION;
    case SDL_GAMEPAD_TYPE_XBOX360: case SDL_GAMEPAD_TYPE_XBOXONE: return PAD_XBOX;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO: case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT: case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
        return PAD_SWITCH;
#if SDL_VERSION_ATLEAST(3, 4, 0)
    case SDL_GAMEPAD_TYPE_GAMECUBE: return PAD_GAMECUBE;
    case SDL_GAMEPAD_TYPE_STEAM: return PAD_STEAM;
#endif
    default: return PAD_GENERIC;
    }
}

static const char *pad_button_label(SDL_Gamepad *pad, SDL_GamepadType type, unsigned family, SDL_GamepadButton button)
{
    if (button <= SDL_GAMEPAD_BUTTON_NORTH) {
        if (family == PAD_GENERIC || type == SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT) return NULL;
        static const char *const face[] = {
            [SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN] = NULL,
            [SDL_GAMEPAD_BUTTON_LABEL_A] = "A", [SDL_GAMEPAD_BUTTON_LABEL_B] = "B",
            [SDL_GAMEPAD_BUTTON_LABEL_X] = "X", [SDL_GAMEPAD_BUTTON_LABEL_Y] = "Y",
            [SDL_GAMEPAD_BUTTON_LABEL_CROSS] = "CROSS", [SDL_GAMEPAD_BUTTON_LABEL_CIRCLE] = "CIRCLE",
            [SDL_GAMEPAD_BUTTON_LABEL_SQUARE] = "SQUARE", [SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE] = "TRIANGLE",
        };
        const unsigned label = SDL_GetGamepadButtonLabel(pad, button);
        return label < sizeof face / sizeof *face ? face[label] : NULL;
    }
    if (family == PAD_TRITON) {
        switch (button) {
        case SDL_GAMEPAD_BUTTON_BACK: return "VIEW";
        case SDL_GAMEPAD_BUTTON_START: return "MENU";
        case SDL_GAMEPAD_BUTTON_GUIDE: return "STEAM";
        case SDL_GAMEPAD_BUTTON_LEFT_STICK: return "L3";
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return "R3";
        case SDL_GAMEPAD_BUTTON_LEFT_PADDLE1: return "L4";
        case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1: return "R4";
        case SDL_GAMEPAD_BUTTON_LEFT_PADDLE2: return "L5";
        case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2: return "R5";
        case SDL_GAMEPAD_BUTTON_TOUCHPAD: return "LEFT PAD";
        case SDL_GAMEPAD_BUTTON_MISC1: return "QUICK ACCESS";
        case SDL_GAMEPAD_BUTTON_MISC2: return "RIGHT PAD";
        case SDL_GAMEPAD_BUTTON_MISC3:
        case SDL_GAMEPAD_BUTTON_MISC4:
            if (SDL_GamepadHasButton(pad, SDL_GAMEPAD_BUTTON_MISC6)) return NULL;
            return button == SDL_GAMEPAD_BUTTON_MISC3 ? "L2 CLICK" : "R2 CLICK";
        default: break;
        }
    }
    switch (button) {
    case SDL_GAMEPAD_BUTTON_BACK:
        switch (type) {
        case SDL_GAMEPAD_TYPE_PS3: return "SELECT";
        case SDL_GAMEPAD_TYPE_PS4: return "SHARE";
        case SDL_GAMEPAD_TYPE_PS5: return "CREATE";
        case SDL_GAMEPAD_TYPE_XBOX360: return "BACK";
        case SDL_GAMEPAD_TYPE_XBOXONE: return "VIEW";
        default: return family == PAD_SWITCH ? "MINUS" : family == PAD_STEAM ? "VIEW" : NULL;
        }
    case SDL_GAMEPAD_BUTTON_START:
        if (family == PAD_PLAYSTATION && type != SDL_GAMEPAD_TYPE_PS3) return "OPTIONS";
        if (type == SDL_GAMEPAD_TYPE_XBOXONE || family == PAD_STEAM) return "MENU";
        if (family == PAD_SWITCH) return type == SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT ? "MINUS" : "PLUS";
        return "START";
    case SDL_GAMEPAD_BUTTON_GUIDE:
        return family == PAD_PLAYSTATION ? "PS" : family == PAD_XBOX ? "XBOX" : family == PAD_STEAM ? "STEAM" : "HOME";
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return family == PAD_PLAYSTATION ? "L3" : "LEFT STICK";
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return family == PAD_PLAYSTATION ? "R3" : "RIGHT STICK";
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: {
        const bool right = button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER;
        static const char *const shoulders[][2] = {
            [PAD_GENERIC] = {"LB", "RB"},
            [PAD_PLAYSTATION] = {"L1", "R1"}, [PAD_XBOX] = {"LB", "RB"},
            [PAD_SWITCH] = {"L", "R"}, [PAD_GAMECUBE] = {"ZL", "Z"}, [PAD_STEAM] = {"LB", "RB"},
            [PAD_TRITON] = {"L1", "R1"},
        };
        return shoulders[family][right];
    }
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return "D-PAD UP";
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return "D-PAD DOWN";
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return "D-PAD LEFT";
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return "D-PAD RIGHT";
    case SDL_GAMEPAD_BUTTON_TOUCHPAD: return family == PAD_PLAYSTATION ? "TOUCHPAD" : NULL;
    case SDL_GAMEPAD_BUTTON_MISC1:
        return type == SDL_GAMEPAD_TYPE_PS5 ? "MUTE" : family == PAD_XBOX ? "SHARE" :
               family == PAD_SWITCH ? "CAPTURE" : NULL;
    default: return NULL;
    }
}

static void binding_label(char out[LINK_INPUT_LABEL], unsigned kind, uint16_t code,
                          SDL_Gamepad *pad, SDL_GamepadType type, unsigned family)
{
    if (!code) {
        strcpy(out, "UNASSIGNED");
    } else if (kind == LINK_BIND_KEY) {
        if (code == SDL_SCANCODE_BACKSLASH) strcpy(out, "BACKSLASH");
        else input_label(out, LINK_INPUT_LABEL, SDL_GetScancodeName((SDL_Scancode)code));
    } else {
        const unsigned i = (code & PAD_BIND_CODE) - 1;
        if (code & PAD_BIND_AXIS) {
            if (i >= SDL_GAMEPAD_AXIS_LEFT_TRIGGER) {
                static const char *const triggers[][2] = {
                    [PAD_GENERIC] = {"LT", "RT"}, [PAD_PLAYSTATION] = {"L2", "R2"},
                    [PAD_XBOX] = {"LT", "RT"}, [PAD_SWITCH] = {"ZL", "ZR"}, [PAD_GAMECUBE] = {"L", "R"},
                    [PAD_STEAM] = {"LT", "RT"}, [PAD_TRITON] = {"L2", "R2"},
                };
                strcpy(out, triggers[family][i == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER]);
            } else {
                const char *stick = i < SDL_GAMEPAD_AXIS_RIGHTX ? "LS" : "RS";
                const bool vertical = i == SDL_GAMEPAD_AXIS_LEFTY || i == SDL_GAMEPAD_AXIS_RIGHTY;
                const bool negative = code & PAD_BIND_NEGATIVE;
                const char *direction = kind == LINK_BIND_STICK ? (vertical ? "Y" : "X") :
                    vertical ? (negative ? "UP" : "DOWN") : (negative ? "LEFT" : "RIGHT");
                snprintf(out, LINK_INPUT_LABEL, "%s %s", stick, direction);
            }
        } else {
            const char *name = pad_button_label(pad, type, family, (SDL_GamepadButton)i);
            if (name) strcpy(out, name);
            else {
                const char *fallback = pad ? NULL : SDL_GetGamepadStringForButton((SDL_GamepadButton)i);
                if (fallback) input_label(out, LINK_INPUT_LABEL, fallback);
                else snprintf(out, LINK_INPUT_LABEL, "BUTTON %u", i);
            }
        }
    }
}

static unsigned axis_byte(int raw)
{
    enum { DEAD_ZONE = 4096 };
    if (raw > DEAD_ZONE) return 128 + (raw - DEAD_ZONE) * 127 / (32767 - DEAD_ZONE);
    if (raw < -DEAD_ZONE) return 128 + (raw + DEAD_ZONE) * 128 / (32768 - DEAD_ZONE);
    return 128;
}


void host_gamepad_opened(HostGamepad *pad, SDL_Gamepad *handle, SDL_JoystickID id)
{
    *pad = (HostGamepad){.handle = handle, .id = id};
    char guid[33];
    SDL_GUIDToString(SDL_GetGamepadGUIDForID(id), guid, sizeof guid);
    const char *instance = SDL_GetGamepadSerial(handle);
    char kind = 's';
    if (!instance || !*instance) {
        instance = SDL_GetGamepadPath(handle);
        kind = 'p';
    }
    if (instance && *instance) {
        const uint64_t hash = link_picture_hash((const uint8_t *)instance, strlen(instance));
        snprintf(pad->identity, sizeof pad->identity, "%c%s%016" PRIx64, kind, guid, hash);
    } else {
        snprintf(pad->identity, sizeof pad->identity, "g%s", guid);
    }
    const char *name = SDL_GetGamepadName(handle);
    input_label(pad->label, sizeof pad->label, name && *name ? name : "Controller");
    if (!pad->label[0]) strcpy(pad->label, "CONTROLLER");
    if (SDL_GetGamepadVendor(handle) == 0x28de) {
        const Uint16 product = SDL_GetGamepadProduct(handle);
        const uint32_t stick_touch = (1u << SDL_GAMEPAD_BUTTON_MISC3) | (1u << SDL_GAMEPAD_BUTTON_MISC4);
        pad->steam_triton = product >= 0x1302 && product <= 0x1305;
        if (product == 0x1205) {
            pad->capture_ignore = stick_touch; /* Steam Deck */
        } else if (pad->steam_triton && SDL_GamepadHasButton(handle, SDL_GAMEPAD_BUTTON_MISC6)) {
            /* Steam Controller (2026), with SDL's older stick/grip touch mapping.
             * Newer SDL reports touch separately and uses Misc3/4 for trigger clicks. */
            pad->capture_ignore = stick_touch | (1u << SDL_GAMEPAD_BUTTON_MISC5) | (1u << SDL_GAMEPAD_BUTTON_MISC6);
        }
    }
}

void host_e_controller_mode(HostGamepad *pad)
{
    SDL_Gamepad *handle = pad->handle;
    const bool select = SDL_GetGamepadButton(handle, SDL_GAMEPAD_BUTTON_BACK);
    const bool l1 = SDL_GetGamepadButton(handle, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
    const bool r1 = SDL_GetGamepadButton(handle, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    const bool l2 = SDL_GetGamepadAxis(handle, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > PAD_THRESHOLD;
    const bool r2 = SDL_GetGamepadAxis(handle, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > PAD_THRESHOLD;
    if (pad->e_chord) {
        pad->e_chord = select || l1 || r1 || l2 || r2;
    } else if (select && l1 && r1 && l2 && r2) {
        pad->e_chord = true;
        pad->e_digital = !pad->e_digital;
    }
}

/* The menu pad word each menu action presses. */
static const uint16_t menu_action_pad[LINK_MENU_ACTIONS] = {
    [LINK_MENU_UP] = PAD_UP, [LINK_MENU_DOWN] = PAD_DOWN, [LINK_MENU_LEFT] = PAD_LEFT,
    [LINK_MENU_RIGHT] = PAD_RIGHT, [LINK_MENU_CONFIRM] = PAD_CROSS, [LINK_MENU_BACK] = PAD_TRIANGLE,
    [LINK_MENU_START] = PAD_START, [LINK_MENU_CANCEL] = PAD_SELECT, [LINK_MENU_DELETE] = PAD_SQUARE,
    [LINK_MENU_PREVIOUS] = PAD_L1, [LINK_MENU_NEXT] = PAD_R1,
};

static const MapDevice *map_entry(const Config *cfg, unsigned device)
{
    return device >= MAP_DEVICE_FIRST && device < MAP_DEVICE_FIRST + CONFIG_MAP_DEVICES
        ? &cfg->map_devices[device - MAP_DEVICE_FIRST] : NULL;
}

static bool stick_row(unsigned page, unsigned row)
{
    return page < LINK_MAP_HOTKEYS && row >= LINK_MAP_PITCH;
}

static bool pad_named(const Config *cfg, unsigned device, const HostGamepad *pad)
{
    const MapDevice *entry = map_entry(cfg, device);
    return entry && !entry->keyboard && !strcmp(entry->id, pad->identity);
}

static bool route_pad(const Config *cfg, const HostRoute *route, const HostGamepad *pad, unsigned device)
{
    if (!pad->handle) return false;
    if (device == MAP_PAD_ANY) return true;
    if (device == MAP_PAD_1 || device == MAP_PAD_2)
        return route->auto_pad[device - MAP_PAD_1] && pad->id == route->auto_pad[device - MAP_PAD_1];
    return pad_named(cfg, device, pad);
}

void host_rumble_source(bool keyboard_last[2], const Config *cfg, const HostRoute *route,
                        HostGamepad *pads, size_t count, const HostKeyboards *keys, const SDL_Event *ev)
{
    const bool keyboard = ev->type == SDL_EVENT_KEY_DOWN;
    const char *name = NULL;
    HostGamepad *pad = NULL;
    unsigned code;
    if (keyboard) {
        if (ev->key.repeat) return;
        code = ev->key.scancode;
        if (keys->distinct)
            for (unsigned k = 0; k < HOST_KEYBOARDS; k++)
                if (keys->keyboard[k].id == ev->key.which) { name = keys->keyboard[k].name; break; }
    } else {
        const bool axis = ev->type == SDL_EVENT_GAMEPAD_AXIS_MOTION;
        if (!axis && ev->type != SDL_EVENT_GAMEPAD_BUTTON_DOWN) return;
        const SDL_JoystickID id = axis ? ev->gaxis.which : ev->gbutton.which;
        for (size_t i = 0; i < count; i++)
            if (pads[i].handle && pads[i].id == id) { pad = &pads[i]; break; }
        if (!pad) return;
        if (axis) {
            const unsigned a = ev->gaxis.axis;
            if (a >= SDL_GAMEPAD_AXIS_COUNT) return;
            const int direction = (ev->gaxis.value > PAD_THRESHOLD) - (ev->gaxis.value < -PAD_THRESHOLD);
            if (direction == pad->activity_direction[a]) return;
            pad->activity_direction[a] = direction;
            if (!direction) return;
            code = PAD_BIND_AXIS | (a + 1) | (direction < 0 ? PAD_BIND_NEGATIVE : 0);
        } else code = ev->gbutton.button + 1;
    }
    for (unsigned p = 0; p < 2; p++) {
        for (unsigned r = 0; r < LINK_MAP_PLAYER_ACTIONS; r++)
            for (unsigned s = 0; s < LINK_MAP_SLOTS; s++) {
                const InputMapping m = cfg->map[p][r][s];
                if (!m.device || m.code != (stick_row(p, r) ? code & ~PAD_BIND_NEGATIVE : code)) continue;
                if (keyboard) {
                    if (!config_map_keyboard(cfg, m.device)) continue;
                    const MapDevice *entry = map_entry(cfg, m.device);
                    if (entry && keys->distinct && (!name || strcmp(name, entry->id))) continue;
                } else if (!route_pad(cfg, route, pad, m.device)) continue;
                keyboard_last[p] = keyboard;
                goto next_player;
            }
        next_player: ;
    }
}

bool host_map_pad(const HostInputs *in, unsigned device, size_t slot)
{
    return slot < in->count && route_pad(in->cfg, in->route, &in->pads[slot], device);
}

/* The other player maps this pad by identity: automatic assignment leaves it to them. */
static bool pad_reserved(const Config *cfg, unsigned player, const HostGamepad *pad)
{
    for (unsigned r = 0; r < LINK_MAP_PLAYER_ACTIONS; r++)
        for (unsigned s = 0; s < LINK_MAP_SLOTS; s++)
            if (pad_named(cfg, cfg->map[1 - player][r][s].device, pad)) return true;
    return false;
}

void host_route(HostRoute *route, const Config *cfg, const HostGamepad *pads, size_t count)
{
    for (unsigned p = 0; p < 2; p++) {
        size_t kept = HOST_NO_PAD;
        for (size_t i = 0; i < count && route->auto_pad[p]; i++)
            if (pads[i].handle && pads[i].id == route->auto_pad[p] && !pad_reserved(cfg, p, &pads[i])) kept = i;
        if (kept == HOST_NO_PAD || (p && route->auto_pad[1] == route->auto_pad[0])) route->auto_pad[p] = 0;
    }
    for (unsigned p = 0; p < 2; p++) {
        for (size_t i = 0; i < count && !route->auto_pad[p]; i++)
            if (pads[i].handle && pads[i].id != route->auto_pad[1 - p] && !pad_reserved(cfg, p, &pads[i]))
                route->auto_pad[p] = pads[i].id;
    }
    for (unsigned p = 0; p < 2; p++) {
        route->pads[p] = 0;
        route->primary[p] = HOST_NO_PAD;
        for (size_t i = 0; i < count && i < 32; i++) {
            bool reached = false;
            for (unsigned r = 0; r < LINK_MAP_PLAYER_ACTIONS && !reached; r++)
                for (unsigned s = 0; s < LINK_MAP_SLOTS && !reached; s++) {
                    const unsigned device = cfg->map[p][r][s].device;
                    reached = device && !config_map_keyboard(cfg, device) && route_pad(cfg, route, &pads[i], device);
                }
            if (!reached) continue;
            route->pads[p] |= 1u << i;
            if (route->primary[p] == HOST_NO_PAD || pads[i].id == route->auto_pad[p]) route->primary[p] = i;
        }
    }
}

bool host_keyboard_event(HostKeyboards *keyboards, const SDL_KeyboardEvent *event, const char *name)
{
    const SDL_KeyboardID id = event->which;
    const SDL_Scancode key = event->scancode;
    const bool down = event->down;
    if ((unsigned)key >= SDL_SCANCODE_COUNT) return false;
    if (key == SDL_SCANCODE_F4) {
        keyboards->alt_f4 = down && ((event->mod & SDL_KMOD_ALT) || (event->repeat && keyboards->alt_f4));
        if (keyboards->alt_f4) return true;
    }
    HostKeyboard *found = NULL, *spare = NULL;
    for (unsigned k = 0; k < HOST_KEYBOARDS; k++) {
        HostKeyboard *keyboard = &keyboards->keyboard[k];
        if (!down) keyboard->down[key] = keyboard->down[key] && keyboard->id && keyboard->id != id;
        if (id && keyboard->id == id) found = keyboard;
        else if (!keyboard->id && !spare) spare = keyboard;
    }
    if (!down || !id) return false;
    if (!found && spare) {
        found = spare;
        *found = (HostKeyboard){.id = id};
        /* The name is written to the config file in quotes. */
        for (size_t n = 0; name && name[n] && n + 1 < sizeof found->name; n++)
            found->name[n] = name[n] == '"' ? '\'' : name[n];
    }
    if (found) found->down[key] = true;
    return false;
}

unsigned host_keyboard_device(Config *cfg, const HostKeyboards *keyboards, SDL_KeyboardID id)
{
    if (!keyboards->distinct || !id) return MAP_KEYBOARD;
    for (unsigned k = 0; k < HOST_KEYBOARDS; k++) {
        const HostKeyboard *keyboard = &keyboards->keyboard[k];
        if (keyboard->id != id || !keyboard->name[0]) continue;
        char label[LINK_PAD_LABEL];
        input_label(label, sizeof label, keyboard->name);
        const unsigned device = config_map_device(cfg, true, keyboard->name, label);
        return device ? device : MAP_KEYBOARD;
    }
    return MAP_KEYBOARD;
}

static bool text_scancode(unsigned key)
{
    return (key >= SDL_SCANCODE_A && key <= SDL_SCANCODE_0) || key == SDL_SCANCODE_SPACE ||
           key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER || key == SDL_SCANCODE_BACKSPACE;
}

static bool key_down(const HostInputs *in, unsigned device, unsigned key)
{
    if (!in->keys || key >= SDL_SCANCODE_COUNT || key == (unsigned)in->blocked || !in->keys[key] ||
        (key == SDL_SCANCODE_F4 && in->keyboards && in->keyboards->alt_f4) ||
        (in->text && text_scancode(key)))
        return false;
    const MapDevice *entry = map_entry(in->cfg, device);
    /* A named keyboard is any keyboard while SDL cannot tell them apart. */
    if (!entry || !in->keyboards || !in->keyboards->distinct) return true;
    for (unsigned k = 0; k < HOST_KEYBOARDS; k++) {
        const HostKeyboard *keyboard = &in->keyboards->keyboard[k];
        if (keyboard->id && keyboard->down[key] && !strcmp(keyboard->name, entry->id)) return true;
    }
    return false;
}

enum { FROM_KEYS = 1, FROM_PADS = 2 };

static int pad_level(SDL_Gamepad *pad, uint16_t code)
{
    const unsigned index = (code & PAD_BIND_CODE) - 1;
    if (!(code & PAD_BIND_AXIS)) return SDL_GetGamepadButton(pad, (SDL_GamepadButton)index) ? 32767 : 0;
    const int value = SDL_GetGamepadAxis(pad, (SDL_GamepadAxis)index);
    return SDL_clamp(code & PAD_BIND_NEGATIVE ? -value : value, 0, 32767);
}

/* 0..32767 in the mapped direction; a pad holding the E mode chord presses nothing. */
static int mapping_level(const HostInputs *in, InputMapping m, unsigned sources)
{
    if (!m.device) return 0;
    if (config_map_keyboard(in->cfg, m.device))
        return (sources & FROM_KEYS) && key_down(in, m.device, m.code) ? 32767 : 0;
    if (in->watching_recording &&
        (m.code == SDL_GAMEPAD_BUTTON_NORTH + 1 || m.code == SDL_GAMEPAD_BUTTON_WEST + 1))
        return 0;
    if (in->director && (m.code == SDL_GAMEPAD_BUTTON_SOUTH + 1 ||
        (m.code >= SDL_GAMEPAD_BUTTON_DPAD_UP + 1 && m.code <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1)))
        return 0;
    int level = 0;
    for (size_t i = 0; (sources & FROM_PADS) && i < in->count; i++)
        if (!in->pads[i].e_chord && route_pad(in->cfg, in->route, &in->pads[i], m.device))
            level = SDL_max(level, pad_level(in->pads[i].handle, m.code));
    return level;
}

static bool row_held(const HostInputs *in, unsigned page, unsigned row, unsigned sources)
{
    for (unsigned s = 0; s < LINK_MAP_SLOTS; s++)
        if (mapping_level(in, in->cfg->map[page][row][s], sources) > PAD_THRESHOLD) return true;
    return false;
}

bool host_map_held(const HostInputs *in, unsigned page, unsigned row)
{
    return row_held(in, page, row, FROM_KEYS | FROM_PADS);
}

uint16_t host_menu_buttons(const HostInputs *in, bool keys, bool pads)
{
    const unsigned sources = (keys ? FROM_KEYS : 0) | (pads ? FROM_PADS : 0);
    uint16_t held = 0;
    for (unsigned a = 0; a < LINK_MENU_ACTIONS; a++)
        if (row_held(in, LINK_MAP_MENU, a, sources)) held |= menu_action_pad[a];
    return held;
}

/* The stick row's farthest deflection among its pads. */
static int stick_value(const HostInputs *in, const InputMapping row[LINK_MAP_SLOTS])
{
    int value = 0;
    for (unsigned s = 0; s < LINK_MAP_SLOTS; s++) {
        if (!row[s].device || config_map_keyboard(in->cfg, row[s].device)) continue;
        const SDL_GamepadAxis axis = (SDL_GamepadAxis)((row[s].code & PAD_BIND_CODE) - 1);
        for (size_t i = 0; i < in->count; i++) {
            if (in->pads[i].e_chord || !route_pad(in->cfg, in->route, &in->pads[i], row[s].device)) continue;
            const int v = SDL_GetGamepadAxis(in->pads[i].handle, axis);
            if (SDL_abs(v) > SDL_abs(value)) value = v;
        }
    }
    return value;
}

uint16_t host_player_buttons(const HostInputs *in, unsigned player, bool analog, bool proportional,
                             uint32_t *axes, uint16_t *brakes)
{
    const InputMapping (*rows)[LINK_MAP_SLOTS] = in->cfg->map[player];
    uint16_t held = 0;
    *axes = 0;
    *brakes = 0;
    for (unsigned a = 0; a < RACE_ACTIONS; a++) {
        const bool brake = proportional && (a == RACE_BRAKE_LEFT || a == RACE_BRAKE_RIGHT);
        for (unsigned s = 0; s < LINK_MAP_SLOTS; s++) {
            const InputMapping m = rows[a][s];
            const int level = mapping_level(in, m, FROM_KEYS | FROM_PADS);
            if (brake && (m.code & PAD_BIND_AXIS) && !config_map_keyboard(in->cfg, m.device)) {
                const unsigned shift = 8 * (a - RACE_BRAKE_LEFT);
                const unsigned pressure = (unsigned)level * 255 / 32767;
                if (pressure > ((*brakes >> shift) & 255u))
                    *brakes = (uint16_t)((*brakes & ~(255u << shift)) | pressure << shift);
            } else if (level > PAD_THRESHOLD) held |= race_action_pad[a];
        }
    }
    const int pitch = stick_value(in, rows[LINK_MAP_PITCH]), steer = stick_value(in, rows[LINK_MAP_STEER]);
    const size_t primary = in->route->primary[player];
    SDL_Gamepad *pad = primary < in->count ? in->pads[primary].handle : NULL;
    if (!analog) {
        if (pitch < -PAD_THRESHOLD) held |= PAD_UP;
        if (pitch > PAD_THRESHOLD) held |= PAD_DOWN;
        if (steer < -PAD_THRESHOLD) held |= PAD_LEFT;
        if (steer > PAD_THRESHOLD) held |= PAD_RIGHT;
    } else if (pad && (SDL_GamepadHasAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) || SDL_GamepadHasAxis(pad, SDL_GAMEPAD_AXIS_LEFTY) ||
                       SDL_GamepadHasAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX) || SDL_GamepadHasAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY))) {
        if (in->pads[primary].e_chord) *axes = 0x80808080u;
        else {
            *axes = axis_byte(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX)) |
                    axis_byte(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY)) << 8 |
                    axis_byte(steer) << 16 | axis_byte(pitch) << 24;
            if (!*axes) *axes = 1; /* all zero denotes a digital pad */
        }
    }
    return held;
}

uint16_t host_pad_capture(const HostGamepad *pad, uint64_t *previous, unsigned kind)
{
    enum { BUTTONS = SDL_GAMEPAD_BUTTON_COUNT, AXES = SDL_GAMEPAD_AXIS_COUNT };
    _Static_assert(BUTTONS <= 32 && BUTTONS + AXES * 2 <= 64, "gamepad capture mask");
    uint64_t held = 0;
    for (int b = 0; b < BUTTONS; b++) {
        if (!(pad->capture_ignore & (1u << b)) && SDL_GetGamepadButton(pad->handle, (SDL_GamepadButton)b))
            held |= UINT64_C(1) << b;
    }
    for (int a = 0; a < AXES; a++) {
        const int value = SDL_GetGamepadAxis(pad->handle, (SDL_GamepadAxis)a);
        if (value > PAD_THRESHOLD || value < -PAD_THRESHOLD)
            held |= UINT64_C(1) << (BUTTONS + a * 2 + (value < 0));
    }
    const uint64_t buttons = (UINT64_C(1) << BUTTONS) - 1;
    const uint64_t sticks = ((UINT64_C(1) << (2 * SDL_GAMEPAD_AXIS_LEFT_TRIGGER)) - 1) << BUTTONS;
    const uint64_t allowed = kind == LINK_BIND_PAD ? buttons : kind == LINK_BIND_AXIS ? ~buttons :
                             kind == LINK_BIND_STICK ? sticks : UINT64_MAX;
    const uint64_t pressed = held & ~*previous & allowed;
    *previous = held;
    if (!pressed) return 0;
    const int first = __builtin_ctzll(pressed);
    if (first < BUTTONS) return (uint16_t)(first + 1);
    const int direction = first - BUTTONS;
    return (uint16_t)(PAD_BIND_AXIS | (direction % 2 && kind != LINK_BIND_STICK ? PAD_BIND_NEGATIVE : 0) |
                      (direction / 2 + 1));
}


unsigned host_capture_kind(unsigned page, unsigned row)
{
    if (stick_row(page, row)) return LINK_BIND_STICK;
    return page < LINK_MAP_HOTKEYS && row < RACE_PAUSE ? LINK_BIND_PAD : LINK_BIND_GAMEPAD;
}

void host_capture_begin(HostCapture *capture, const LinkInputCommand *target, const HostInputs *in, uint64_t now)
{
    *capture = (HostCapture){.target = *target, .deadline = now + HOST_CAPTURE_SECONDS * UINT64_C(1000000000)};
    /* Inputs already held when capture opens wait for their release. */
    for (size_t i = 0; i < in->count && i < LINK_PAD_SLOTS; i++)
        if (in->pads[i].handle) host_pad_capture(&in->pads[i], &capture->held[i], LINK_BIND_GAMEPAD);
}

static bool capture_offer(HostCapture *capture, Config *cfg, const HostInputs *in, InputMapping mapping)
{
    const unsigned page = capture->target.port, row = capture->target.value;
    capture->candidate = mapping;
    capture->conflict = host_map_conflicts(in, page, row, mapping);
    if (!capture->conflict) {
        host_map_add(cfg, in, page, row, mapping);
        *capture = (HostCapture){0};
    }
    return true;
}

bool host_capture_key(HostCapture *capture, Config *cfg, const HostInputs *in, SDL_KeyboardID id, SDL_Scancode key)
{
    if (!capture->target.op || capture->conflict || !config_key_bindable(key) ||
        host_capture_kind(capture->target.port, capture->target.value) == LINK_BIND_STICK)
        return false;
    const unsigned device = host_keyboard_device(cfg, in->keyboards, id);
    return capture_offer(capture, cfg, in, (InputMapping){(uint8_t)device, (uint16_t)key});
}

bool host_capture_pads(HostCapture *capture, Config *cfg, const HostInputs *in)
{
    if (!capture->target.op || capture->conflict) return false;
    const unsigned kind = host_capture_kind(capture->target.port, capture->target.value);
    for (size_t i = 0; i < in->count && i < LINK_PAD_SLOTS; i++) {
        const HostGamepad *pad = &in->pads[i];
        if (!pad->handle) {
            capture->held[i] = 0;
            continue;
        }
        const uint16_t code = host_pad_capture(pad, &capture->held[i], kind);
        if (!code) continue;
        const unsigned device = config_map_device(cfg, false, pad->identity, pad->label);
        if (!device) continue;
        return capture_offer(capture, cfg, in, (InputMapping){(uint8_t)device, code});
    }
    return false;
}

static bool devices_overlap(const HostInputs *in, unsigned a, unsigned b)
{
    if (a == b) return true;
    const Config *cfg = in->cfg;
    const bool keyboard = config_map_keyboard(cfg, a);
    if (keyboard != config_map_keyboard(cfg, b)) return false;
    if (keyboard) return a == MAP_KEYBOARD || b == MAP_KEYBOARD;
    if (a == MAP_PAD_ANY || b == MAP_PAD_ANY) return true;
    const MapDevice *ea = map_entry(cfg, a), *eb = map_entry(cfg, b);
    if (ea && eb) return !strcmp(ea->id, eb->id);
    if (!ea && !eb) return false; /* the two automatic controllers are never the same pad */
    /* A named controller meets an automatic slot while that slot holds it. */
    const MapDevice *named = ea ? ea : eb;
    const unsigned slot = (ea ? b : a) - MAP_PAD_1;
    for (size_t i = 0; i < in->count; i++)
        if (in->pads[i].handle && in->pads[i].id == in->route->auto_pad[slot] && !strcmp(in->pads[i].identity, named->id))
            return true;
    return false;
}

static bool mappings_overlap(const HostInputs *in, unsigned page_a, unsigned row_a, InputMapping a,
                             unsigned page_b, unsigned row_b, InputMapping b)
{
    if (!a.device || !b.device || !devices_overlap(in, a.device, b.device)) return false;
    if (config_map_keyboard(in->cfg, a.device)) return a.code == b.code;
    /* A stick row takes both halves of its axis. */
    if (stick_row(page_a, row_a) || stick_row(page_b, row_b)) {
        const uint16_t axis = PAD_BIND_AXIS | PAD_BIND_CODE;
        return (a.code & PAD_BIND_AXIS) && (a.code & axis) == (b.code & axis);
    }
    return a.code == b.code;
}

static bool conflicts(const HostInputs *in, unsigned page, unsigned row, InputMapping mapping, bool other_pages)
{
    for (unsigned p = 0; p < LINK_MAP_PAGES; p++) {
        if (other_pages && p == page) continue;
        for (unsigned r = 0; r < config_map_rows(p); r++) {
            if (!config_map_same_domain(page, row, p, r)) continue;
            for (unsigned s = 0; s < LINK_MAP_SLOTS && !(p == page && r == row); s++)
                if (mappings_overlap(in, page, row, mapping, p, r, in->cfg->map[p][r][s])) return true;
        }
    }
    return false;
}

bool host_map_conflicts(const HostInputs *in, unsigned page, unsigned row, InputMapping mapping)
{
    return conflicts(in, page, row, mapping, false);
}

void host_map_add(Config *cfg, const HostInputs *in, unsigned page, unsigned row, InputMapping mapping)
{
    for (unsigned p = 0; p < LINK_MAP_PAGES; p++) {
        for (unsigned r = 0; r < config_map_rows(p); r++) {
            if (!config_map_same_domain(page, row, p, r)) continue;
            InputMapping *slots = cfg->map[p][r];
            bool removed = false;
            for (unsigned s = 0; s < LINK_MAP_SLOTS; s++) {
                /* Within its own row only an identical mapping is replaced. */
                const bool own = p == page && r == row;
                if (own ? slots[s].device == mapping.device && slots[s].code == mapping.code
                        : mappings_overlap(in, page, row, mapping, p, r, slots[s])) {
                    slots[s] = (InputMapping){0};
                    removed = true;
                }
            }
            if (removed) {
                unsigned n = 0;
                for (unsigned s = 0; s < LINK_MAP_SLOTS; s++)
                    if (slots[s].device) slots[n++] = slots[s];
                while (n < LINK_MAP_SLOTS) slots[n++] = (InputMapping){0};
            }
        }
    }
    config_map_add(cfg->map[page][row], mapping);
}

void host_map_reset(Config *cfg, const HostInputs *in, unsigned page)
{
    config_map_reset(cfg, page);
    for (unsigned r = 0; r < config_map_rows(page); r++) {
        InputMapping *slots = cfg->map[page][r];
        unsigned n = 0;
        for (unsigned s = 0; s < LINK_MAP_SLOTS; s++)
            if (slots[s].device && !conflicts(in, page, r, slots[s], true)) slots[n++] = slots[s];
        while (n < LINK_MAP_SLOTS) slots[n++] = (InputMapping){0};
    }
}

/* SDL has no adaptive-trigger property. Sony's RGB capability identifies the
 * DualSense HIDAPI path with enhanced output available. */
static bool adaptive_pad(SDL_Gamepad *pad)
{
    return SDL_GetRealGamepadType(pad) == SDL_GAMEPAD_TYPE_PS5 && SDL_GetGamepadVendor(pad) == 0x054c &&
        SDL_GetBooleanProperty(SDL_GetGamepadProperties(pad), SDL_PROP_GAMEPAD_CAP_RGB_LED_BOOLEAN, false);
}

bool host_pad_rumbles(const HostGamepad *pad)
{
    return SDL_GetBooleanProperty(SDL_GetGamepadProperties(pad->handle), SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false);
}

static void mapping_label(char out[LINK_INPUT_LABEL], const HostInputs *in, unsigned page, unsigned row,
                          InputMapping m)
{
    if (config_map_keyboard(in->cfg, m.device)) {
        binding_label(out, LINK_BIND_KEY, m.code, NULL, SDL_GAMEPAD_TYPE_UNKNOWN, PAD_GENERIC);
        return;
    }
    /* Name a button the way the first connected pad it reaches prints it. */
    const HostGamepad *device = NULL;
    for (size_t i = 0; i < in->count && !device; i++)
        if (route_pad(in->cfg, in->route, &in->pads[i], m.device)) device = &in->pads[i];
    SDL_Gamepad *pad = device ? device->handle : NULL;
    const SDL_GamepadType type = pad ? SDL_GetGamepadType(pad) : SDL_GAMEPAD_TYPE_UNKNOWN;
    const unsigned family = device && device->steam_triton ? PAD_TRITON : pad_label_family(type);
    const unsigned kind = stick_row(page, row) ? LINK_BIND_STICK : m.code & PAD_BIND_AXIS ? LINK_BIND_AXIS : LINK_BIND_PAD;
    binding_label(out, kind, m.code, pad, type, family);
}

void host_input_menu(LinkInputMenu *menu, const HostInputs *in, const HostCapture *capture, uint64_t now)
{
    *menu = (LinkInputMenu){0};
    if (!capture) {
        /* Delete names its newest key (DEL over A); the others their first (Q over Page Up). */
        static const struct { LinkMenuAction row; bool newest; } actions[] = {
            {LINK_MENU_CONFIRM, true}, {LINK_MENU_BACK, true}, {LINK_MENU_DELETE, true},
            {LINK_MENU_PREVIOUS, false}, {LINK_MENU_NEXT, false},
        };
        for (unsigned a = 0; a < SDL_arraysize(actions); a++) {
            const LinkMenuAction row = actions[a].row;
            const InputMapping *slots = in->cfg->map[LINK_MAP_MENU][row];
            char (*labels)[LINK_INPUT_LABEL] = menu->map_labels[LINK_MAP_MENU][row];
            for (unsigned n = 0; n < LINK_MAP_SLOTS; n++) {
                const InputMapping m = slots[actions[a].newest ? LINK_MAP_SLOTS - 1 - n : n];
                if (!m.device) continue;
                if (config_map_keyboard(in->cfg, m.device)) {
                    if (!labels[0][0]) {
                        if (m.code == SDL_SCANCODE_DELETE) strcpy(labels[0], "DEL");
                        else mapping_label(labels[0], in, LINK_MAP_MENU, row, m);
                    }
                } else if (!labels[1][0]) {
                    for (size_t i = 0; i < in->count; i++) {
                        if (!route_pad(in->cfg, in->route, &in->pads[i], m.device)) continue;
                        mapping_label(labels[1], in, LINK_MAP_MENU, row, m);
                        break;
                    }
                }
            }
        }
        return;
    }
    for (unsigned p = 0; p < 2; p++) {
        for (size_t i = 0; i < in->count && i < 32; i++) {
            if (!(in->route->pads[p] >> i & 1)) continue;
            if (adaptive_pad(in->pads[i].handle)) menu->port_features |= LINK_PORT_ADAPTIVE << p;
            /* Only the primary pad supplies motor capability to the game. */
            if (i == in->route->primary[p] && host_pad_rumbles(&in->pads[i])) {
                menu->port_features |= LINK_PORT_RUMBLE << p;
                if (in->cfg->rumble[p]) menu->port_features |= LINK_PORT_RUMBLE_ON << p;
            }
        }
    }
    for (unsigned page = 0; page < LINK_MAP_PAGES; page++)
        for (unsigned row = 0; row < config_map_rows(page); row++)
            for (unsigned s = 0; s < LINK_MAP_SLOTS; s++)
                if (in->cfg->map[page][row][s].device)
                    mapping_label(menu->map_labels[page][row][s], in, page, row, in->cfg->map[page][row][s]);
    if (capture->target.op) {
        menu->status = capture->conflict ? LINK_CAPTURE_CONFLICT : LINK_CAPTURE_WAIT;
        menu->port = capture->target.port;
        menu->kind = LINK_BIND_MAP;
        menu->action = capture->target.value;
        if (capture->conflict)
            mapping_label(menu->candidate, in, capture->target.port, capture->target.value, capture->candidate);
        else if (capture->deadline > now)
            menu->capture_seconds = (uint8_t)((capture->deadline - now + 999999999) / 1000000000);
    }
}

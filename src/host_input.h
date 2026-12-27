#ifndef SHIP_HOST_INPUT_H
#define SHIP_HOST_INPUT_H

#include "wipe/config.h"
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_keyboard.h>

#define HOST_NO_PAD SIZE_MAX
enum { HOST_KEYBOARDS = 8, HOST_CAPTURE_SECONDS = 5 };

typedef struct {
    SDL_Gamepad *handle;
    SDL_JoystickID id;
    char identity[CONTROLLER_ID_SIZE];
    char label[LINK_PAD_LABEL];
    uint64_t renew;
    uint32_t capture_ignore;
    uint16_t motors;
    unsigned adaptive;
    int8_t activity_direction[SDL_GAMEPAD_AXIS_COUNT];
    bool steam_triton; /* Steam Controller (2026), including wireless receivers */
    bool e_digital, e_chord;
} HostGamepad;

/* Keys held per keyboard, for mappings tied to one named keyboard. */
typedef struct {
    SDL_KeyboardID id;
    char name[CONFIG_DEVICE_ID];
    bool down[SDL_SCANCODE_COUNT];
} HostKeyboard;

typedef struct {
    HostKeyboard keyboard[HOST_KEYBOARDS];
    bool distinct; /* SDL tells several keyboards apart */
    bool alt_f4;   /* reserved until F4 is released, even if Alt comes up first */
} HostKeyboards;

typedef struct {
    SDL_JoystickID auto_pad[2]; /* MAP_PAD_1 and MAP_PAD_2, or 0 */
    uint32_t pads[2];           /* gamepad slots each player's mappings reach */
    size_t primary[2];          /* the player's auto pad when reached, else the first; HOST_NO_PAD */
} HostRoute;

typedef struct {
    const Config *cfg;
    const HostGamepad *pads;
    size_t count;
    const HostRoute *route;
    const HostKeyboards *keyboards;
    const bool *keys;           /* SDL keyboard state, or NULL */
    SDL_Scancode blocked;       /* held since a capture or a menu took it */
    bool text;                  /* a text field has the typing keys */
    bool watching_recording;    /* North and West belong to the spectator controls */
    bool director;              /* D-pad and South navigate the recording player */
} HostInputs;

typedef struct {
    LinkInputCommand target;    /* port: LINK_MAP_* page; value: row */
    InputMapping candidate;
    uint64_t held[LINK_PAD_SLOTS];
    uint64_t deadline;
    bool conflict;
} HostCapture;

void host_gamepad_opened(HostGamepad *pad, SDL_Gamepad *handle, SDL_JoystickID id);
/* Keep each automatic controller through hotplug; skip pads the other player maps by identity. */
void host_route(HostRoute *route, const Config *cfg, const HostGamepad *pads, size_t count);
/* Reserve the physical mode chord until all its buttons have been released. */
void host_e_controller_mode(HostGamepad *pad);
/* Track key state and return true if the system shortcut consumed the event. */
bool host_keyboard_event(HostKeyboards *keyboards, const SDL_KeyboardEvent *event, const char *name);
/* A key press's device: its named keyboard when SDL tells several apart, else any keyboard. */
unsigned host_keyboard_device(Config *cfg, const HostKeyboards *keyboards, SDL_KeyboardID id);
/* Track new mapped player inputs in SDL event order, independently of motor capability. */
void host_rumble_source(bool keyboard_last[2], const Config *cfg, const HostRoute *route,
                        HostGamepad *pads, size_t count, const HostKeyboards *keys, const SDL_Event *ev);

bool host_map_pad(const HostInputs *in, unsigned device, size_t slot);
bool host_map_held(const HostInputs *in, unsigned page, unsigned row);
uint16_t host_menu_buttons(const HostInputs *in, bool keys, bool pads);
uint16_t host_player_buttons(const HostInputs *in, unsigned player, bool analog, bool proportional,
                             uint32_t *axes, uint16_t *brakes);

uint16_t host_pad_capture(const HostGamepad *pad, uint64_t *previous, unsigned kind);
unsigned host_capture_kind(unsigned page, unsigned row);
void host_capture_begin(HostCapture *capture, const LinkInputCommand *target, const HostInputs *in, uint64_t now);
/* A new key or pad press for the open capture: true when one was taken. The
 * capture closes once the mapping is added, or stays open on a conflict. */
bool host_capture_key(HostCapture *capture, Config *cfg, const HostInputs *in, SDL_KeyboardID id, SDL_Scancode key);
bool host_capture_pads(HostCapture *capture, Config *cfg, const HostInputs *in);

bool host_map_conflicts(const HostInputs *in, unsigned page, unsigned row, InputMapping mapping);
/* Unassign every mapping it conflicts with, then append it. */
void host_map_add(Config *cfg, const HostInputs *in, unsigned page, unsigned row, InputMapping mapping);
/* Defaults that would conflict with another page's mappings stay unassigned. */
void host_map_reset(Config *cfg, const HostInputs *in, unsigned page);
bool host_pad_rumbles(const HostGamepad *pad);
void host_input_menu(LinkInputMenu *menu, const HostInputs *in, const HostCapture *capture, uint64_t now);

#endif

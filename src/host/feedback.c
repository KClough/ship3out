#define _GNU_SOURCE
#include "input.h"
#include "stages.h"
#include "wipe/log.h"
#include "wipe/pad.h"
#include <stdio.h>
#include <string.h>

void gamepad_rumble(HostGamepad *pad, uint16_t motors, uint64_t now)
{
    if (!pad->handle || (motors == pad->motors && (!motors || now < pad->renew))) return;
    SDL_RumbleGamepad(pad->handle, (motors >> 8) * 257, (motors & 255) ? UINT16_MAX : 0, motors ? 100 : 0);
    pad->renew = now + 60 * SDL_NS_PER_MS;
    pad->motors = motors;
}

void gamepad_adaptive_airbrakes(HostGamepad *pad, unsigned mode, unsigned triggers)
{
    const unsigned state = mode ? mode << 2 | triggers : 0;
    if (!pad->handle || pad->adaptive == state || SDL_GetRealGamepadType(pad->handle) != SDL_GAMEPAD_TYPE_PS5) return;
    /* SDL's DualSense HIDAPI backend adds the USB/BT framing. Only the two
     * trigger update bits are set, leaving the independent rumble untouched. */
    enum { RIGHT_TRIGGER = 10, LEFT_TRIGGER = 21, TRIGGER_BYTES = 11 };
    uint8_t report[LEFT_TRIGGER + TRIGGER_BYTES] = {[0] = 0x0c, [RIGHT_TRIGGER] = 0x05, [LEFT_TRIGGER] = 0x05};
    if (state) {
        uint8_t effect[TRIGGER_BYTES] = {0x21}; /* ten-zone feedback */
        static const uint8_t force[2][10] = {
            /* The hardware minimum is 1. Use it only near full travel
             * for Light; Strong keeps the previous Light ramp. */
            {0, 0, 0, 0, 0, 0, 0, 1, 1, 1},
            {0, 0, 1, 1, 1, 2, 2, 3, 3, 4},
        };
        uint32_t zones = 0, strengths = 0;
        for (unsigned i = 0; i < 10; ++i) {
            const unsigned level = force[mode - 1][i];
            if (!level) continue;
            zones |= 1u << i;
            strengths |= (level - 1) << (3 * i);
        }
        effect[1] = (uint8_t)zones;
        effect[2] = (uint8_t)(zones >> 8);
        for (unsigned i = 0; i < 4; ++i) effect[3 + i] = (uint8_t)(strengths >> (8 * i));
        if (triggers & 1) memcpy(report + LEFT_TRIGGER, effect, sizeof effect);
        if (triggers & 2) memcpy(report + RIGHT_TRIGGER, effect, sizeof effect);
    }
    if (!SDL_SendGamepadEffect(pad->handle, report, sizeof report) && state)
        log_printf(stderr, LOG_WARNING, "DualSense adaptive airbrakes require SDL's PS5 HIDAPI backend: %s\n",
                   SDL_GetError());
    pad->adaptive = state;
}

void host_feedback(Host *host, HostTurn *turn)
{
    HostPlayback *player = &host->player;
    HostControls *controls = &host->controls;
    HostDisplay *display = &host->display;

    /* Turbo also runs the harness's and the keyboard's steps while paused. */
    turn->shuttling =
        player->director.down == TR_FAST && !player->timeline.held && turn->ref->cursor.words < player->director.total;

    turn->fast = player->timeline.seek || turn->shuttling ||
                 ((!host->paused || host->step) &&
                  (host->turbo || (!turn->capturing && controls->hotkey_held[LINK_HOTKEY_FAST_FORWARD])));

    if (host->topology.game_only || host->topology.e_machine >= 0) {
        const LinkFrame *feedback_frame =
            host->topology.e_machine >= 0 ? &host->machines[host->topology.e_machine].last : turn->replay.last;
        const bool active = !player->watched && !host->paused && !turn->fast &&
                            (host->topology.game_only || !host->cli.replay) && feedback_frame->phase == PHASE_RACE &&
                            !feedback_frame->halt && (SDL_GetWindowFlags(display->window) & SDL_WINDOW_INPUT_FOCUS);
        const uint64_t now = SDL_GetTicksNS();
        for (size_t g = 0; g < controls->gamepad_slots; g++) {
            HostGamepad *pad = &controls->gamepads[g];
            if (!pad->handle) continue;
            const int p = controls->route.pads[0] >> g & 1 ? 0 : controls->route.pads[1] >> g & 1 ? 1 : -1;
            gamepad_rumble(pad,
                           active && p >= 0 && (unsigned)p < host->topology.pad_count && !controls->keyboard_last[p] &&
                                   host->cfg.rumble[p]
                               ? feedback_frame->motors[p]
                               : 0,
                           now);
            unsigned triggers = 0;
            const unsigned feedback = host->topology.game_only && p >= 0 && (unsigned)p < host->topology.pad_count
                                          ? host->cfg.trigger_feedback[p]
                                          : 0;
            if (active && feedback && (turn->replay.last->game_flags & (LINK_GAME_DRIVING_1 << p))) {
                for (unsigned b = RACE_BRAKE_LEFT; b <= RACE_BRAKE_RIGHT; b++)
                    for (unsigned s = 0; s < LINK_MAP_SLOTS; s++) {
                        const InputMapping m = host->cfg.map[p][b][s];
                        if (!host_map_pad(&turn->inputs, m.device, g)) continue;
                        if (m.code == (PAD_BIND_AXIS | (SDL_GAMEPAD_AXIS_LEFT_TRIGGER + 1))) triggers |= 1;
                        if (m.code == (PAD_BIND_AXIS | (SDL_GAMEPAD_AXIS_RIGHT_TRIGGER + 1))) triggers |= 2;
                    }
            }
            gamepad_adaptive_airbrakes(pad, triggers ? feedback : 0, triggers);
        }
    }
}

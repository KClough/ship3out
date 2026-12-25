#define _GNU_SOURCE
#ifdef SHIP_LAB
#include "../lab/harness.h"
#endif
#include "input.h"
#include "profile.h"
#include "stages.h"
#include "wipe/pad.h"
#include <stdio.h>
#include <string.h>

#ifdef __EMSCRIPTEN__
#include "../web/window.h"
#endif

static uint32_t route_buttons(InputRoute *route, int port, uint16_t held)
{
    /* Moving a device must not turn a held menu button into a new press. */
    if (port != route->port) route->blocked = held;
    else route->blocked &= held;
    route->port = port;
    return port < 0 ? 0 : (uint32_t)(held & ~route->blocked) << (16 * port);
}

static uint32_t menu_repeat(MenuRepeat *r, uint32_t live, uint64_t now, uint32_t frame)
{
    const uint32_t held = live & MENU_REPEAT_MASK;
    if (held != r->held) {
        *r = (MenuRepeat){.held = held, .next = now + MENU_REPEAT_DELAY_MS * SDL_NS_PER_MS};
        return live;
    }
    if (!held) return live;
    if (r->releasing) {
        if (frame - r->released_at < MENU_REPEAT_RELEASE) return live & ~held;
        r->releasing = false;
        r->next = now + MENU_REPEAT_RATE_MS * SDL_NS_PER_MS;
        return live;
    }
    if (now < r->next) return live;
    r->releasing = true;
    r->released_at = frame;
    return live & ~held;
}

bool host_menu(Host *host, HostTurn *turn)
{
    HostControls *controls = &host->controls;
    HostDisplay *display = &host->display;

#ifdef SHIP_RELEASE
    update_poll(&host->update);
    if (host->update.restart) {
        host->running = false;
        return false;
    }
#endif
    turn->adapter_prompt = (LinkAdapters){0};
    if (turn->replay.settings_available && display->r_gpu && display->adapter_count) {
        turn->adapter_prompt.count = display->adapter_count;
        turn->adapter_prompt.selected = display->selected_adapter >= 0 ? (uint32_t)display->selected_adapter : 0;
        for (unsigned a = 0; a < display->adapter_count; a++)
            SDL_strlcpy(turn->adapter_prompt.names[a], display->adapters[a].name, LINK_ADAPTER_NAME);
    }
    turn->text_was = controls->text_mode;
    const bool text_next = HOST_LAB_ACTIVE(&host->player)
                               ? HOST_LAB(&host->player, editing)
                               : turn->replay.settings_available && (turn->replay.last->game_flags & LINK_GAME_TEXT);
    if (text_next != controls->text_mode) {
        if (text_next) SDL_StartTextInput(display->window);
        else SDL_StopTextInput(display->window);
        controls->text_mode = text_next;
        turn->inputs.text = controls->text_mode;
        controls->typed.count = 0;
    }
    turn->field.action_menu =
        turn->replay.settings_available && (turn->replay.last->game_flags & LINK_GAME_ACTION_MENU);
    if (!turn->field.action_menu) controls->capture = (HostCapture){0};
    const uint64_t capture_now = SDL_GetTicksNS();
    if (controls->capture.target.op && !controls->capture.conflict && capture_now >= controls->capture.deadline)
        controls->capture = (HostCapture){0};
    if (host_capture_pads(&controls->capture, &host->cfg, &turn->inputs)) {
        controls->capture_consumed = true;
        if (!controls->capture.target.op) config_save(&host->cfg);
    }
    turn->field.menu_hints =
        turn->replay.settings_available &&
        ((turn->replay.last->phase == PHASE_MENU &&
          (turn->replay.last->screen <= 3 || turn->replay.last->screen == 11 || turn->replay.last->screen == 20 ||
           turn->replay.last->screen == 22 || turn->replay.last->screen == LINK_SCREEN_RECORDINGS)) ||
         (turn->replay.last->phase == PHASE_RACE && turn->replay.last->halt == 1));

    if (turn->field.action_menu)
        host_input_menu(&turn->field.input_menu, &turn->inputs, &controls->capture, capture_now);
    else if (turn->field.menu_hints) host_input_menu(&turn->field.input_menu, &turn->inputs, NULL, 0);
#ifndef __EMSCRIPTEN__
    disc_session_tick(&host->disc);
    turn->music_sources = music_setup_state(&host->music_setup);
    turn->disc_status = turn->replay.settings_available ? host->disc.status : LINK_DISC_NONE;
    if (turn->field.action_menu || turn->field.menu_hints) turn->field.input_menu.disc = turn->disc_status;
#else
    turn->music_sources = ship_web_music_sources();
    turn->disc_status = LINK_DISC_NONE;
#endif
    turn->menu_back = menu_has_back(turn->replay.last);
    turn->in_menu = turn->menu_back || turn->replay.last->phase == PHASE_ELSEWHERE;
    turn->menu_port =
        host->topology.pad_count == 2 && (turn->replay.last->game_flags & LINK_GAME_MENU_PAD_2 ||
                                          (host->machines[REF].kind == MACHINE_E &&
                                           turn->replay.last->phase == PHASE_MENU && turn->replay.last->screen == 7));

    turn->capturing = controls->capture.target.op && !controls->capture.conflict;
    return true;
}

void host_sample_input(Host *host, HostTurn *turn)
{
    HostPlayback *player = &host->player;
    HostControls *controls = &host->controls;
    HostDiagnostics *diag = &host->diag;

    memset(turn->field.text, 0, sizeof turn->field.text);
    if (controls->text_mode && controls->typed.count) {
        const unsigned n = SDL_min(controls->typed.count, (unsigned)LINK_TEXT_KEYS);
        memcpy(turn->field.text, controls->typed.key, n);
        controls->typed.count -= n;
        memmove(controls->typed.key, controls->typed.key + n, controls->typed.count);
    }
    turn->controllers = (LinkControllers){0};
    turn->live = 0;
    if (diag->perf.file) turn->request_ns = SDL_GetTicksNS();
    if (!turn->replay.playing) {
        const bool game_pad = host->topology.game_only && !player->record_legacy;
        if (host->topology.e_machine >= 0) {
            for (size_t g = 0; g < controls->gamepad_slots; g++)
                if ((controls->route.pads[0] | (host->topology.pad_count == 2 ? controls->route.pads[1] : 0)) >> g & 1)
                    host_e_controller_mode(&controls->gamepads[g]);
        }
        const bool *down = SDL_GetKeyboardState(NULL);
        if ((!turn->escape_pressed && !down[SDL_SCANCODE_ESCAPE]) || controls->blocked_key == SDL_SCANCODE_ESCAPE)
            controls->escape_button = 0;
        else if (!controls->escape_button) controls->escape_button = turn->menu_back ? PAD_TRIANGLE : PAD_START;
        const uint16_t back = controls->escape_button |
                              (controls->system_back_pending ? (turn->menu_back ? PAD_TRIANGLE : PAD_START) : 0);
#ifdef SHIP_TOUCH_PAD
        const TouchSample touch = touch_pad_sample(&controls->touch_pad);
#endif
        if (turn->in_menu) {
            const bool text_keys = turn->text_was || controls->text_mode;
            turn->inputs.blocked = controls->blocked_key;
            uint16_t keys = host_menu_buttons(&turn->inputs, true, false);
            /* Start confirms like Cross in menus with a way back; in a race the keyboard
             * goes through the player's mappings, where Enter stays Start, never the throttle. */
            if (turn->menu_back && keys & PAD_START) keys = (keys & ~PAD_START) | PAD_CROSS;
            uint16_t menu = (text_keys ? keys & TEXT_BUTTONS : keys) | back;
            menu |= host_menu_buttons(&turn->inputs, false, true);
#ifdef SHIP_TOUCH_PAD
            menu |= touch.buttons;
#endif
            if (controls->capture_consumed) controls->menu_route.blocked |= menu;
            turn->live =
                menu_repeat(&controls->menu_held_repeat, route_buttons(&controls->menu_route, turn->menu_port, menu),
                            SDL_GetTicksNS(), turn->ref->last.frame);
            if (turn->capturing) {
                /* Escape is handled above; a capture can take every key and button. */
                turn->live = 0;
#ifdef SHIP_TOUCH_PAD
                turn->live |= (uint32_t)(touch.buttons & PAD_TRIANGLE) << (16 * turn->menu_port);
#endif
            }
            if (text_keys)
                controls->menu_route.blocked |= keys & ~TEXT_BUTTONS; /* typed keys stay unpressed until let go */
            /* The emulator owns pause in comparisons; its pause owner is private. */
            if (host->machines[REF].kind == MACHINE_E && host->topology.pad_count == 2 &&
                turn->replay.last->phase == PHASE_RACE)
                turn->live |= turn->live << 16;
        } else {
            /* An Enter held from the menu's Cross must not turn into a Start press in the race. */
            if (controls->menu_route.port >= 0 && controls->blocked_key == SDL_SCANCODE_UNKNOWN)
                controls->blocked_key = down[SDL_SCANCODE_RETURN]     ? SDL_SCANCODE_RETURN
                                        : down[SDL_SCANCODE_KP_ENTER] ? SDL_SCANCODE_KP_ENTER
                                                                      : SDL_SCANCODE_UNKNOWN;
            controls->menu_route.port = -1;
            controls->menu_held_repeat = (MenuRepeat){0};
        }
        turn->inputs.blocked = controls->blocked_key;
#ifdef SHIP_TOUCH_PAD
        if (touch.axes || touch.steering) turn->poll_gamepads = false;
#endif
        /* Leave the mapped digital keys in the request. Do not OR an
         * early gamepad sample with a late one: releases matter too. */
        HostInputs player_inputs = turn->inputs;
        if (turn->poll_gamepads) player_inputs.count = 0;
        for (unsigned p = 0; p < host->topology.pad_count; p++) {
            const size_t primary = controls->route.primary[p];
            const HostGamepad *pad = primary != HOST_NO_PAD ? &controls->gamepads[primary] : NULL;
            uint16_t brakes;
            const bool analog = host->topology.e_machine >= 0 ? !(pad && pad->e_digital) : game_pad || !turn->in_menu;
            if (pad && pad->e_digital) turn->e_digital |= 1u << p;
            const uint16_t game = host_player_buttons(&player_inputs, p, analog,
                                                      turn->replay.settings_available && host->cfg.analog_airbrakes[p],
                                                      &turn->controllers.axes[p], &brakes);
            if (!turn->in_menu) {
                turn->live |= (uint32_t)(game | (!p ? back : 0)) << (p * 16);
                turn->controllers.airbrakes |= (uint32_t)brakes << (p * 16);
            }
            if (turn->in_menu && turn->controllers.axes[p]) turn->controllers.axes[p] = 0x80808080;
            if (game_pad && pad && host_pad_rumbles(pad)) turn->controllers.rumble |= 1u << p;
        }
#ifdef SHIP_TOUCH_PAD
        if (!turn->in_menu) {
            turn->live |= touch.buttons;
            if (touch.steering || (touch.axes && !turn->controllers.axes[0]))
                turn->controllers.axes[0] = (touch.axes & 0xffff0000u) |
                                            (turn->controllers.axes[0] ? turn->controllers.axes[0] & 0xffffu : 0x8080u);
        }
#endif
    }
    controls->system_back_pending = false;
    controls->capture_consumed = false;
#ifdef SHIP_LAB
    if (host->dev->on && !turn->replay.playing) turn->live |= dev_live_pad(host->dev, turn->ref); /* dev: */
#endif
    /* A pad action on this field wins; never replace an existing selection. */
    const bool can_tap = turn->replay.last->phase == PHASE_MENU ||
                         (turn->replay.last->phase == PHASE_RACE && turn->replay.last->halt == 1);
    if (!turn->live && !turn->capturing && !turn->replay.playing && can_tap)
        turn->field.menu_tap = menu_pointer_take(&controls->menu_touch);
    else {
        controls->menu_touch.pending = 0;
        controls->menu_touch.wheel = 0;
    }

    phase_split(PHASE_DBG_INPUT);
    if (turn->profiling) turn->perf_mark = osd_split(&host->osd, PERF_INPUT, turn->perf_mark);
}

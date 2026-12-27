#define _GNU_SOURCE
#ifdef SHIP_MUSIC_PANEL
#include "../rgds_panel.h"
#endif
#include "activation.h"
#include "audio.h"
#include "capture.h"
#include "director.h"
#include "input.h"
#include "platform.h"
#include "stages.h"
#include "window.h"
#ifdef SHIP_LAB
#include "../lab/bookmark_controls.h"
#endif
#include "wipe/log.h"
#include "wipe/pad.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>

#ifdef __ANDROID__
#include "../android/back.h"
#include <jni.h>
#endif

#ifdef __EMSCRIPTEN__
#include "../web/window.h"
#endif

#ifdef __SWITCH__
/* Timed form of SDL_WaitForGPUSwapchain in the Switch SDL backend. */
extern int ship_switch_wait_present(SDL_GPUDevice *device, SDL_Window *window, Sint64 timeout_ns);
#endif

/* Keys tie to a named keyboard only when SDL tells several apart. */
bool keyboards_distinct(void)
{
    int n = 0;
    SDL_free(SDL_GetKeyboards(&n));
    return n > 1;
}

static void typed_push(TypedKeys *typed, unsigned key)
{
    if (typed->count < TYPED_MAX) typed->key[typed->count++] = (uint8_t)key;
}

static bool text_scancode(SDL_Scancode key)
{
    return (key >= SDL_SCANCODE_A && key <= SDL_SCANCODE_0) || key == SDL_SCANCODE_SPACE ||
           key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER || key == SDL_SCANCODE_BACKSPACE;
}

bool menu_has_back(const LinkFrame *frame)
{
    return frame->phase == PHASE_MENU || (frame->game_flags & LINK_GAME_WATCHING_RECORDING) ||
           (frame->phase == PHASE_RACE && (frame->halt == 1 || (frame->game_flags & LINK_GAME_RESULTS_MENU)));
}

#ifdef SHIP_TOUCH_PAD
#ifdef __ANDROID__
static float android_touch_left_gap(void)
{
    JNIEnv *env = SDL_GetAndroidJNIEnv();
    if (!env) return 0;
    if ((*env)->PushLocalFrame(env, 2) < 0) {
        (*env)->ExceptionClear(env);
        return 0;
    }
    jobject activity = SDL_GetAndroidActivity();
    jclass cls = activity ? (*env)->GetObjectClass(env, activity) : NULL;
    jmethodID method = cls ? (*env)->GetMethodID(env, cls, "horizontalPixelsPerInch", "()F") : NULL;
    float dpi = method ? (*env)->CallFloatMethod(env, activity, method) : 0;
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        dpi = 0;
    }
    (*env)->PopLocalFrame(env, NULL);
    return dpi > 0 && dpi < 2000 ? dpi * (5.0f / 25.4f) : 0;
}
#endif

static void layout_touch_pad(TouchPad *pad, SDL_Renderer *renderer, const LinkFrame *frame, const Config *cfg,
                             bool analog_available)
{
    int w, h;
    if (!SDL_GetRenderOutputSize(renderer, &w, &h)) return;
    SDL_Rect safe;
    if (!SDL_GetRenderSafeArea(renderer, &safe)) safe = (SDL_Rect){0, 0, w, h};
#ifdef __ANDROID__
    if (flex_top(h)) {
        const int bottom = SDL_max(SDL_GetAtomicInt(&android_flex_bottom), flex_top(h));
        if (bottom < h && safe.y < bottom) {
            safe.h = safe.y + safe.h - bottom;
            safe.y = bottom;
        }
    }
#endif
#ifdef __EMSCRIPTEN__
    const float scale = ship_web_touch_scale();
#else
    const float scale = SDL_GetWindowDisplayScale(SDL_GetRenderWindow(renderer));
#ifdef __ANDROID__
    if (w != pad->width || h != pad->height) pad->left_gap_px = android_touch_left_gap();
#endif
#endif
    touch_pad_configure(pad, w, h, safe, scale > 0 ? scale : 1, menu_has_back(frame) || frame->phase == PHASE_ELSEWHERE,
                        cfg->touch_digital || !analog_available, cfg->touch_overlay);
}
#endif

static uint32_t viewer_position(const Host *host)
{
    const uint32_t word = host->machines[REF].cursor.words;
#ifdef SHIP_LAB
    if (host->player.lab) return lab_elapsed(host->player.lab, word) + 1;
#endif
    return word;
}

bool host_poll_events(Host *host, HostTurn *turn)
{
    HostPlayback *player = &host->player;
    HostControls *controls = &host->controls;
    HostTiming *timing = &host->timing;
    HostDisplay *display = &host->display;
    HostDiagnostics *diag = &host->diag;

#ifndef __EMSCRIPTEN__
    ship_poll_activation(display->window);
#endif
#ifdef __SWITCH__
    turn->present_ready = 1;
    if (timing->r_paced && !timing->ticket.ready) {
        /* Wait before sampling input, not after encoding a picture with old input.
         * If G is due first, run it and feed audio without queueing another draw. */
        const uint64_t now = SDL_GetTicksNS();
        const uint64_t timeout = host->paused                  ? timing->field_period
                                 : timing->next_frame_ns > now ? timing->next_frame_ns - now
                                                               : 0;
        turn->present_ready =
            ship_switch_wait_present(SDL_GetGPURendererDevice(display->renderer), display->window, (Sint64)timeout);
        if (turn->present_ready < 0) {
            log_printf(stderr, LOG_DIFFERENCE, "Switch presentation: %s\n", SDL_GetError());
            host->failed = true;
            return false;
        }
        if (diag->perf.file || host->osd_mode == OSD_FULL) osd_add(&host->osd, PERF_PRESENT, SDL_GetTicksNS() - now);
    }
#endif
    turn->perf_mark = SDL_GetTicksNS();
    turn->decode_ns = 0;
    turn->escape_pressed = false;
    turn->watch_pressed = 0;
    turn->replay.time_enabled = player->practice_available && host->cfg.rewind;
    turn->replay.viewer = !player->timeline.loading && !player->watch_stopping && player->allow_history &&
                                  !HOST_LAB(player, driving)
                              ? (player->watched                          ? player->watched
                                 : player->cli_viewer && !HOST_DEV(host, live) ? player->played
                                                                          : NULL)
                              : NULL;

    if (turn->replay.viewer) {
        if (!player->director.total) {
            controls->menu_touch = (MenuTouch){0};
#ifdef SHIP_TOUCH_PAD
            touch_pad_cancel(&controls->touch_pad);
#endif
        }
#ifdef SHIP_LAB
        if (player->lab) player->director.total = player->lab->cases[player->lab->index].duration_ms + 1;
        else
#endif
            player->director.total = demo_words(turn->replay.viewer);
        player->director.pressed = TR_NONE;
    } else if (player->director.total) player->director = (Director){0};
#ifdef SHIP_TOUCH_PAD
    if (!host->cli.replay && !turn->replay.viewer)
        layout_touch_pad(&controls->touch_pad, display->renderer, &host->machines[REF].last, &host->cfg,
                         host->topology.game_only && !player->record_legacy);
    turn->touch_time_pressed = 0;
#endif
    SDL_Event ev;
#ifdef SHIP_MUSIC_PANEL
    static bool panel_tried; /* local RG DS Plus patch: the music page on the bottom screen */
    if (!panel_tried && display->renderer) panel_tried = true, rgds_panel_open(display->window);
#endif
    while (SDL_PollEvent(&ev)) {
#ifdef SHIP_MUSIC_PANEL
        if (rgds_panel_event(&ev)) continue;
#endif
#ifdef __ANDROID__
        if (ev.type == timing->android_frame_event) {
            timing->android_frame_ns = ev.common.timestamp;
            continue;
        }
#endif
#ifndef __EMSCRIPTEN__
        if (music_setup_event(&host->music_setup, &ev)) continue;
#endif
#ifdef SHIP_LAB
        if (!player->lab && bookmark_input(host, turn, &ev)) continue;
#endif
        /* Spectator input is physical, independent of menu bindings
         * and of the controller stream supplied to the recorded race. */
        if (player->watched && ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
            if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_NORTH) turn->watch_pressed |= PAD_TRIANGLE;
            if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_WEST) turn->watch_pressed |= PAD_SQUARE;
            if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_START) turn->watch_pressed |= PAD_START;
        }
#ifdef SHIP_LAB
        if (player->lab && !player->timeline.seek && lab_event(player->lab, display->renderer, &ev)) continue;
#endif
        menu_cursor_event(&ev);
        if (player->director.layout.scale)
            director_event(&player->director, display->renderer, &ev, viewer_position(host), player->timeline.seek);
        if (ev.type >= SDL_EVENT_WINDOW_FIRST && ev.type <= SDL_EVENT_WINDOW_LAST) diag->last_race_present = 0;
        if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.scancode == SDL_SCANCODE_ESCAPE && !ev.key.repeat &&
            controls->blocked_key != SDL_SCANCODE_ESCAPE && !controls->capture.target.op)
            turn->escape_pressed = true;
#ifdef SHIP_TOUCH_PAD
        if (!host->cli.replay) touch_pad_physical_event(&controls->touch_pad, &ev);
#endif
        if (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_KEY_UP) {
            if (host_keyboard_event(&controls->keyboards, &ev.key, SDL_GetKeyboardNameForID(ev.key.which))) continue;
        } else if (ev.type == SDL_EVENT_KEYBOARD_ADDED || ev.type == SDL_EVENT_KEYBOARD_REMOVED)
            controls->keyboards.distinct = keyboards_distinct();
        if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST || ev.type == SDL_EVENT_WILL_ENTER_BACKGROUND ||
            ev.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED)
            controls->menu_touch = (MenuTouch){0};
        if (ev.type == SDL_EVENT_QUIT) host->running = false;
        else if (!host->cli.replay && !player->watched && host->topology.solo_game && !player->record_legacy &&
                 (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN || ev.type == SDL_EVENT_MOUSE_BUTTON_UP ||
                  ev.type == SDL_EVENT_MOUSE_WHEEL ||
                  (ev.type == SDL_EVENT_MOUSE_MOTION && controls->menu_touch.tracking)) &&
                 SDL_ConvertEventToRenderCoordinates(display->renderer, &ev))
            menu_mouse_event(&controls->menu_touch, &ev);
        else if (!host->cli.replay && !turn->replay.viewer &&
                 (ev.type == SDL_EVENT_FINGER_DOWN || ev.type == SDL_EVENT_FINGER_UP ||
                  ev.type == SDL_EVENT_FINGER_MOTION || ev.type == SDL_EVENT_FINGER_CANCELED)) {
            bool overlay = false;
#ifdef SHIP_TOUCH_PAD
            if (ev.type == SDL_EVENT_FINGER_DOWN && controls->menu_touch.picture.view)
                overlay = touch_pad_over_control(&controls->touch_pad, &ev.tfinger);
#endif
            int w, h;
            if (host->topology.solo_game && !player->record_legacy &&
                SDL_GetRenderOutputSize(display->renderer, &w, &h) &&
                menu_touch_event(&controls->menu_touch, &ev.tfinger, w, h, overlay))
                continue;
#ifdef SHIP_TOUCH_PAD
            touch_pad_event(&controls->touch_pad, &ev.tfinger);
            if (ev.type == SDL_EVENT_FINGER_DOWN) turn->touch_time_pressed |= touch_pad_time(&controls->touch_pad);
            if (ev.type == SDL_EVENT_FINGER_CANCELED) turn->touch_time_pressed = 0;
#endif
        }
#ifdef SHIP_TOUCH_PAD
        else if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST || ev.type == SDL_EVENT_WILL_ENTER_BACKGROUND) {
            touch_pad_cancel(&controls->touch_pad);
            turn->touch_time_pressed = 0;
            if (ev.type == SDL_EVENT_WILL_ENTER_BACKGROUND) clear_sound(host->machines, host->topology.count);
        } else if (!host->cli.replay &&
                   (ev.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || ev.type == SDL_EVENT_WINDOW_SAFE_AREA_CHANGED)) {
            layout_touch_pad(&controls->touch_pad, display->renderer, &host->machines[REF].last, &host->cfg,
                             host->topology.game_only && !player->record_legacy);
        }
#endif
        else if (ev.type == SDL_EVENT_KEY_UP && ev.key.scancode == controls->blocked_key) {
            controls->blocked_key = SDL_SCANCODE_UNKNOWN;
        } else if (ev.type == SDL_EVENT_KEY_DOWN &&
                   (ev.key.scancode == controls->blocked_key ||
                    (controls->capture.target.op &&
                     (ev.key.scancode == SDL_SCANCODE_ESCAPE || !controls->capture.conflict)))) {
            if (ev.key.repeat || ev.key.scancode == controls->blocked_key) continue;
            const SDL_Scancode key = ev.key.scancode;
            controls->blocked_key = key;
            if (key == SDL_SCANCODE_ESCAPE) {
                controls->capture = (HostCapture){0};
                controls->capture_consumed = true;
            } else {
                const HostInputs typing = {.cfg = &host->cfg,
                                           .pads = controls->gamepads,
                                           .count = controls->gamepad_slots,
                                           .route = &controls->route,
                                           .keyboards = &controls->keyboards};
                if (host_capture_key(&controls->capture, &host->cfg, &typing, ev.key.which, key)) {
                    controls->capture_consumed = true;
                    if (!controls->capture.target.op) config_save(&host->cfg);
                }
            }
        } else if (controls->text_mode && ev.type == SDL_EVENT_TEXT_INPUT) {
            for (const char *c = ev.text.text; *c; c++)
                if (*c >= ' ' && *c < 0x7f) typed_push(&controls->typed, (unsigned char)*c);
        } else if (controls->text_mode && ev.type == SDL_EVENT_KEY_DOWN && text_scancode(ev.key.scancode)) {
            /* Characters arrive as text input; the rest of these keys is only edited here. */
            if (ev.key.scancode == SDL_SCANCODE_BACKSPACE) typed_push(&controls->typed, '\b');
            else if (!ev.key.repeat &&
                     (ev.key.scancode == SDL_SCANCODE_RETURN || ev.key.scancode == SDL_SCANCODE_KP_ENTER))
                typed_push(&controls->typed, '\n');
        } else if (ev.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN || ev.type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN) {
            /* Also when the system or the browser changes it (Esc). */
            host->cfg.fullscreen = ev.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN;
#ifdef __EMSCRIPTEN__
            if (host->cfg.fullscreen) {
                /* SDL now knows fullscreen succeeded. Resize its canvas
                 * buffer too, not just the CSS fullscreen element. */
                ship_web_resize_canvas();
            } else {
                apply_window_size(display->window, &host->cfg);
            }
#endif
        } else if (ev.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED || ev.type == SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED) {
            timing->refresh = refresh_period(display->window);
            timing->next_present_ns = 0;
        } else if (ev.type == SDL_EVENT_GAMEPAD_ADDED) {
            size_t g = 0;
            while (g < controls->gamepad_slots && controls->gamepads[g].handle) g++;
            if (g == controls->gamepad_slots) continue;
            SDL_Gamepad *handle = SDL_OpenGamepad(ev.gdevice.which);
            if (handle) {
                host_gamepad_opened(&controls->gamepads[g], handle, ev.gdevice.which);
                host_route(&controls->route, &host->cfg, controls->gamepads, controls->gamepad_slots);
            }
        } else if (ev.type == SDL_EVENT_GAMEPAD_REMOVED) {
            for (size_t g = 0; g < controls->gamepad_slots; g++) {
                HostGamepad *pad = &controls->gamepads[g];
                if (!pad->handle || pad->id != ev.gdevice.which) continue;
                gamepad_rumble(pad, 0, 0);
                gamepad_adaptive_airbrakes(pad, 0, 0);
                SDL_CloseGamepad(pad->handle);
                *pad = (HostGamepad){0};
                break;
            }
        } else if (!controls->capture.target.op) {
            host_rumble_source(controls->keyboard_last, &host->cfg, &controls->route, controls->gamepads,
                               controls->gamepad_slots, &controls->keyboards, &ev);
        }
    }
#ifdef __ANDROID__
    /* System Back is a UI action, not a keyboard input or a binding candidate. */
    if (ship_android_take_back()) {
        if (controls->capture.target.op) {
            controls->capture = (HostCapture){0};
            controls->capture_consumed = true;
        } else {
            controls->system_back_pending = true;
        }
    }
#endif
    host_route(&controls->route, &host->cfg, controls->gamepads, controls->gamepad_slots);
    return true;
}

void host_hotkeys(Host *host, HostTurn *turn)
{
    HostPlayback *player = &host->player;
    HostControls *controls = &host->controls;
    HostDisplay *display = &host->display;
    HostDiagnostics *diag = &host->diag;

    turn->inputs = (HostInputs){.cfg = &host->cfg,
                                .pads = controls->gamepads,
                                .count = controls->gamepad_slots,
                                .route = &controls->route,
                                .keyboards = &controls->keyboards,
                                .keys = SDL_GetKeyboardState(NULL),
                                .blocked = controls->blocked_key,
                                .text = controls->text_mode,
                                .watching_recording = player->watched != NULL,
                                .director = turn->replay.viewer != NULL};

    bool captured = HOST_LAB_ACTIVE(player) && (controls->text_mode || HOST_LAB(player, browsing));
#ifdef SHIP_LAB
    captured |= player->bookmarks.editing;
#endif
    if (turn->replay.viewer)
        director_keys(&player->director, captured ? 0 : host_menu_buttons(&turn->inputs, true, false),
                      viewer_position(host), player->timeline.seek);
    if (player->director.direction && !player->timeline.seek && SDL_GetTicks() >= player->director.repeat) {
        director_move(&player->director, player->director.direction);
        player->director.repeat = SDL_GetTicks() + (player->director.down == TR_SEEK ? 50 : 140);
        player->director.visible_until = SDL_GetTicks() + 2500;
    }

#ifdef SHIP_TOUCH_PAD
    const uint32_t time_buttons = turn->touch_time_pressed | touch_pad_time(&controls->touch_pad);
#else
    const uint32_t time_buttons = 0;
#endif
    for (unsigned h = 0; h < LINK_HOTKEYS; h++) {
        const bool down = !captured &&
                          ((time_buttons & (1u << h)) || host_map_held(&turn->inputs, LINK_MAP_HOTKEYS, h));
        if (!down) controls->hotkey_release &= ~(1u << h);
        const bool held = down && !(controls->hotkey_release >> h & 1);
        turn->hotkey[h] = held && !controls->hotkey_held[h];
        controls->hotkey_held[h] = held;
    }
    /* Treat transport buttons like their mapped counterparts, including a
     * press and release delivered in the same event pump. */
    turn->hotkey[LINK_HOTKEY_PAUSE] |= player->director.pressed == TR_PLAY;
    turn->hotkey[LINK_HOTKEY_REPLAY_CAMERA] |= player->director.pressed == TR_CAMERA;
    turn->hotkey[LINK_HOTKEY_TOGGLE_HUD] |= player->director.pressed == TR_HUD;
    turn->hotkey[LINK_HOTKEY_STEP_BACK] |= player->director.pressed == TR_BACK;
    turn->hotkey[LINK_HOTKEY_STEP_FORWARD] |= player->director.pressed == TR_NEXT;
    if (!host->paused && (player->director.pressed == TR_BACK || player->director.pressed == TR_NEXT))
        turn->hotkey[LINK_HOTKEY_PAUSE] = true;
    /* A capture takes every input. Whatever is down when it closes, including the input it just
     * mapped, stays inert until let go. */
    if (controls->capture.target.op) controls->hotkey_release = UINT32_MAX;
    if (turn->hotkey[LINK_HOTKEY_SWITCH_RENDERER]) {
        if (host->cfg.view.cell_count > 1) {
            display->focus = display->focus + 1 == (int)host->cfg.view.cell_count ? -1 : display->focus + 1;
            set_window_title(display->window, host->machines, &host->cfg.view, display->focus);
            clear_sound(host->machines, host->topology.count);
        } else if (host->topology.solo_game && display->r_gpu) {
            display->requested_r = !display->requested_r;
            /* Only the hotkey requests feedback. The main and pause
             * menus show their own renderer selection. */
            display->renderer_notice = SDL_GetTicks();
            display->announce_switch = display->requested_r != host->cfg.view.cells[0].r;
            display->save_presentation = !host->cli.no_save && !host->cli.replay && !host->cli.record;
        }
    }
    if (turn->hotkey[LINK_HOTKEY_PAUSE]) {
        host->paused = !host->paused;
        if (host->paused) {
            printf("paused at frame %u\n", host->machines[REF].last.frame);
            clear_sound(host->machines, host->topology.count);
        } else {
            printf("running\n");
        }
    }
    if (host->paused) {
        static const unsigned steps[] = {LINK_HOTKEY_FRAME_ADVANCE, LINK_HOTKEY_STEP_BACK, LINK_HOTKEY_STEP_FORWARD};
        const uint64_t now = SDL_GetTicksNS();
        for (unsigned i = 0; i < SDL_arraysize(steps); ++i) {
            const unsigned h = steps[i];
            const bool down = controls->hotkey_held[h] ||
                              (h == LINK_HOTKEY_STEP_BACK && player->director.down == TR_BACK) ||
                              (h == LINK_HOTKEY_STEP_FORWARD && player->director.down == TR_NEXT);
            if (turn->hotkey[h]) controls->step_repeat[h] = now + 500 * SDL_NS_PER_MS;
            else if (down && now >= controls->step_repeat[h]) {
                turn->hotkey[h] = true;
                controls->step_repeat[h] = now + 33 * SDL_NS_PER_MS;
            }
        }
        if (turn->hotkey[LINK_HOTKEY_FRAME_ADVANCE]) ++controls->keyboard_steps;
    }
    if (turn->hotkey[LINK_HOTKEY_TURBO]) host->turbo = !host->turbo;
    if (turn->hotkey[LINK_HOTKEY_OSD]) {
        host->cfg.osd_mode = host->osd_mode = osd_cycle(host->osd_mode, 1);
        if (!host->cli.replay && !host->cli.record) config_save(&host->cfg);
    }
    if (turn->hotkey[LINK_HOTKEY_FULLSCREEN]) set_fullscreen(display->window, &host->cfg, !host->cfg.fullscreen);
    if (turn->hotkey[LINK_HOTKEY_SCREENSHOT]) {
        for (int i = 0; i < host->topology.count; i++) {
            const Machine *m = &host->machines[i];
            if (m->last.width && picture_on_view(&host->cfg.view, display->focus, i) &&
                write_shot(diag->shot_dir, m, scanout_name(m)))
                printf("wrote %s/%s-%u.png\n", diag->shot_dir, scanout_name(m), m->last.frame);
        }
        if (display->classic_picture && (display->focus < 0 || display->focus == display->classic_cell) &&
            write_shot(diag->shot_dir, display->classic_picture, "c"))
            printf("wrote %s/c-%u.png\n", diag->shot_dir, display->classic_picture->last.frame);
        if (display->r_gpu && (display->focus < 0 || host->cfg.view.cells[display->focus].r) &&
            write_r_shot(display->r_gpu, diag->shot_dir, host->machines[display->r_machine].last.frame))
            printf("wrote %s/r-%u.png\n", diag->shot_dir, host->machines[display->r_machine].last.frame);
    }
}

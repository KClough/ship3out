#define _GNU_SOURCE
#include "settings.h"
#include "stages.h"
#include "window.h"

/* A preset can select the other renderer. Never copy the departing renderer's
 * menu fields over the destination, even while its first picture is pending. */
bool edit_video(Config *cfg, const LinkSettings *before, const LinkSettings *edit)
{
    const unsigned renderer = timing_profile(&cfg->view);
    VideoProfile *profile = &cfg->video[renderer];
    const bool locked = before->input_devices & LINK_INPUT_SIM_LOCKED;
    if (!locked && edit->video_preset != before->video_preset) {
        const VideoPreset preset = (VideoPreset)(edit->video_preset & ~VIDEO_HAS_CUSTOM);
        return config_select_preset(cfg, preset) == TIMING_R;
    }
    profile->aspect = (AspectMode)edit->aspect;
    profile->color = (ColourMode)edit->dither;
    profile->fps = (RFpsMode)edit->r_fps;
    profile->vsync = R_VSYNC_REQUIRED || !(edit->flags & LINK_SETTINGS_R_VSYNC_OFF);
    profile->input_lag_original = (edit->flags & LINK_SETTINGS_INPUT_LAG_ORIGINAL) != 0;
    if (!locked) profile->steps = (edit->flags & LINK_SETTINGS_SIM_MASK) >> LINK_SETTINGS_SIM_SHIFT;
    if (edit->draw_distance) profile->draw_distance = edit->draw_distance;
    if (edit->r_resolution != before->r_resolution) profile->resolution = edit->r_resolution;
    if (renderer == TIMING_R) profile->box = edit->r_box;
    config_remember_custom(cfg, renderer);
    return edit->flags & LINK_SETTINGS_PRESENTATION ? !(edit->flags & LINK_SETTINGS_PRESENTATION_ORIGINAL)
                                                    : renderer == TIMING_R;
}

LinkSettings game_settings(const Config *cfg, unsigned box_limit, OsdMode osd_mode, bool turbo,
                                    bool fast_menu, bool live, bool presentation, unsigned pad_count)
{
    uint32_t inputs = LINK_INPUT_ACTION_MENU | LINK_INPUT_CONTROL_SETUP | LINK_INPUT_PLAYER_BRAKES |
        LINK_INPUT_DEVICE_LABELS | LINK_INPUT_ADAPTIVE_PORTS | LINK_INPUT_SPLIT_BINDINGS | LINK_INPUT_UNIFIED_BINDINGS |
        LINK_INPUT_PAIRED_AXES | LINK_INPUT_MAPPINGS | LINK_INPUT_COMPACT_MENU | LINK_INPUT_VIDEO_V3 |
        (live ? LINK_INPUT_RETAIL_TRIAL | (pad_count == 2 ? LINK_INPUT_PLAYER_MENU : 0) : 0);
#if defined(__SWITCH__) || defined(__ANDROID__)
    inputs |= LINK_INPUT_FIXED_DISPLAY;
#endif
    inputs |= LINK_INPUT_CLASSIC_OPTION;
#ifdef SHIP_TOUCH_PAD
    inputs |= LINK_INPUT_TOUCH | ((uint32_t)cfg->touch_overlay << LINK_INPUT_TOUCH_SHIFT) |
        (cfg->touch_digital ? LINK_INPUT_TOUCH_DIGITAL : 0);
#endif
    for (unsigned p = 0; p < 2; p++) {
        const unsigned brakes = (cfg->analog_airbrakes[p] ? LINK_BRAKE_ANALOG : 0) |
            (cfg->trigger_feedback[p] << LINK_BRAKE_FEEDBACK_SHIFT);
        inputs |= brakes << link_brake_shift(p);
    }
    const unsigned renderer = timing_profile(&cfg->view);
    const VideoProfile *profile = &cfg->video[renderer];
    LinkSettings settings = {
        .flags = LINK_SETTINGS_ENABLED | LINK_SETTINGS_CATEGORIES | LINK_SETTINGS_VIDEO_V2 | LINK_SETTINGS_MOVIE_OPTION |
                 LINK_SETTINGS_NAME_EDITOR | LINK_SETTINGS_GAME_MENU | LINK_SETTINGS_LANGUAGE_OPTION |
                 LINK_SETTINGS_MENU_BACK |
                 (cfg->language << LINK_SETTINGS_LANGUAGE_SHIFT) |
                 (presentation ? LINK_SETTINGS_PRESENTATION |
                     (cfg->view.cells[0].r ? 0 : LINK_SETTINGS_PRESENTATION_ORIGINAL) : 0) |
                 (fast_menu ? LINK_SETTINGS_FAST_MENU : 0) |
                 (cfg->view.cells[0].r ? LINK_SETTINGS_R_PROJECTION : 0) |
                 (cfg->fullscreen ? LINK_SETTINGS_FULLSCREEN : 0) |
                 (cfg->music ? LINK_SETTINGS_MUSIC : 0) |
                 (cfg->skip_movies ? LINK_SETTINGS_SKIP_MOVIES : 0) |
                 (turbo ? LINK_SETTINGS_TURBO : 0) | (cfg->recording == RECORD_AUTOSAVED ? LINK_SETTINGS_AUTO_RECORD : 0) |
                 (profile->vsync ? 0 : LINK_SETTINGS_R_VSYNC_OFF) |
                 (live ? LINK_SETTINGS_SIM_RATE | (profile->steps << LINK_SETTINGS_SIM_SHIFT) |
                         LINK_SETTINGS_INPUT_LAG |
                         (profile->input_lag_original ? LINK_SETTINGS_INPUT_LAG_ORIGINAL : 0) : 0),
        .scale = (uint32_t)cfg->scale, .aspect = profile->aspect, .dither = profile->color,
        .race_timing = live ? LINK_TIMING_SIMULATION : LINK_TIMING_RETAIL,
        .draw_distance = cfg->view.cells[0].classic || box_limit ? profile->draw_distance : 0,
        .r_resolution = cfg->view.cells[0].classic ? classic_scale(profile->resolution) : profile->resolution,
        .r_box = profile->box,
        .r_fps = profile->fps, .r_box_limit = box_limit,
        .video_preset = video_match(profile, renderer) | (cfg->has_custom[renderer] ? VIDEO_HAS_CUSTOM : 0),
        .input_devices = inputs | LINK_INPUT_RECORDING_MODES | (cfg->recording == RECORD_OFF ? LINK_INPUT_RECORDING_OFF : 0),
    };
    link_set_osd_mode(&settings, osd_mode);
    return settings;
}

void host_prepare_settings(const Host *host, HostTurn *turn)
{
    const HostPlayback *player = &host->player;
    const HostDisplay *display = &host->display;

    turn->field.settings = (LinkSettings){0};
    if (turn->replay.settings_available || (player->watched && player->watch_stopping)) {
        const unsigned box_limit =
            turn->use_r ? r_view_box_limit(display->renderer, host->r_profile->aspect, display->race_source_w,
                                           display->race_source_h, display->r_texture_limit, display->gpu != NULL, NULL)
                        : 0;
        turn->field.settings = game_settings(
            &host->cfg, box_limit, host->osd_mode, host->turbo,
            turn->live_solo_r || (player->watched && turn->use_r && display->requested_r),
            turn->live_solo || player->watched, host->topology.solo_game && display->r_gpu, host->topology.pad_count);
        if (turn->live_solo && host->profile->steps != turn->race_steps) {
            turn->field.settings.flags =
                (turn->field.settings.flags & ~LINK_SETTINGS_SIM_MASK) | (turn->race_steps << LINK_SETTINGS_SIM_SHIFT);
            turn->field.settings.video_preset = VIDEO_CUSTOM;
        }
#ifdef SHIP_RELEASE
        if (host->update_supported && turn->replay.settings_available)
            turn->field.settings.flags |=
                LINK_SETTINGS_UPDATE_OPTION | (host->cfg.startup_updates > 0 ? LINK_SETTINGS_STARTUP_UPDATES : 0);
#endif
        if (player->practice_available)
            turn->field.settings.rewind_mode = host->cfg.rewind ? LINK_REWIND_ON : LINK_REWIND_OFF;
        if (turn->live_solo && !player->capture_native) turn->field.settings.flags |= LINK_SETTINGS_NO_AUTO_RECORD;
        if (player->manual_native) turn->field.settings.input_devices |= LINK_INPUT_SIM_LOCKED;
    }
}

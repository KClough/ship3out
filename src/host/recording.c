#define _GNU_SOURCE
#include "receive.h"
#include "stages.h"
#include "wipe/log.h"
#ifdef SHIP_LAB
#include "../lab/export.h"
#endif
#include <stdio.h>

bool host_record(HostPlayback *player, Machine *ref, FieldInput *field, const Config *cfg, unsigned pad_count,
                 uint32_t loads)
{
    const bool ref_racing = ref->asked && ref->part == DEMO_RACE && ref->sent_phase == PHASE_RACE;

    if (player->record_legacy && ref->asked) {
        demo_record_dev(player->recording, field->legacy_dev); /* dev: */
        demo_record(player->recording, ref->sent_phase, ref->sent_screen, field->legacy_pad, field->legacy_controllers);
        /* Checks name the frame by race frame, which a field-early first
         * update puts one past the machine's own frame count. */
        if (ref_racing && ref->last.frame % DEMO_CHECK_EVERY == 0) {
            if (!verification_hash(ref)) return false;
            demo_record_check(player->recording, ref->line_frame + 1 + ref->race_k, ref->hash);
        }
    } else if (player->manual_native && ref->asked) {
        demo_record_input_menu(player->recording, field->action_menu || field->menu_hints ? &field->input_menu : NULL);
        field->recorded_word =
            field->menu_tap          ? demo_record_menu_field(player->recording, ref->controllers, ref->sent_dev,
                                                              &field->settings, field->text, field->menu_tap)
            : ref->sent_race_actions ? demo_record_race_field(player->recording, ref->sent, ref->controllers,
                                                              ref->sent_dev, &field->settings, field->text)
                                     : demo_record_field(player->recording, ref->sent, ref->controllers, ref->sent_dev,
                                                         &field->settings, field->text);
    }
    /* Saved races without checks get the same cadence as live sessions.
     * Loading before the line consumes no native requests. */
    if (field->recorded_word && !player->demo_checks && !field->blind_idle &&
        (ref->last.finishes != field->finishes || (ref_racing && field->recorded_word % DEMO_CHECK_EVERY == 0))) {
        if (!verification_hash(ref)) return false;
        demo_record_check(player->recording, field->recorded_word, ref->hash);
    }
    /* Record each race from the field after its line
     * (or restart) to its finish. Quitting, restarting or a dev load
     * drops it unpublished. */
    if (player->capture_races && ref->asked && !player->watched) {
        if (ref->last.phase == PHASE_MENU || ref->last.race_setup || loads != player->race_loads) {
#ifdef SHIP_LAB
            player->bookmarks.count = 0;
            player->bookmarks.extend_at = 0;
#endif
            demo_close(player->completed_race);
            player->completed_race = NULL;
            player->save_status = 0;
            demo_close(player->race_rec);
            player->race_rec = NULL;
        }
        if (player->race_rec) {
            if (ref->last.resumed.update) demo_record_resume(player->race_rec, &ref->last.resumed);
            /* A paused request advances the game clock but menu navigation isn't driving. */
            if (player->race_paused)
                demo_record_field(player->race_rec, 0, ref->controllers, ref->sent_dev, &field->settings, NULL);
            else if (ref->sent_race_actions)
                demo_record_race_field(player->race_rec, ref->sent, ref->controllers, ref->sent_dev, &field->settings,
                                       NULL);
            else
                demo_record_field(player->race_rec, ref->sent, ref->controllers, ref->sent_dev, &field->settings, NULL);
            player->race_paused = ref->last.halt == 1;
            const bool completed = ref->last.finishes != field->finishes;
#ifdef SHIP_LAB
            if (player->bookmarks.extend_at &&
                (completed || rewind_ticks(&ref->last) >= player->bookmarks.extend_at)) {
                player->bookmarks.extend_at = 0;
                if (!event_extend(player->race_rec))
                    log_printf(stderr, LOG_WARNING, "Event saved without additional race input\n");
            }
#endif
            if (completed) {
                if (player->manual_native) {
                    if (!demo_index_race(player->recording, player->race_rec)) {
                        log_printf(stderr, LOG_DIFFERENCE, "Cannot index race in session\n");
                        return false;
                    }
                    demo_close(player->race_rec);
                } else {
                    player->completed_race = player->race_rec;
                    if (cfg->recording != RECORD_OFF) player->save_status = LINK_RACE_SAVE_READY;
                }
                player->race_rec = NULL;
            }
        }
        if (cfg->recording != RECORD_OFF && player->completed_race &&
            ((cfg->recording == RECORD_AUTOSAVED && player->save_status == LINK_RACE_SAVE_READY) ||
             (ref->last.game_flags & LINK_GAME_SAVE_RECORDING))) {
            char path[1100];
            if (SDL_CreateDirectory(player->recordings) &&
                demo_publish(player->completed_race, player->recordings, path, sizeof path)) {
                log_printf(stdout, LOG_MATCH, "recording saved: %s\n", path);
                player->save_status = LINK_RACE_SAVED;
            } else {
                log_printf(stderr, LOG_WARNING, "could not write a race demo in %s\n", player->recordings);
                player->save_status = LINK_RACE_SAVE_ERROR;
            }
        }
        if (ref->last.race_setup && (field->settings.flags & LINK_SETTINGS_ENABLED)) {
            player->race_rec = demo_create(NULL);
            if (player->race_rec &&
                demo_record_race(player->race_rec, &field->settings, &ref->race_setup, ref->race_ghost)) {
                demo_record_pads(player->race_rec, pad_count);
                player->race_loads = loads;
                player->race_paused = false;
            } else {
                log_printf(stderr, LOG_WARNING, "recording: cannot start a race demo\n");
                demo_close(player->race_rec);
                player->race_rec = NULL;
                if (player->manual_native) return false;
            }
        }
    }
    return true;
}

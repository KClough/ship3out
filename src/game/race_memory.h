/* In-process checkpoints at the boundary before ship_game_race_frame.
 * The course, its arenas and the host must stay installed. A restart or a
 * new grid starts a new history. Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_RACE_MEMORY_H
#define SHIP_GAME_RACE_MEMORY_H
#include "game_main.h"
#include "game_state.h"
#include "event_data.h"
#include "heap.h"
#include <stddef.h>

/* Race setup has finished allocating both arenas. Walk contiguous runs, not
 * individual allocations: a course can contain thousands of small objects.
 * Keep the headers, but skip the unused payloads (most of the main arena). */
static bool race_heap_memory(uint8_t *arena, bool (*visit)(void *, void *, size_t), void *ctx)
{
    size_t bytes = 0;
    for (heap_blk *node = (heap_blk *)(void *)arena; node; node = node->next) {
        bytes += sizeof *node;
        if (node->flag) {
            bytes += node->size;
        } else {
            if (!visit(ctx, arena, bytes)) return false;
            arena += bytes + node->size;
            bytes = 0;
        }
    }
    return !bytes || visit(ctx, arena, bytes);
}

static bool race_memory(ShipGame *g, bool (*visit)(void *ctx, void *data, size_t bytes), void *ctx)
{
#define SAVE_BYTES(p, n) do { if (!visit(ctx, (p), (n))) return false; } while (0)
#define SAVE(x) SAVE_BYTES(&(x), sizeof(x))
#define SPAN(p, type, first, end) SAVE_BYTES((uint8_t *)(p) + offsetof(type, first), \
                                            offsetof(type, end) - offsetof(type, first))
#define TAIL(p, type, first) SAVE_BYTES((uint8_t *)(p) + offsetof(type, first), sizeof(type) - offsetof(type, first))
    /* The selected ghost and its file list are read-only inputs. Disc and
     * playlist ownership (including a resizable shuffle bag) stays live;
     * music sources can even be replaced from the pause menu. */
    SPAN(g, ShipGame, session.trial.cursor, root);
    SPAN(g, ShipGame, poll, playlist);
    SPAN(g, ShipGame, music_toc, entry.music_selection);
    SPAN(g, ShipGame, entry.mono_audio, race.replay);

    /* Replay storage only grows. Rollback discards the future, so earlier
     * complete rows are already in place, even after realloc. The final
     * frame can still receive substep inputs. Restore counts before indexing
     * into the current allocations; never reinstate old pointers/capacities. */
    ShipRaceReplay *replay = &g->race.replay;
    SAVE(replay->count);
    SAVE(replay->cursor);
    SAVE(replay->sample_count);
    TAIL(g, ShipGame, race.replay.checkpoint_running);
    if (replay->count) SAVE(replay->frames[replay->count - 1]);

    ShipGameHost *host = g->host;
    if (host) {
        SAVE(host->display);
        SPAN(host, ShipGameHost, frame, frontend.recordings);
        TAIL(host, ShipGameHost, frontend.screen);
    }

    /* Main: ships, racer cameras and recordings, weapon slots, startup
     * models. Temp: track points/faces/sections, lap and visibility state,
     * transforms, birds, scripts' objects, effect pools and frame pages. */
    if (!race_heap_memory(g->heaps->main_heap, visit, ctx) ||
        !race_heap_memory(g->heaps->temp_heap, visit, ctx)) return false;
    ShipAnimationAssets *animations = &g->race.animations;
    /* Includes the restart copies aliased at script 24. The copy descriptors
     * themselves are fixed by the loader. */
    if (animations->capacity) SAVE_BYTES(animations->scripts, animations->capacity * sizeof *animations->scripts);

    SAVE(race_countdown_state); SAVE(countdown_seconds); SAVE(countdown_frames);
    SAVE(race_phase); SAVE(race_split_screen); SAVE(race_link_mode); SAVE(race_link_enabled);
    SAVE(race_primary_racer_index); SAVE(race_secondary_racer_index); SAVE(race_replay_target_index);
    SAVE(race_racer_count); SAVE(race_active_racer); SAVE(race_primary_racer); SAVE(race_secondary_racer);
    SAVE(race_ships); SAVE(race_racers); SAVE(race_roster_entry); SAVE(race_roster_ready); SAVE(race_force_class_one);
    SAVE(racer_class_index); SAVE(racer_ship_by_slot);
    SAVE(racer_class_projection_width); SAVE(racer_class_projection_height);
    SAVE(racer_class_projection_scale_x); SAVE(racer_class_projection_scale_y);
    SAVE(racer_class_camera_left); SAVE(racer_class_camera_right); SAVE(race_camera_tracking);
    SAVE(event_script_flags); SAVE(event_updates_active); SAVE(event_script_timer);
    SAVE(cosmetic_random); SAVE(player_profile); SAVE(race_cheat_flags); SAVE(frontend_code_state);
#undef TAIL
#undef SPAN
#undef SAVE
#undef SAVE_BYTES
    return true;
}
#endif

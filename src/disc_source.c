#define _POSIX_C_SOURCE 200809L
#include "disc_source.h"
#include "disc_setup.h"
#include "game/disc.h"
#include "wipe/file_replace.h"
#include "wipe/log.h"
#include <SDL3/SDL.h>
#include <string.h>

static bool source_filename(const char *assets, char path[1024])
{
    return SDL_snprintf(path, 1024, "%s/disc-source", assets) < 1024;
}

static void disc_source_load(const char *assets, DiscSource *source)
{
    *source = (DiscSource){0};
    char path[1024];
    if (!source_filename(assets, path)) return;
    SDL_IOStream *f = SDL_IOFromFile(path, "rb");
    if (!f) return;
    const Sint64 size = SDL_GetIOSize(f);
    char record[sizeof source->image + 2];
    if (size >= 2 && (Uint64)size < sizeof record && SDL_ReadIO(f, record, (size_t)size) == (size_t)size &&
        !memchr(record, '\0', (size_t)size) && record[0] >= '1' && record[0] <= '3' && record[1] == '\n') {
        record[size] = '\0';
        SDL_strlcpy(source->image, record + 2, sizeof source->image);
        source->mode = (DiscSourceMode)(record[0] - '0');
    }
    SDL_CloseIO(f);
}

bool disc_source_save(const char *assets, const DiscSource *source)
{
    char path[1024], tmp[sizeof path + sizeof ".part"];
    if (!source_filename(assets, path) || !SDL_CreateDirectory(assets)) return false;
    SDL_snprintf(tmp, sizeof tmp, "%s.part", path);
    SDL_IOStream *f = SDL_IOFromFile(tmp, "wb");
    if (!f) return false;
    const char *image = source->image;
    const bool absolute = !*image || *image == '/' || !strncmp(image, "content://", 10)
#ifdef _WIN32
                          || *image == '\\' || (image[0] && image[1] == ':')
#elif defined(__SWITCH__)
                          || !strncmp(image, "sdmc:/", 6)
#endif
                          ;
    char *cwd = absolute ? NULL : SDL_GetCurrentDirectory();
    char full[sizeof source->image];
    bool ok = absolute || (cwd && SDL_snprintf(full, sizeof full, "%s%s", cwd, image) < (int)sizeof full);
    if (ok) ok = SDL_IOprintf(f, "%u\n%s", (unsigned)source->mode, absolute ? image : full) > 0;
    SDL_free(cwd);
    if (!SDL_CloseIO(f)) ok = false;
    if (ok && ship_file_replace(tmp, path)) return true;
    SDL_RemovePath(tmp);
    return false;
}

static bool cleanup_path(const char *assets, char path[1024])
{
    return SDL_snprintf(path, 1024, "%s/.disc-cleanup", assets) < 1024;
}

static bool disc_source_recover(const char *assets, const DiscSource *source)
{
    char retired[1024];
    if (!cleanup_path(assets, retired)) return false;
    if (!SDL_GetPathInfo(retired, NULL)) return true;
    if (source->mode == DISC_SOURCE_IMAGE) return disc_discard_tree(retired);
    return disc_move_payload(retired, assets) && disc_discard_tree(retired);
}

static bool disc_source_cleanup(const char *assets, DiscSource *source)
{
    char retired[1024], error[512];
    if (!cleanup_path(assets, retired) || !SDL_CreateDirectory(retired) ||
        !disc_move_payload(assets, retired)) return false;

    /* Verify with the payload out of the way: the image may depend on it. */
    if (disc_verify_image(source->image, error)) {
        source->mode = DISC_SOURCE_IMAGE;
        if (disc_source_save(assets, source)) {
            if (!disc_discard_tree(retired))
                log_printf(stderr, LOG_WARNING, "could not remove %s: %s\n", retired, SDL_GetError());
            return true;
        }
        source->mode = DISC_SOURCE_CLEANUP;
    } else {
        log_printf(stderr, LOG_WARNING, "keeping game files: %s\n", error);
    }
    if (disc_move_payload(retired, assets)) disc_discard_tree(retired);
    return false;
}

static bool save_mode(DiscSession *session, DiscSourceMode mode, const char *image)
{
    DiscSource next = {.mode = mode};
    SDL_strlcpy(next.image, image, sizeof next.image);
    if (!disc_source_save(session->root, &next)) {
        log_printf(stderr, LOG_WARNING, "could not save the disc source in %s\n", session->root);
        return false;
    }
    session->saved = next;
    return true;
}

static bool resolve_extracted(DiscSession *session, Config *cfg)
{
    char manifest[sizeof session->root + sizeof "/manifest.txt"];
    if (!config_resolve_assets(session->root, cfg->assets, sizeof cfg->assets))
        return false;
    SDL_snprintf(manifest, sizeof manifest, "%s/manifest.txt", session->root);
    ShipDisc disc = {0};
    if (!ship_disc_open(&disc, manifest)) return false;
    ship_disc_close(&disc);
    return true;
}

int disc_session_start(DiscSession *session, Config *cfg, bool game, bool emulator, const char *override, bool read_only)
{
    if (!game) {
        if (override) {
            log_printf(stderr, LOG_DIFFERENCE, "--disc-image requires a game view (l, c or r); use --disc for E\n");
            return -2;
        }
        if (!config_resolve_assets(cfg->assets, cfg->assets, sizeof cfg->assets)) cfg->assets[0] = '\0';
        return 1;
    }
    SDL_strlcpy(session->root, cfg->assets, sizeof session->root);
    DiscSource *saved = &session->saved;
    if (!override) {
        disc_source_load(session->root, saved);
        if (!read_only && !disc_source_recover(session->root, saved)) {
            log_printf(stderr, LOG_WARNING, "could not recover the disc files: %s\n", SDL_GetError());
            return -1;
        }
    }
    bool extracted = resolve_extracted(session, cfg);
    if (override) {
        if (SDL_strlcpy(session->image, override, sizeof session->image) >= sizeof session->image) {
            log_printf(stderr, LOG_DIFFERENCE, "--disc-image path is too long\n");
            return -1;
        }
        session->status = LINK_DISC_IMAGE;
    } else if (read_only) {
        if (saved->mode == DISC_SOURCE_IMAGE && *saved->image)
            SDL_strlcpy(session->image, saved->image, sizeof session->image);
        else if (!extracted) {
            log_printf(stderr, LOG_DIFFERENCE, "No installed game in %s; pass ASSETS or --disc-image FILE\n", session->root);
            return -1;
        }
    } else {
        const bool cleanup = saved->mode == DISC_SOURCE_CLEANUP;
        if (!extracted || saved->mode == DISC_SOURCE_IMAGE || cleanup) {
            char error[512];
            bool direct = (saved->mode == DISC_SOURCE_IMAGE || cleanup) && *saved->image &&
                          disc_verify_image(saved->image, error);
            bool picked = !direct;
            if (direct) SDL_strlcpy(session->image, saved->image, sizeof session->image);
            else if (!disc_setup(session->root, session->image, sizeof session->image, &direct, cleanup)) {
                picked = false;
                if (!extracted) return 0;
                if (cleanup) save_mode(session, DISC_SOURCE_EXTRACTED, saved->image);
            }
            if (picked && !direct) {
                if (!resolve_extracted(session, cfg)) {
                    log_printf(stderr, LOG_DIFFERENCE, "no completed disc import in %s\n", session->root);
                    return -1;
                }
                save_mode(session, DISC_SOURCE_EXTRACTED, session->image);
                session->image[0] = '\0';
                extracted = true;
            } else if (direct && cleanup && extracted) {
                SDL_strlcpy(saved->image, session->image, sizeof saved->image);
                if (!disc_source_cleanup(session->root, saved)) {
                    log_printf(stderr, LOG_WARNING, "could not complete cleanup in %s\n", session->root);
                    if (saved->mode == DISC_SOURCE_CLEANUP) {
                        session->image[0] = '\0';
                        save_mode(session, DISC_SOURCE_EXTRACTED, saved->image);
                    }
                }
                if (*session->image) extracted = false;
            } else if (direct && (picked || cleanup)) {
                save_mode(session, DISC_SOURCE_IMAGE, session->image);
            }
        }
        session->status = *session->image ? LINK_DISC_IMAGE :
                          extracted ? LINK_DISC_EXTRACTED : LINK_DISC_NONE;
    }
    /* E can start from its own disc without borrowing an extracted EXE. */
    if (emulator && !extracted) cfg->assets[0] = '\0';
    return 1;
}

static int SDLCALL extract_session(void *data)
{
    DiscSession *session = data;
    const bool ok = disc_import(&session->job, session->image, session->root);
    SDL_SetAtomicInt(&session->done, 1);
    return ok;
}

void disc_session_tick(DiscSession *session)
{
    if (!session->worker) return;
    if (SDL_GetAtomicInt(&session->done)) {
        int ok;
        SDL_WaitThread(session->worker, &ok);
        session->worker = NULL;
        if (ok) {
            session->status = save_mode(session, DISC_SOURCE_EXTRACTED, session->image)
                ? LINK_DISC_EXTRACTED_NEXT : LINK_DISC_EXTRACT_FAILED;
        } else if (SDL_GetAtomicInt(&session->job.cancel)) {
            session->status = LINK_DISC_IMAGE;
        } else {
            log_printf(stderr, LOG_WARNING, "extraction failed: %s\n", session->job.error);
            session->status = LINK_DISC_EXTRACT_FAILED;
        }
    } else if (SDL_GetAtomicInt(&session->job.cancel)) {
        session->status = LINK_DISC_CANCELLING;
    } else {
        const int total = SDL_GetAtomicInt(&session->job.total);
        const int done = SDL_GetAtomicInt(&session->job.done);
        session->status = LINK_DISC_PROGRESS + (total > 0 ? SDL_min(100, 100LL * done / total) : 0);
    }
}

void disc_session_command(DiscSession *session, unsigned command)
{
    const unsigned status = session->status;
    if (command == LINK_DISC_EXTRACT && (status == LINK_DISC_IMAGE || status == LINK_DISC_EXTRACT_FAILED)) {
        SDL_SetAtomicInt(&session->job.cancel, 0);
        SDL_SetAtomicInt(&session->job.done, 0);
        SDL_SetAtomicInt(&session->job.total, 0);
        SDL_SetAtomicInt(&session->done, 0);
        session->worker = SDL_CreateThread(extract_session, "disc import", session);
        session->status = session->worker ? LINK_DISC_PROGRESS : LINK_DISC_EXTRACT_FAILED;
    } else if (command == LINK_DISC_CANCEL && session->worker) {
        SDL_SetAtomicInt(&session->job.cancel, 1);
    } else if (command == LINK_DISC_CLEANUP && (status == LINK_DISC_EXTRACTED || status == LINK_DISC_CLEANUP_FAILED)) {
        session->status = save_mode(session, DISC_SOURCE_CLEANUP, session->saved.image)
            ? LINK_DISC_CLEANUP_NEXT : LINK_DISC_CLEANUP_FAILED;
    }
}

void disc_session_stop(DiscSession *session)
{
    if (!session->worker) return;
    SDL_SetAtomicInt(&session->job.cancel, 1);
    int ok;
    SDL_WaitThread(session->worker, &ok);
    if (ok) save_mode(session, DISC_SOURCE_EXTRACTED, session->image);
}

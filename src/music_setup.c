#include "music_setup.h"
#include "disc_setup.h"
#include "disc_import.h"
#include "game/music_decode.h"
#include "game/music_source.h"
#include "wipe/log.h"
#ifdef __ANDROID__
#include <jni.h>
#endif

enum { ROWS = LINK_MUSIC_PICK_ROWS };

void music_setup_init(MusicSetup *setup, const char *assets, bool os_file_picker)
{
    setup->assets = assets;
    setup->os_file_picker = os_file_picker;
    setup->event = SDL_RegisterEvents(1);
    if (setup->event) setup->status = LINK_MUSIC_READY;
}

static int unpack_music(const char *archive, const char *stage)
{
    DiscImport job = {0};
    size_t count;
    if (!disc_unpack_zip(&job, archive, stage, NULL, ship_music_decode_supported, &count)) {
        log_printf(stderr, LOG_WARNING, "%s: %s\n", archive, job.error);
        return LINK_MUSIC_BAD_ZIP;
    }
    return count ? LINK_MUSIC_ADDED : LINK_MUSIC_ZIP_EMPTY;
}

static int SDLCALL add_music(void *data)
{
    MusicSetup *setup = data;
    SDL_SetAtomicInt(&setup->result, setup->zip ? ship_music_source_unpack(setup->assets, setup->folder, unpack_music)
                                                : ship_music_source_add(setup->assets, setup->folder, setup->copy));
    return 0;
}

static int SDLCALL list_music(void *data)
{
    MusicSetup *setup = data;
    const bool ok = ship_music_entries(setup->assets, &setup->added);
    /* REMOVING hands the list to music_setup_state. */
    SDL_SetAtomicInt(&setup->result, !ok ? LINK_MUSIC_REMOVE_ERROR :
                     setup->added.count ? LINK_MUSIC_REMOVING : LINK_MUSIC_NONE_ADDED);
    return 0;
}

static bool same_source(const char *a, const char *b)
{
    return a ? b && !strcmp(a, b) : !b;
}

/* Remove, then list again, keeping `place` pointing into the list. */
static int SDLCALL remove_music(void *data)
{
    MusicSetup *setup = data;
    bool ok = ship_music_remove(setup->assets, setup->place, setup->folder);
    ShipMusicEntries added;
    if (ship_music_entries(setup->assets, &added)) {
        bool found = !setup->place;
        for (size_t i = 0; !found && i < added.count; ++i) {
            found = same_source(added.items[i].source, setup->place);
            if (found) setup->place = added.items[i].source;
        }
        if (!found) {
            setup->place = NULL;
            setup->inside = false; /* the linked folder was forgotten */
        }
        ship_music_entries_free(&setup->added);
        setup->added = added;
    } else ok = false;
    SDL_SetAtomicInt(&setup->result, ok ? LINK_MUSIC_REMOVING : LINK_MUSIC_REMOVE_ERROR);
    return 0;
}

static bool start_worker(MusicSetup *setup, SDL_ThreadFunction job, const char *name)
{
    SDL_SetAtomicInt(&setup->result, 0);
    setup->worker = SDL_CreateThread(job, name, setup);
    return setup->worker != NULL;
}

static void close_picker(MusicSetup *setup)
{
    SDL_free(setup->entries);
    setup->entries = NULL;
    setup->folders = 0;
    SDL_free(setup->folder_focus);
    setup->folder_focus = NULL;
    ship_music_entries_free(&setup->added);
    SDL_free(setup->rows);
    setup->rows = NULL;
    setup->place = NULL;
    setup->inside = false;
    setup->picker.count = 0;
    setup->picker.removing = 0;
}

static void start_import(MusicSetup *setup, bool copy)
{
    setup->copy = copy;
    close_picker(setup);
    if (!start_worker(setup, add_music, "music import")) {
        SDL_free(setup->folder);
        setup->folder = NULL;
        setup->status = LINK_MUSIC_ERROR;
    }
}

/* The worker reads the list and replaces it; music_setup_close frees it. */
static void start_removal(MusicSetup *setup)
{
    setup->picker.count = 0;
    if (!start_worker(setup, remove_music, "music removal")) {
        SDL_free(setup->folder);
        setup->folder = NULL;
        close_picker(setup);
        setup->status = LINK_MUSIC_REMOVE_ERROR;
    }
}

static size_t parent_length(const char *path)
{
    size_t length = strlen(path);
    if (length && path[length - 1] == '/') --length;
    while (length && path[length - 1] != '/') --length;
    return length;
}

/* The first `length` bytes of `name`, or up to its NUL. The menu font is ASCII;
 * the compact font draws '_' for what it lacks. */
static void label(char out[LINK_MUSIC_PICK_LABEL], const char *name, size_t length)
{
    char *end = out + LINK_MUSIC_PICK_LABEL - 1;
    while (length && *name && out < end) {
        const uint32_t c = SDL_StepUTF8(&name, &length);
        *out++ = c >= 32 && c < 127 ? (char)c : '_';
    }
    *out = '\0';
}

/* The header names where a Remove Music path is. */
static void locate(MusicSetup *setup, const char *source, const char *path, size_t length)
{
    char where[LINK_MUSIC_PICK_LABEL];
    const char *sub = memchr(path, '/', length);
    if (source) SDL_snprintf(where, sizeof where, "%s%.*s", source, sub ? (int)(path + length - sub) : 0, sub ? sub : "");
    else SDL_snprintf(where, sizeof where, "%s/music/%.*s", setup->assets, (int)length, path);
    label(setup->picker.folder, where, SIZE_MAX);
}

/* Copy the visible rows. The window moves only when the selection leaves it. */
static void publish(MusicSetup *setup)
{
    static const char *const modes[] = {"COPY", "PLAY FROM LOCATION", "BACK"};
    static const char *const sources[] = {"MUSIC FOLDER", "MUSIC ZIP (COPY)", "BACK"};
    static const char *const removals[][2] = {{"DELETE COPIED FILES", "BACK"}, {"REMOVE FROM PLAYLIST", "BACK"}};
    LinkMusicPicker *picker = &setup->picker;
    const ShipMusicEntry *items = setup->added.items;
    picker->count = picker->choosing ? (picker->removing ? SDL_arraysize(removals[0]) : SDL_arraysize(modes)) :
                    setup->actions + (uint32_t)setup->folders;
    if (picker->selected >= picker->count) picker->selected = picker->count - 1;
    const size_t last_top = picker->count > ROWS ? picker->count - ROWS : 0;
    if (setup->top > last_top) setup->top = last_top;
    if (setup->top > picker->selected) setup->top = picker->selected;
    if (picker->selected >= setup->top + ROWS) setup->top = picker->selected - ROWS + 1;
    picker->first = (uint32_t)setup->top;
    if (picker->removing && !picker->choosing) {
        const char *source = setup->place;
        if (!setup->inside) {
            /* The list of copies and linked folders names the focused one's location. */
            const MusicRow *row = &setup->rows[picker->selected];
            source = items[row->entry].source;
            locate(setup, source, items[row->entry].path, row->end);
        }
        picker->removing = source ? LINK_MUSIC_REMOVE_LINK : LINK_MUSIC_REMOVE_COPY;
    }
    const char *const *choices = picker->removing ? removals[picker->removing == LINK_MUSIC_REMOVE_LINK] :
                                 picker->choosing == 2 ? sources : modes;
    for (unsigned i = 0; i < ROWS; ++i) {
        const size_t row = setup->top + i;
        char *out = picker->label[i];
        if (row >= picker->count) *out = '\0';
        else if (picker->choosing) label(out, choices[row], SIZE_MAX);
        else if (row < setup->actions) {
            const char *action = picker->removing ? (row ? "REMOVE THIS FOLDER" : "..") :
                                 row + 1 < setup->actions ? ".." : "USE THIS FOLDER";
            label(out, action, SIZE_MAX);
        } else if (picker->removing) {
            const MusicRow *entry = &setup->rows[row - setup->actions];
            label(out, items[entry->entry].path + entry->start, entry->end - entry->start);
            if (!entry->track) SDL_strlcat(out, "/", LINK_MUSIC_PICK_LABEL);
        } else {
            label(out, setup->entries[row - setup->actions], SIZE_MAX);
            if (!disc_zip_filename(setup->entries[row - setup->actions])) SDL_strlcat(out, "/", LINK_MUSIC_PICK_LABEL);
        }
    }
}

static int by_name(const void *a, const void *b)
{
    const char *x = *(char *const *)a, *y = *(char *const *)b;
    const int folded = SDL_strcasecmp(x, y);
    return folded ? folded : strcmp(x, y);
}

/* Directory I/O must not hold up the host loop that submits audio. */
static int SDLCALL list_folders(void *data)
{
    MusicSetup *setup = data;
    int count = 0;
    setup->entries = SDL_GlobDirectory(setup->directory, "*", 0, &count);
    setup->folders = 0;
    for (int i = 0; i < count; ++i) {
        char *name = setup->entries[i];
        char path[sizeof setup->directory];
        SDL_PathInfo info;
        if (*name == '.' || SDL_strchr(name, '/')) continue;
        const int n = SDL_snprintf(path, sizeof path, "%s%s", setup->directory, name);
        if (n >= 0 && (size_t)n < sizeof path - 1 && SDL_GetPathInfo(path, &info) &&
            (info.type == SDL_PATHTYPE_DIRECTORY || (info.type == SDL_PATHTYPE_FILE && disc_zip_filename(name))))
            setup->entries[setup->folders++] = name;
    }
    if (setup->folders > 1) SDL_qsort(setup->entries, setup->folders, sizeof *setup->entries, by_name);
    SDL_SetAtomicInt(&setup->result, LINK_MUSIC_READY);
    return 0;
}

/* The worker is done; focus the child we just left, or the first subfolder. */
static void open_folders(MusicSetup *setup)
{
    setup->actions = parent_length(setup->directory) ? 2 : 1;
    LinkMusicPicker *picker = &setup->picker;
    ++picker->revision;
    picker->selected = setup->folders ? setup->actions : setup->actions - 1;
    for (size_t i = 0; setup->folder_focus && i < setup->folders; ++i) {
        if (!strcmp(setup->entries[i], setup->folder_focus)) {
            picker->selected = setup->actions + (uint32_t)i;
            break;
        }
    }
    SDL_free(setup->folder_focus);
    setup->folder_focus = NULL;
    setup->top = 0;
    label(picker->folder, setup->directory, SIZE_MAX);
    publish(setup);
}

static void start_listing(MusicSetup *setup, char *focus)
{
    SDL_free(setup->entries);
    setup->entries = NULL;
    setup->folder_focus = focus;
    if (!start_worker(setup, list_folders, "music folders")) {
        close_picker(setup);
        setup->status = LINK_MUSIC_ERROR;
        return;
    }
    setup->picker = (LinkMusicPicker){
        .count = 1,
        .revision = setup->picker.revision + 1,
        .folder = "READING FOLDERS...",
        .label = {"BACK"},
    };
}

/* Remove Music's rows: at the top, each copy and linked folder; inside one,
 * ".." and REMOVE THIS FOLDER, then its subfolders, then its tracks. */
static void list_level(MusicSetup *setup)
{
    const ShipMusicEntry *items = setup->added.items;
    MusicRow *rows = setup->rows;
    const size_t prefix = setup->inside ? strlen(setup->directory) + 1 : 0;
    size_t count = 0;
    for (unsigned tracks = 0; tracks < 2; ++tracks) {
        for (size_t i = 0; i < setup->added.count; ++i) {
            const char *path = items[i].path;
            if (setup->inside && (!same_source(items[i].source, setup->place) || path[prefix - 1] != '/' ||
                                  strncmp(path, setup->directory, prefix - 1)))
                continue;
            const char *slash = SDL_strchr(path + prefix, '/');
            const bool track = setup->inside && !slash;
            if (track != (bool)tracks) continue;
            const uint32_t end = (uint32_t)(slash ? (size_t)(slash - path) : strlen(path));
            /* A folder's tracks are listed together. */
            const MusicRow *last = count ? &rows[count - 1] : NULL;
            if (!track && last && !last->track && last->end == end && items[last->entry].source == items[i].source &&
                !strncmp(items[last->entry].path, path, end))
                continue;
            rows[count++] = (MusicRow){(uint32_t)i, (uint32_t)prefix, end, track};
        }
        if (!setup->inside) break;
    }
    setup->folders = count;
    setup->actions = setup->inside ? 2 : 0;
}

/* Show the listed level, focusing the row for path `focus` if it has one. */
static void present(MusicSetup *setup, const char *focus)
{
    LinkMusicPicker *picker = &setup->picker;
    ++picker->revision;
    picker->choosing = 0;
    picker->selected = setup->actions;
    const size_t length = focus ? strlen(focus) : 0;
    for (size_t i = 0; focus && i < setup->folders; ++i) {
        const MusicRow *row = &setup->rows[i];
        const ShipMusicEntry *item = &setup->added.items[row->entry];
        if (row->end == length && !strncmp(item->path, focus, length) && same_source(item->source, setup->place)) {
            picker->selected = setup->actions + (uint32_t)i;
            break;
        }
    }
    setup->top = 0;
    if (setup->inside) locate(setup, setup->place, setup->directory, strlen(setup->directory));
    publish(setup);
}

/* To the parent folder, or from a copy or linked folder to the list of them. */
static void climb(MusicSetup *setup)
{
    char *slash = SDL_strrchr(setup->directory, '/');
    if (slash) *slash = '\0';
    else setup->inside = false;
}

static void up(MusicSetup *setup)
{
    char left[sizeof setup->directory];
    SDL_strlcpy(left, setup->directory, sizeof left);
    climb(setup);
    list_level(setup);
    present(setup, left);
}

static void enter(MusicSetup *setup, const MusicRow *row)
{
    const ShipMusicEntry *item = &setup->added.items[row->entry];
    if (row->end >= sizeof setup->directory) return;
    SDL_memcpy(setup->directory, item->path, row->end);
    setup->directory[row->end] = '\0';
    setup->place = item->source;
    setup->inside = true;
    list_level(setup);
    present(setup, NULL);
}

/* After the first listing, open at the top; after a removal, stay where it was,
 * leaving the folders it emptied. */
static void open_removal(MusicSetup *setup, bool removed)
{
    MusicRow *rows = setup->added.count ? SDL_realloc(setup->rows, setup->added.count * sizeof *rows) : NULL;
    if (!rows) {
        setup->status = setup->added.count ? LINK_MUSIC_REMOVE_ERROR : LINK_MUSIC_REMOVED;
        music_setup_close(setup);
        return;
    }
    setup->rows = rows;
    LinkMusicPicker *picker = &setup->picker;
    if (!removed) {
        setup->inside = setup->removed = false;
        picker->removing = LINK_MUSIC_REMOVE_COPY; /* publish names the focused row's */
        list_level(setup);
        present(setup, NULL);
        return;
    }
    bool stayed = !setup->inside || strcmp(setup->folder, setup->directory);
    SDL_free(setup->folder);
    setup->folder = NULL;
    if (!stayed) climb(setup);
    list_level(setup);
    while (setup->inside && !setup->folders) {
        climb(setup);
        list_level(setup);
        stayed = false;
    }
    present(setup, NULL);
    if (stayed) {
        picker->selected = (uint32_t)setup->folder_selected;
        setup->top = setup->folder_top;
        publish(setup);
    }
}

/* Removing defaults to BACK. */
static void confirm_removal(MusicSetup *setup, const char *path, size_t length)
{
    setup->folder = SDL_strndup(path, length);
    if (!setup->folder) return;
    LinkMusicPicker *picker = &setup->picker;
    setup->folder_selected = picker->selected;
    setup->folder_top = setup->top;
    ++picker->revision;
    picker->choosing = 1;
    picker->selected = 1;
    setup->top = 0;
    locate(setup, setup->place, path, length);
    publish(setup);
}

#ifndef __ANDROID__
static void browse(MusicSetup *setup)
{
#ifdef __SWITCH__
    const char *home = "sdmc:/";
#else
    const char *home = SDL_GetUserFolder(SDL_FOLDER_HOME);
#endif
    if (!home || !*home) home = "/";
    SDL_strlcpy(setup->directory, home, sizeof setup->directory - 1);
#ifdef _WIN32
    for (char *c = setup->directory; *c; ++c) if (*c == '\\') *c = '/';
#endif
    const size_t length = strlen(setup->directory);
    if (setup->directory[length - 1] != '/') SDL_strlcat(setup->directory, "/", sizeof setup->directory);
    start_listing(setup, NULL);
}
#endif

static void choose_mode(MusicSetup *setup, char *folder)
{
    if (!folder) {
        close_picker(setup);
        setup->status = LINK_MUSIC_ERROR;
        return;
    }
    setup->folder = folder;
    LinkMusicPicker *picker = &setup->picker;
    setup->folder_selected = picker->selected;
    setup->folder_top = setup->top;
    ++picker->revision;
    picker->choosing = 1;
    picker->selected = !ship_music_copy_preferred(setup->assets);
    setup->top = 0;
    label(picker->folder, folder, SIZE_MAX);
    publish(setup);
}

static void choose(MusicSetup *setup, SDL_Window *window)
{
    setup->status = LINK_MUSIC_BUSY;
#ifdef __ANDROID__
    /* Without storage permissions, shared folders are reachable only through a document grant. */
    (void)window;
    JNIEnv *env = SDL_GetAndroidJNIEnv();
    if (env && (*env)->PushLocalFrame(env, 2) >= 0) {
        jobject activity = SDL_GetAndroidActivity();
        jclass cls = activity ? (*env)->GetObjectClass(env, activity) : NULL;
        jmethodID pick = cls ? (*env)->GetMethodID(env, cls, "pickMusicFolder", "(I)V") : NULL;
        if (pick) (*env)->CallVoidMethod(env, activity, pick, (jint)setup->event);
        const bool opened = pick && !(*env)->ExceptionCheck(env);
        if (!opened && (*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
        (*env)->PopLocalFrame(env, NULL);
        if (opened) return;
    } else if (env && (*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    setup->status = LINK_MUSIC_ERROR;
#else
#ifndef __SWITCH__
    if (setup->os_file_picker) {
        setup->picker = (LinkMusicPicker){.choosing = 2, .revision = setup->picker.revision + 1, .folder = "CHOOSE MUSIC SOURCE"};
        setup->top = 0;
        publish(setup);
        return;
    }
#endif
    (void)window;
    browse(setup);
#endif
}

static void back(MusicSetup *setup)
{
    SDL_free(setup->folder);
    setup->folder = NULL;
    LinkMusicPicker *picker = &setup->picker;
    if (picker->choosing && (picker->removing || *setup->directory)) {
        ++picker->revision;
        picker->choosing = 0;
        picker->selected = (uint32_t)setup->folder_selected;
        setup->top = setup->folder_top;
        if (!picker->removing) label(picker->folder, setup->directory, SIZE_MAX);
        else if (setup->inside) locate(setup, setup->place, setup->directory, strlen(setup->directory));
        publish(setup);
    } else if (picker->removing && setup->inside) {
        up(setup);
    } else {
        const bool removed = picker->removing && setup->removed;
        close_picker(setup);
        setup->status = removed ? LINK_MUSIC_REMOVED : LINK_MUSIC_READY;
    }
}

static void move(MusicSetup *setup, unsigned step)
{
    LinkMusicPicker *picker = &setup->picker;
    const uint32_t last = picker->count - 1;
    switch (step) {
    case LINK_MUSIC_STEP_UP: picker->selected = picker->selected ? picker->selected - 1 : last; break;
    case LINK_MUSIC_STEP_DOWN: picker->selected = picker->selected < last ? picker->selected + 1 : 0; break;
    case LINK_MUSIC_STEP_SCROLL_UP:
        if (!setup->top) return;
        --setup->top;
        --picker->selected;
        break;
    case LINK_MUSIC_STEP_SCROLL_DOWN:
        if (setup->top + ROWS >= picker->count) return;
        ++setup->top;
        ++picker->selected;
        break;
    case LINK_MUSIC_STEP_PAGE_UP:
        picker->selected = picker->selected > ROWS ? picker->selected - ROWS : 0;
        setup->top = setup->top > ROWS ? setup->top - ROWS : 0;
        break;
    case LINK_MUSIC_STEP_PAGE_DOWN:
        picker->selected = picker->selected + ROWS < last ? picker->selected + ROWS : last;
        setup->top += ROWS;
        break;
    default: return;
    }
    publish(setup);
}

static void pick_removal(MusicSetup *setup, size_t row)
{
    if (row >= setup->actions) {
        const MusicRow *entry = &setup->rows[row - setup->actions];
        if (entry->track) confirm_removal(setup, setup->added.items[entry->entry].path, entry->end);
        else enter(setup, entry);
    } else if (row) {
        confirm_removal(setup, setup->directory, strlen(setup->directory));
    } else {
        up(setup);
    }
}

static void pick(MusicSetup *setup, unsigned visible)
{
    LinkMusicPicker *picker = &setup->picker;
    if (visible >= ROWS || picker->first + visible >= picker->count) return;
    const size_t row = picker->first + visible;
    picker->selected = (uint32_t)row;
    if (picker->choosing) {
        if (row + 1 == picker->count) back(setup);
        else if (picker->removing) start_removal(setup);
        else start_import(setup, row == 0);
    } else if (picker->removing) {
        pick_removal(setup, row);
    } else if (row + 1 == setup->actions) {
        choose_mode(setup, SDL_strdup(setup->directory));
    } else if (row < setup->actions) {
        const size_t parent = parent_length(setup->directory);
        const char *child = setup->directory + parent;
        char *focus = SDL_strndup(child, strlen(child) - 1);
        setup->directory[parent] = '\0';
        start_listing(setup, focus);
    } else {
        const char *name = setup->entries[row - setup->actions];
        const size_t length = strlen(setup->directory);
        if (length + strlen(name) + 1 < sizeof setup->directory) {
            SDL_snprintf(setup->directory + length, sizeof setup->directory - length, "%s", name);
            SDL_PathInfo info;
            if (disc_zip_filename(name) && SDL_GetPathInfo(setup->directory, &info) && info.type == SDL_PATHTYPE_FILE) {
                setup->zip = true;
                setup->folder = SDL_strdup(setup->directory);
                if (setup->folder) start_import(setup, true);
                else { close_picker(setup); setup->status = LINK_MUSIC_ERROR; }
                return;
            }
            SDL_strlcat(setup->directory, "/", sizeof setup->directory);
            start_listing(setup, NULL);
        }
    }
}

void music_setup_command(MusicSetup *setup, SDL_Window *window, LinkInputCommand command)
{
    const bool idle = setup->status && setup->status != LINK_MUSIC_BUSY && setup->status != LINK_MUSIC_REMOVING;
    if (command.op == LINK_MUSIC_ADD) {
        if (idle) {
            setup->zip = false;
            setup->directory[0] = '\0';
            choose(setup, window);
        }
        return;
    }
    if (command.op == LINK_MUSIC_REMOVE) {
        if (idle) setup->status = start_worker(setup, list_music, "music list") ? LINK_MUSIC_REMOVING : LINK_MUSIC_REMOVE_ERROR;
        return;
    }
    if (!setup->picker.count || command.kind != setup->picker.revision) return;
    if (setup->worker) {
        /* While listing, only Back is available. Discard the result if it is used. */
        if (command.op == LINK_MUSIC_BACK || (command.op == LINK_MUSIC_PICK && command.value == 0))
            setup->picker.count = 0;
        return;
    }
#if !defined(__ANDROID__) && !defined(__SWITCH__)
    if (setup->picker.choosing == 2 && command.op == LINK_MUSIC_PICK && command.value < 2) {
        setup->zip = command.value == 1;
        setup->picker.count = setup->picker.choosing = 0;
        disc_picker_open(window, setup->event, setup->zip ? PICK_MUSIC_ZIP : PICK_MUSIC_FOLDER);
        return;
    }
#endif
    if (command.op == LINK_MUSIC_MOVE) move(setup, command.value);
    else if (command.op == LINK_MUSIC_PICK) pick(setup, command.value);
    else if (command.op == LINK_MUSIC_BACK) back(setup);
}

bool music_setup_event(MusicSetup *setup, const SDL_Event *event)
{
    if (!setup->event || event->type != setup->event) return false;
    char *folder = event->user.data1;
    if (folder && (event->user.code == 3 || (!event->user.code && setup->zip))) {
        setup->zip = true;
        setup->folder = folder;
        start_import(setup, true);
        return true;
    }
    if (!event->user.code && folder) {
        choose_mode(setup, folder);
        return true;
    }
    if (event->user.code != 2) setup->status = LINK_MUSIC_READY;
    else {
#ifdef __ANDROID__
        setup->status = LINK_MUSIC_ERROR;
#else
        log_printf(stderr, LOG_WARNING, "folder dialog: %s; browsing in the game menu\n", folder ? folder : "unavailable");
        setup->zip = false;
        browse(setup);
#endif
    }
    SDL_free(folder);
    return true;
}

uint32_t music_setup_state(MusicSetup *setup)
{
    const int result = SDL_GetAtomicInt(&setup->result);
    if (setup->worker && result == LINK_MUSIC_READY) {
        SDL_WaitThread(setup->worker, NULL);
        setup->worker = NULL;
        if (setup->picker.count) open_folders(setup);
        else {
            close_picker(setup);
            setup->status = LINK_MUSIC_READY;
        }
    } else if (setup->worker && result == LINK_MUSIC_REMOVING) {
        SDL_WaitThread(setup->worker, NULL);
        setup->worker = NULL;
        /* A removal, not the first listing: G reloads its playlist. */
        const bool removed = setup->picker.removing;
        if (removed) {
            setup->removed = true;
            ++setup->revision;
        }
        open_removal(setup, removed);
    } else if (setup->worker && result) {
        /* A failed removal may have deleted part of a copy. */
        const bool removed = setup->picker.removing;
        music_setup_close(setup);
        setup->status = (uint8_t)result;
        if (result == LINK_MUSIC_ADDED || result == LINK_MUSIC_EMPTY || removed) ++setup->revision;
    }
    return setup->revision << 8 | setup->status;
}

void music_setup_close(MusicSetup *setup)
{
    if (setup->worker) SDL_WaitThread(setup->worker, NULL);
    setup->worker = NULL;
    SDL_free(setup->folder);
    setup->folder = NULL;
    close_picker(setup);
}

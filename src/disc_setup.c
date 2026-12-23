/* The startup disc browser needs no game assets. */
#include "disc_setup.h"
#include "port_display.h"
#include "disc_import.h"
#include "game/disc.h"
#include "game/executable_data.h"
#include "wipe/log.h"

#include <SDL3/SDL.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifdef __ANDROID__
#include "android/back.h"
#include <jni.h>
#endif
#ifdef __SWITCH__
#include <switch/runtime/pad.h>
#include <switch/services/applet.h>
#endif

enum { WIDTH = 704, HEIGHT = 396, GLYPH = 8, ROW = 13, COLUMNS = WIDTH / GLYPH - 4, LIST_TOP = 6, LIST_ROWS = 21 };
enum { MODE_TOP = 8, MODE_ROWS = 3, FOOTER = 29 };
enum { NONE, UP, DOWN, PAGE_UP, PAGE_DOWN, CONFIRM, BACK, CANCEL };
typedef enum { PROMPT, DIALOG, BROWSE, MODE, EXTRACT, FAILED } Screen;

#ifdef __SWITCH__
#define KEY_CONFIRM "A"
#define KEY_BACK "B"
#define KEY_CANCEL "+"
#elif defined(__ANDROID__)
#define KEY_CONFIRM "Tap"
#define KEY_BACK "Back"
#define KEY_CANCEL "Back"
#else
#define KEY_CONFIRM "Enter"
#define KEY_BACK "Backspace"
#define KEY_CANCEL "Esc"
#endif

typedef struct { char *name; bool dir; } Item;

typedef struct {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Gamepad *pads[8];
    const char *assets;
    Screen screen;
    bool native_dialog, quit, done, direct, require_image;
    Uint32 dialog_event;
    char dir[4096], image[4096], message[512];
    Item *items;
    unsigned count, cursor, top;
    float scroll, drag_y, drag_scroll;
    bool dragging, scrolled;
    Uint64 scroll_at, selected_at;
    unsigned drawn_cursor;
    int held;           /* gamepad direction being repeated */
    Uint64 repeat_at;
    DiscImport job;
    SDL_Thread *thread;
    SDL_AtomicInt finished;
#ifdef __SWITCH__
    PadState hid;
#endif
} Setup;

static bool is_separator(char c)
{
#ifdef _WIN32
    if (c == '\\') return true;
#endif
    return c == '/';
}

static const char *base_name(const char *path)
{
    const char *name = path;
    for (const char *c = path; *c; ++c)
        if (is_separator(*c) || *c == '\\') name = c + 1;
    return name;
}

static void print_at(Setup *s, float x, float y, float size, const char *line, Uint8 shade)
{
    SDL_SetRenderDrawColor(s->renderer, shade * 3 / 4, shade * 7 / 8, shade, 255);
    if (size != 1) SDL_SetRenderScale(s->renderer, size, size);
    SDL_RenderDebugText(s->renderer, x / size, y / size, line);
    if (size != 1) SDL_SetRenderScale(s->renderer, 1, 1);
}

static void text(Setup *s, int column, int row, const char *string, Uint8 shade)
{
    char line[COLUMNS * 4 + 1];
    const size_t length = SDL_utf8strlen(string), room = (size_t)(COLUMNS + 2 - column);
    if (length > room) {
        for (size_t i = 0; i < length - room + 3; ++i) SDL_StepUTF8(&string, NULL);
        SDL_snprintf(line, sizeof line, "...%s", string);
    } else SDL_strlcpy(line, string, sizeof line);
    print_at(s, column * GLYPH, row * ROW, GLYPH / 8.0f, line, shade);
}

static void list_name(Setup *s, unsigned item, float y, Uint64 now)
{
    const Item *entry = &s->items[item];
    const char *name = entry->name;
    const size_t length = SDL_utf8strlen(name) + entry->dir;
    const bool selected = item == s->cursor;
    const size_t overflow = length > COLUMNS ? length - COLUMNS : 0;
    float offset = 0;
    if (selected && overflow) {
        const Uint64 travel = overflow * GLYPH * 25;
        const Uint64 phase = (now - s->selected_at) % (1800 + travel * 2);
        if (phase >= 900 && phase < 900 + travel) offset = (phase - 900) / 25.0f;
        else if (phase >= 900 + travel && phase < 1800 + travel) offset = overflow * GLYPH;
        else if (phase >= 1800 + travel) offset = (1800 + travel * 2 - phase) / 25.0f;
    }
    const size_t first = (size_t)(offset / GLYPH);
    for (size_t i = 0; i < first; ++i) SDL_StepUTF8(&name, NULL);
    const size_t visible = SDL_min(length - first, !offset && overflow ? COLUMNS - 3 : COLUMNS + 1);
    char line[COLUMNS * 4 + 5];
    char *out = line;
    for (size_t i = 0; i < visible; ++i) {
        if (!*name) { *out++ = '/'; break; }
        const char *start = name;
        SDL_StepUTF8(&name, NULL);
        memcpy(out, start, name - start);
        out += name - start;
    }
    if (!offset && overflow) memcpy(out, "...", 4);
    else *out = '\0';
    print_at(s, 3 * GLYPH + first * GLYPH - offset, y, GLYPH / 8.0f, line,
             selected ? 255 : entry->dir ? 205 : 175);
}

static int wrap(Setup *s, int row, const char *string)
{
    while (*string) {
        size_t n = strlen(string);
        if (n > COLUMNS) {
            n = COLUMNS;
            while (n > COLUMNS / 2 && string[n] != ' ') --n;
        }
        char line[COLUMNS + 1];
        SDL_strlcpy(line, string, n + 1);
        text(s, 2, row++, line, 230);
        string += n;
        while (*string == ' ') ++string;
    }
    return row;
}

static void free_items(Setup *s)
{
    for (unsigned i = 0; i < s->count; ++i) SDL_free(s->items[i].name);
    free(s->items);
    s->items = NULL;
    s->count = s->cursor = s->top = 0;
    s->scroll = 0;
    s->selected_at = s->scroll_at = SDL_GetTicks();
    s->drawn_cursor = 0;
}

static bool add_item(Setup *s, const char *name, bool dir)
{
    if (!(s->count & 63)) {
        Item *grown = realloc(s->items, (s->count + 64) * sizeof *grown);
        if (!grown) return false;
        s->items = grown;
    }
    if (!(s->items[s->count].name = SDL_strdup(name))) return false;
    s->items[s->count++].dir = dir;
    return true;
}

static SDL_EnumerationResult collect(void *data, const char *dir, const char *name)
{
    Setup *s = data;
    char path[sizeof s->dir];
    SDL_PathInfo info;
    const int length = SDL_snprintf(path, sizeof path, "%s%s", dir, name);
    if (length < 0 || (size_t)length >= sizeof path) return SDL_ENUM_CONTINUE;
    if (name[0] == '.' || !SDL_GetPathInfo(path, &info)) return SDL_ENUM_CONTINUE;
    const char *ext = SDL_strrchr(name, '.');
    const bool disc = info.type == SDL_PATHTYPE_FILE && ext && (!SDL_strcasecmp(ext, ".cue") || !SDL_strcasecmp(ext, ".chd") ||
                                                               (!s->require_image && disc_zip_filename(name)));
    if (info.type != SDL_PATHTYPE_DIRECTORY && !disc) return SDL_ENUM_CONTINUE;
    return add_item(s, name, info.type == SDL_PATHTYPE_DIRECTORY) ? SDL_ENUM_CONTINUE : SDL_ENUM_FAILURE;
}

static int by_kind_and_name(const void *a, const void *b)
{
    const Item *x = a, *y = b;
    if (!strcmp(x->name, "..")) return -1;
    if (!strcmp(y->name, "..")) return 1;
    if (x->dir != y->dir) return x->dir ? -1 : 1;
    return SDL_strcasecmp(x->name, y->name);
}

/* The end of the parent in dir, or 0 at a root ("/", "C:\", "sdmc:/"). */
static size_t parent_length(const char *dir)
{
    size_t n = strlen(dir);
    if (n && is_separator(dir[n - 1])) --n;
    while (n && !is_separator(dir[n - 1])) --n;
    return n;
}

static void list_dir(Setup *s)
{
    free_items(s);
    if (parent_length(s->dir)) add_item(s, "..", true);
    s->message[0] = '\0';
    if (!SDL_EnumerateDirectory(s->dir, collect, s)) {
        SDL_strlcpy(s->message, SDL_GetError(), sizeof s->message);
        log_printf(stderr, LOG_WARNING, "%s: %s\n", s->dir, s->message);
    }
    if (s->count > 1) qsort(s->items, s->count, sizeof *s->items, by_kind_and_name);
}

static void browse(Setup *s)
{
    s->screen = BROWSE;
    list_dir(s);
}

static void browser_home(Setup *s)
{
#if defined(__SWITCH__)
    const char *home = "sdmc:/";
#elif defined(__ANDROID__)
    const char *home = "/storage/emulated/0/Download/";
#else
    const char *home = SDL_GetUserFolder(SDL_FOLDER_HOME);
#endif
    SDL_strlcpy(s->dir, home && *home ? home : "/", sizeof s->dir);
    if (!is_separator(s->dir[strlen(s->dir) - 1])) SDL_strlcat(s->dir, "/", sizeof s->dir);
}

#ifdef __ANDROID__
JNIEXPORT void JNICALL Java_org_ship3out_game_ShipActivity_imagePicked(
    JNIEnv *env, jclass activity, jint type, jstring path, jstring error, jboolean zip)
{
    (void)activity;
    SDL_Event event;
    SDL_zero(event);
    event.type = (Uint32)type;
    event.user.code = path ? (zip ? 3 : 0) : error ? 2 : 1;
    jstring value = path ? path : error;
    if (value) {
        const char *text = (*env)->GetStringUTFChars(env, value, NULL);
        if (text) {
            event.user.data1 = SDL_strdup(text);
            (*env)->ReleaseStringUTFChars(env, value, text);
        } else {
            (*env)->ExceptionClear(env);
            event.user.code = 2;
        }
    }
    if (!SDL_PushEvent(&event)) SDL_free(event.user.data1);
}
#else
static void SDLCALL dialog_done(void *data, const char *const *files, int filter)
{
    (void)filter;
    SDL_Event event;
    SDL_zero(event);
    event.type = (Uint32)(uintptr_t)data;
    if (!files) {
        event.user.code = 2;
        event.user.data1 = SDL_strdup(SDL_GetError());
    } else if (files[0]) {
        event.user.data1 = SDL_strdup(files[0]);
        if (!event.user.data1) event.user.code = 2;
    } else {
        event.user.code = 1;
    }
    if (!SDL_PushEvent(&event)) SDL_free(event.user.data1);
}

void disc_picker_open(SDL_Window *window, uint32_t event, DiscPickerKind kind)
{
    void *data = (void *)(uintptr_t)event;
    if (kind == PICK_MUSIC_FOLDER) {
        SDL_ShowOpenFolderDialog(dialog_done, data, window, NULL, false);
    } else {
        static const SDL_DialogFileFilter disc = {"Disc images and ZIP archives", "cue;chd;zip"};
        static const SDL_DialogFileFilter direct = {"Disc images", "cue;chd"};
        static const SDL_DialogFileFilter zip = {"Music ZIP archive", "zip"};
        SDL_ShowOpenFileDialog(dialog_done, data, window, kind == PICK_MUSIC_ZIP ? &zip : kind == PICK_DIRECT ? &direct : &disc, 1, NULL, false);
    }
}
#endif

static void choose(Setup *s)
{
    if (!s->native_dialog) {
        browse(s);
        return;
    }
    s->screen = DIALOG;
#ifdef __ANDROID__
    JNIEnv *env = SDL_GetAndroidJNIEnv();
    if (env && (*env)->PushLocalFrame(env, 2) == 0) {
        jobject activity = SDL_GetAndroidActivity();
        jclass cls = activity ? (*env)->GetObjectClass(env, activity) : NULL;
        jmethodID pick = cls ? (*env)->GetMethodID(env, cls, "pickDiscImage", "(I)V") : NULL;
        if (pick) (*env)->CallVoidMethod(env, activity, pick, (jint)s->dialog_event);
        const bool failed = (*env)->ExceptionCheck(env);
        if (failed) (*env)->ExceptionClear(env);
        (*env)->PopLocalFrame(env, NULL);
        if (pick && !failed) return;
    } else if (env) {
        (*env)->ExceptionClear(env);
    }
    log_printf(stderr, LOG_WARNING, "Android file picker unavailable; browsing in the window\n");
    s->native_dialog = false;
    browse(s);
#else
    disc_picker_open(s->window, s->dialog_event, s->require_image ? PICK_DIRECT : PICK_DISC);
#endif
}

static int SDLCALL import_thread(void *data)
{
    Setup *s = data;
#ifdef __SWITCH__
    /* FLAC encoding is CPU-bound: run at the boost clock while it lasts. */
    appletSetCpuBoostMode(ApmCpuBoostMode_FastLoad);
#endif
    const bool ok = disc_import(&s->job, s->image, s->assets);
#ifdef __SWITCH__
    appletSetCpuBoostMode(ApmCpuBoostMode_Normal);
#endif
    SDL_SetAtomicInt(&s->finished, 1);
    return ok;
}

static void start_import(Setup *s);

static void pick_mode(Setup *s, const char *image, bool archive)
{
    if (!image || SDL_strlcpy(s->image, image, sizeof s->image) >= sizeof s->image) {
        SDL_strlcpy(s->message, image ? "The disc image path is too long." : "Could not read the selected path.",
                    sizeof s->message);
        SDL_strlcpy(s->image, "Disc image", sizeof s->image);
        s->screen = FAILED;
        return;
    }
    s->direct = s->require_image;
    s->message[0] = '\0';
    s->job.zip = archive || disc_zip_filename(image);
    if (s->job.zip) {
        if (s->require_image) {
            SDL_strlcpy(s->message, "ZIP files must be extracted. Choose a loose CUE or CHD for direct play.", sizeof s->message);
            s->screen = FAILED;
        } else start_import(s);
        return;
    }
    s->screen = MODE;
}

bool disc_verify_image(const char *path, char error[512])
{
    DiscImport job = {0};
    ShipDisc disc = {0};
    if (!disc_image_open(&job, path, &disc)) {
        SDL_strlcpy(error, job.error, 512);
        return false;
    }
    ShipFiles files = {.image_disc = &disc};
    ShipExecutableData executable = {0};
    const bool ok = ship_executable_load(&executable, &files, "\\SCES_028.45;1");
    ship_executable_free(&executable);
    ship_disc_close(&disc);
    if (!ok) SDL_strlcpy(error, "Invalid game executable on the selected disc.", 512);
    return ok;
}

static void start_import(Setup *s)
{
    SDL_SetAtomicInt(&s->job.cancel, 0);
    SDL_SetAtomicInt(&s->finished, 0);
    s->job.item[0] = '\0';
    s->screen = EXTRACT;
    log_printf(stderr, LOG_NEUTRAL, "extracting %s into %s\n", s->image, s->assets);
    if (!(s->thread = SDL_CreateThread(import_thread, "disc import", s))) {
        SDL_snprintf(s->message, sizeof s->message, "%s", SDL_GetError());
        s->screen = FAILED;
    }
}

static void open_item(Setup *s)
{
    if (!s->count) return;
    const Item *item = &s->items[s->cursor];
    if (!strcmp(item->name, "..")) {
        s->dir[parent_length(s->dir)] = '\0';
        list_dir(s);
    } else if (item->dir) {
        const size_t n = strlen(s->dir);
        if (strlen(item->name) + 1 >= sizeof s->dir - n)
            SDL_strlcpy(s->message, "The folder path is too long.", sizeof s->message);
        else {
            SDL_snprintf(s->dir + n, sizeof s->dir - n, "%s/", item->name);
            list_dir(s);
        }
    } else {
        char path[sizeof s->image];
        const int length = SDL_snprintf(path, sizeof path, "%s%s", s->dir, item->name);
        if (length < 0 || (size_t)length >= sizeof path)
            SDL_strlcpy(s->message, "The disc image path is too long.", sizeof s->message);
        else pick_mode(s, path, false);
    }
}

static void act(Setup *s, int action)
{
    switch (s->screen) {
    case PROMPT:
    case FAILED:
        if (action == CONFIRM) choose(s);
        else if (action == BACK || action == CANCEL) s->quit = true;
        break;
    case DIALOG:
        break;
    case BROWSE: {
        const unsigned last = s->count ? s->count - 1 : 0;
        if (action == UP) s->cursor = s->cursor ? s->cursor - 1 : last;
        else if (action == DOWN) s->cursor = s->cursor < last ? s->cursor + 1 : 0;
        else if (action == PAGE_UP) s->cursor = s->cursor > LIST_ROWS ? s->cursor - LIST_ROWS : 0;
        else if (action == PAGE_DOWN) s->cursor = s->cursor + LIST_ROWS < last ? s->cursor + LIST_ROWS : last;
        else if (action == CONFIRM) open_item(s);
        else if (action == CANCEL) {
            s->screen = PROMPT;
        }
        else if (action == BACK) {
            const size_t parent = parent_length(s->dir);
            if (!parent) s->screen = PROMPT;
            else {
                s->dir[parent] = '\0';
                list_dir(s);
            }
        }
        break;
    }
    case MODE:
        if (!s->require_image && (action == UP || action == PAGE_UP)) s->direct = false;
        else if (action == DOWN || action == PAGE_DOWN) s->direct = true;
        else if (action == CONFIRM) {
            if (s->direct) s->done = disc_verify_image(s->image, s->message);
            else start_import(s);
        } else if (action == BACK || action == CANCEL) {
            if (s->native_dialog) choose(s);
            else s->screen = BROWSE;
        }
        break;
    case EXTRACT:
        if (action == BACK || action == CANCEL) SDL_SetAtomicInt(&s->job.cancel, 1);
        break;
    }
}

static int key_action(SDL_Keycode key)
{
    switch (key) {
    case SDLK_UP: return UP;
    case SDLK_DOWN: return DOWN;
    case SDLK_PAGEUP: return PAGE_UP;
    case SDLK_PAGEDOWN: return PAGE_DOWN;
    case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: return CONFIRM;
    case SDLK_BACKSPACE: case SDLK_AC_BACK: return BACK;
    case SDLK_ESCAPE: return CANCEL;
    default: return NONE;
    }
}

#ifndef __SWITCH__
static int pad_action(SDL_Gamepad *pad, SDL_GamepadButton button)
{
    switch (button) {
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return UP;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return DOWN;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return PAGE_UP;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return PAGE_DOWN;
    case SDL_GAMEPAD_BUTTON_START: return CANCEL;
    case SDL_GAMEPAD_BUTTON_SOUTH:
    case SDL_GAMEPAD_BUTTON_EAST:
        /* Confirm with A or cross, wherever the pad puts it. */
        switch (SDL_GetGamepadButtonLabel(pad, button)) {
        case SDL_GAMEPAD_BUTTON_LABEL_A: case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return CONFIRM;
        case SDL_GAMEPAD_BUTTON_LABEL_B: case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return BACK;
        default: return button == SDL_GAMEPAD_BUTTON_SOUTH ? CONFIRM : BACK;
        }
    default: return NONE;
    }
}
#endif

static void press(Setup *s, int action)
{
    if (action == UP || action == DOWN) {
        s->held = action;
        s->repeat_at = SDL_GetTicks() + 400;
    }
    act(s, action);
}

#ifdef __SWITCH__
/* sdl3-nx's pads carry no mapping or labels to tell A from B, so read the
 * Nintendo buttons themselves: A confirms, B goes back, + cancels. */
static void poll_hid(Setup *s)
{
    static const struct { u64 buttons; int action; } map[] = {
        {HidNpadButton_A, CONFIRM}, {HidNpadButton_B, BACK}, {HidNpadButton_Plus, CANCEL},
        {HidNpadButton_Up | HidNpadButton_StickLUp, UP}, {HidNpadButton_Down | HidNpadButton_StickLDown, DOWN},
        {HidNpadButton_L | HidNpadButton_ZL, PAGE_UP}, {HidNpadButton_R | HidNpadButton_ZR, PAGE_DOWN},
    };
    padUpdate(&s->hid);
    const u64 down = padGetButtonsDown(&s->hid), up = padGetButtonsUp(&s->hid);
    if (up & (HidNpadButton_Up | HidNpadButton_StickLUp | HidNpadButton_Down | HidNpadButton_StickLDown)) s->held = NONE;
    for (unsigned i = 0; i < SDL_arraysize(map); ++i)
        if (down & map[i].buttons) press(s, map[i].action);
}
#endif

static void handle(Setup *s, const SDL_Event *event)
{
    if (s->dialog_event && event->type == s->dialog_event) {
        char *data = event->user.data1;
        if (event->user.code == 0 || event->user.code == 3) pick_mode(s, data, event->user.code == 3);
        else if (event->user.code == 1) s->screen = PROMPT;
        else {
            log_printf(stderr, LOG_WARNING, "file dialog: %s; browsing in the window\n", data ? data : "unavailable");
            s->native_dialog = false;
            browse(s);
        }
        SDL_free(data);
        return;
    }
    switch (event->type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        s->quit = true;
        break;
    case SDL_EVENT_KEY_DOWN: {
        const int action = key_action(event->key.key);
        if (!event->key.repeat || (action >= UP && action <= PAGE_DOWN)) act(s, action);
        break;
    }
    case SDL_EVENT_MOUSE_WHEEL:
        if (s->screen == BROWSE && event->wheel.y) {
            const bool up = (event->wheel.y > 0) != (event->wheel.direction == SDL_MOUSEWHEEL_FLIPPED);
            if (up ? s->cursor > 0 : s->count && s->cursor < s->count - 1)
                act(s, up ? UP : DOWN);
        }
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        SDL_Event down = *event;
        if (s->screen == BROWSE && down.button.which == SDL_TOUCH_MOUSEID &&
            SDL_ConvertEventToRenderCoordinates(s->renderer, &down) &&
            down.button.y >= LIST_TOP * ROW && down.button.y < (LIST_TOP + LIST_ROWS) * ROW) {
            s->dragging = true;
            s->scrolled = false;
            s->drag_y = down.button.y;
            s->drag_scroll = s->scroll;
        }
        break;
    }
    case SDL_EVENT_MOUSE_MOTION: {
        SDL_Event motion = *event;
        if (!s->dragging || motion.motion.which != SDL_TOUCH_MOUSEID ||
            !SDL_ConvertEventToRenderCoordinates(s->renderer, &motion)) break;
        const float delta = s->drag_y - motion.motion.y;
        if (s->scrolled || SDL_fabsf(delta) >= ROW / 2) {
            s->scrolled = true;
            const unsigned max_top = s->count > LIST_ROWS ? s->count - LIST_ROWS : 0;
            s->scroll = SDL_clamp(s->drag_scroll + delta, 0, max_top * (float)ROW);
            s->top = (unsigned)(s->scroll / ROW + 0.5f);
            s->cursor = SDL_clamp(s->cursor, s->top, s->top + LIST_ROWS - 1);
        }
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        SDL_Event tap = *event; /* SDL turns the primary touch into mouse events. */
        if (tap.button.which == SDL_TOUCH_MOUSEID) {
            s->dragging = false;
            if (s->scrolled) {
                s->scrolled = false;
                break;
            }
        }
        if (tap.button.button == SDL_BUTTON_LEFT && SDL_ConvertEventToRenderCoordinates(s->renderer, &tap) &&
            tap.button.x >= 0 && tap.button.x < WIDTH && tap.button.y >= 0 && tap.button.y < HEIGHT) {
            const int row = (int)tap.button.y / ROW;
            if (s->screen == PROMPT || s->screen == FAILED) act(s, CONFIRM);
            else if (s->screen == MODE) {
                if (row >= MODE_TOP && row < MODE_TOP + (s->require_image ? 1 : 2) * MODE_ROWS) {
                    s->direct = s->require_image || row >= MODE_TOP + MODE_ROWS;
                    act(s, CONFIRM);
                } else if (row >= FOOTER) act(s, BACK);
            } else if (s->screen == BROWSE) {
                if (row >= LIST_TOP && row < LIST_TOP + LIST_ROWS) {
                    const unsigned item = (unsigned)((tap.button.y - LIST_TOP * ROW + s->scroll) / ROW);
                    if (item < s->count) {
                        s->cursor = item;
                        act(s, CONFIRM);
                    }
                } else if (row >= FOOTER) {
                    act(s, BACK);
                }
            } else if (s->screen == EXTRACT && row >= FOOTER) act(s, BACK);
        }
        break;
    }
#ifndef __SWITCH__
    case SDL_EVENT_GAMEPAD_ADDED:
        for (unsigned i = 0; i < SDL_arraysize(s->pads); ++i)
            if (!s->pads[i]) {
                s->pads[i] = SDL_OpenGamepad(event->gdevice.which);
                break;
            }
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        press(s, pad_action(SDL_GetGamepadFromID(event->gbutton.which), event->gbutton.button));
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        s->held = NONE;
        break;
#endif
    default:
        break;
    }
}

static void draw(Setup *s)
{
    SDL_SetRenderDrawColor(s->renderer, 12, 14, 22, 255);
    SDL_RenderClear(s->renderer);
    text(s, 2, 1, "S H I P 3 O U T   /   S E T U P", 156);
    print_at(s, 2 * GLYPH, 2 * ROW - 2, 2, "GAME SOURCE", 255);
    SDL_SetRenderDrawColor(s->renderer, 65, 105, 150, 255);
    SDL_RenderLine(s->renderer, 2 * GLYPH, 3 * ROW + 3, WIDTH - 2 * GLYPH, 3 * ROW + 3);
    switch (s->screen) {
    case PROMPT:
    case DIALOG:
        text(s, 2, 4, s->require_image ? "Select the disc image to play." : "Choose the game source for", 230);
        text(s, 4, 5, s->assets, 160);
#ifdef __ANDROID__
        text(s, 2, 7, s->require_image ? "Choose a CUE or CHD disc image." : "Choose a CUE, CHD or disc ZIP.", 230);
        text(s, 2, 8, "For a CUE, allow access to the folder with its BIN files.", 230);
#else
        text(s, 2, 7, "Choose your disc image:", 230);
        text(s, 4, 8, "a .cue sheet with its .bin file, one or one per track", 230);
        text(s, 4, 9, s->require_image ? "or a .chd image" : "a .chd image, or a .zip containing either", 230);
#endif
        if (!s->require_image) text(s, 2, 11, "ZIPs are extracted. Loose images can also be played directly.", 140);
        text(s, 2, FOOTER, s->screen == DIALOG ? "Choose the image in the file dialog."
                                           : "[" KEY_CONFIRM "] Choose disc image   [" KEY_BACK "] Quit", 200);
        break;
    case BROWSE: {
        text(s, 2, 4, s->dir, 160);
        if (*s->message) text(s, 2, 5, s->message, 200);
        if (s->cursor < s->top) s->top = s->cursor;
        if (s->cursor >= s->top + LIST_ROWS) s->top = s->cursor - LIST_ROWS + 1;
        if (!s->count) text(s, 4, LIST_TOP, "(no folders or disc images here)", 140);
        const Uint64 now = SDL_GetTicks();
        if (s->cursor != s->drawn_cursor) {
            s->selected_at = now;
            s->drawn_cursor = s->cursor;
        }
        const float target = s->top * (float)ROW;
        const float elapsed = (float)(now - s->scroll_at);
        s->scroll_at = now;
        if (!s->dragging) {
            s->scroll += (target - s->scroll) * (1 - SDL_expf(-elapsed / 65));
            if (SDL_fabsf(target - s->scroll) < 0.5f) s->scroll = target;
        }
        const unsigned first = (unsigned)(s->scroll / ROW);
        SDL_SetRenderClipRect(s->renderer, &(SDL_Rect){2 * GLYPH, LIST_TOP * ROW,
                                                      WIDTH - 4 * GLYPH, LIST_ROWS * ROW});
        for (unsigned i = first; i < s->count && i <= first + LIST_ROWS; ++i) {
            const float y = (LIST_TOP + i) * (float)ROW - s->scroll;
            const float top = SDL_max(y, LIST_TOP * ROW);
            const float bottom = SDL_min(y + ROW, (LIST_TOP + LIST_ROWS) * ROW);
            if (bottom <= top) continue;
            if (i == s->cursor) {
                SDL_SetRenderDrawColor(s->renderer, 28, 51, 83, 255);
                SDL_RenderFillRect(s->renderer, &(SDL_FRect){12, top, WIDTH - 24, bottom - top});
            }
            list_name(s, i, y + 2, now);
        }
        SDL_SetRenderClipRect(s->renderer, NULL);
        text(s, 2, FOOTER, "[" KEY_CONFIRM "] Open   [" KEY_BACK "] Up   [" KEY_CANCEL "] Back", 200);
        break;
    }
    case MODE: {
        text(s, 2, 4, base_name(s->image), 230);
        text(s, 2, 6, s->require_image ? "Confirm the disc image" : "How would you like to play?", 230);
        const int row = MODE_TOP + (s->direct && !s->require_image ? MODE_ROWS : 0);
        SDL_SetRenderDrawColor(s->renderer, 28, 51, 83, 255);
        SDL_RenderFillRect(s->renderer, &(SDL_FRect){12, (float)(row * ROW), WIDTH - 24, MODE_ROWS * ROW});
        text(s, 2, row, ">", 255);
        if (!s->require_image) {
            text(s, 3, MODE_TOP, "Extract and play", 255);
            text(s, 5, MODE_TOP + 1, "Copy the game once for future launches.", 200);
        }
        const int direct_row = s->require_image ? MODE_TOP : MODE_TOP + MODE_ROWS;
        text(s, 3, direct_row, "Play from image", 255);
        text(s, 5, direct_row + 1, "Read the image without extracting.", 200);
        if (*s->message) wrap(s, 16, s->message);
        text(s, 2, FOOTER, "[" KEY_CONFIRM "] Select   [" KEY_BACK "] Back", 157);
        break;
    }
    case EXTRACT: {
        char line[COLUMNS + 1];
        SDL_snprintf(line, sizeof line, "Extracting %s", base_name(s->image));
        text(s, 2, 4, line, 230);
        SDL_LockMutex(s->job.lock);
        SDL_strlcpy(line, s->job.item, sizeof line);
        SDL_UnlockMutex(s->job.lock);
        text(s, 2, 6, line, 160);
        const int total = SDL_GetAtomicInt(&s->job.total), done = SDL_GetAtomicInt(&s->job.done);
        const float part = total > 0 ? SDL_min(1.0f, (float)done / (float)total) : 0.0f;
        SDL_SetRenderDrawColor(s->renderer, 50, 54, 66, 255);
        SDL_RenderFillRect(s->renderer, &(SDL_FRect){16, 8 * ROW, WIDTH - 32, ROW});
        SDL_SetRenderDrawColor(s->renderer, 60, 140, 220, 255);
        SDL_RenderFillRect(s->renderer, &(SDL_FRect){16, 8 * ROW, (WIDTH - 32) * part, ROW});
        SDL_snprintf(line, sizeof line, "%d%%", (int)(part * 100));
        text(s, 2, 10, line, 230);
        text(s, 2, 28, SDL_GetAtomicInt(&s->job.cancel) ? "Cancelling..." : "[" KEY_BACK "] Cancel", 200);
        break;
    }
    case FAILED: {
        char line[COLUMNS + 1];
        SDL_snprintf(line, sizeof line, "%s could not be used:", base_name(s->image));
        text(s, 2, 4, line, 230);
        wrap(s, 6, s->message);
        text(s, 2, 28, "[" KEY_CONFIRM "] Choose another   [" KEY_BACK "] Quit", 200);
        break;
    }
    }
    SDL_RenderPresent(s->renderer);
}

static bool open_window(Setup *s)
{
#ifdef __SWITCH__
    /* As in main.c: no EGL surface beside deko3d, so SDL_GPU draws. */
    const bool handheld = appletGetOperationMode() == AppletOperationMode_Handheld;
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, "ship3out");
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, handheld ? 1280 : 1920);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, handheld ? 720 : 1080);
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_RESIZABLE_BOOLEAN, true);
    SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_EXTERNAL_GRAPHICS_CONTEXT_BOOLEAN, true);
    s->window = props ? SDL_CreateWindowWithProperties(props) : NULL;
    SDL_DestroyProperties(props);
    const char *driver = "gpu";
#elif defined(__ANDROID__)
    s->window = SDL_CreateWindow("ship3out", 2 * WIDTH, 2 * HEIGHT, SDL_WINDOW_FULLSCREEN);
    const char *driver = NULL;
#else
    s->window = port_create_window("ship3out", 2 * WIDTH, 2 * HEIGHT, SDL_WINDOW_RESIZABLE | (SDL_getenv("SHIP3OUT_DISPLAY") ? SDL_WINDOW_FULLSCREEN : 0));
    const char *driver = NULL;
#endif
    if (s->window) s->renderer = SDL_CreateRenderer(s->window, driver);
    if (!s->renderer) return false;
    SDL_SetRenderVSync(s->renderer, 1);
    return SDL_SetRenderLogicalPresentation(s->renderer, WIDTH, HEIGHT, SDL_LOGICAL_PRESENTATION_LETTERBOX);
}

bool disc_setup(const char *assets, char *image, size_t image_size, bool *direct, bool require_image)
{
    if (!image_size) return false;
    image[0] = '\0';
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        log_printf(stderr, LOG_DIFFERENCE, "SDL_Init: %s\n", SDL_GetError());
        return false;
    }
    Setup *s = calloc(1, sizeof *s);
    if (!s) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD);
        return false;
    }
    s->require_image = require_image;
    if (!(s->job.lock = SDL_CreateMutex()) || !open_window(s)) {
        log_printf(stderr, LOG_DIFFERENCE, "game source window: %s\n", SDL_GetError());
        s->quit = true;
    } else {
        s->assets = assets;
        browser_home(s);
#ifdef __SWITCH__
        padInitializeDefault(&s->hid);
#else
        s->dialog_event = SDL_RegisterEvents(1);
        s->native_dialog = s->dialog_event != 0;
#endif
        choose(s);
    }
    while (!s->quit && !s->done) {
        ship_poll_activation(s->window);
        SDL_Event event;
#ifdef __ANDROID__
        if (ship_android_take_back()) act(s, CANCEL);
#endif
        while (!s->quit && !s->done && SDL_PollEvent(&event)) handle(s, &event);
        if (s->quit || s->done) break;
#ifdef __SWITCH__
        poll_hid(s);
#endif
        if (s->held != NONE && SDL_GetTicks() >= s->repeat_at) {
            act(s, s->held);
            s->repeat_at = SDL_GetTicks() + 60;
        }
        if (s->thread && SDL_GetAtomicInt(&s->finished)) {
            int ok = 0;
            SDL_WaitThread(s->thread, &ok);
            s->thread = NULL;
            if (ok) s->done = true;
            else if (SDL_GetAtomicInt(&s->job.cancel)) s->screen = s->native_dialog ? PROMPT : BROWSE;
            else {
                log_printf(stderr, LOG_WARNING, "%s: %s\n", s->image, s->job.error);
                SDL_strlcpy(s->message, s->job.error, sizeof s->message);
                s->screen = FAILED;
            }
        }
        if (!s->done) draw(s);
    }
    bool done = s->done;
    if (done) {
        *direct = s->direct;
        if (SDL_strlcpy(image, s->job.zip ? "" : s->image, image_size) >= image_size) {
            log_printf(stderr, LOG_DIFFERENCE, "game source: selected image path is too long\n");
            image[0] = '\0';
            done = false;
        }
    }
    if (s->thread) {
        SDL_SetAtomicInt(&s->job.cancel, 1);
        SDL_WaitThread(s->thread, NULL);
    }
    for (unsigned i = 0; i < SDL_arraysize(s->pads); ++i) SDL_CloseGamepad(s->pads[i]);
    free_items(s);
    SDL_DestroyRenderer(s->renderer);
    SDL_DestroyWindow(s->window);
    SDL_DestroyMutex(s->job.lock);
    free(s);
    SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD);
    if (!done) log_printf(stderr, LOG_NEUTRAL, "game source: closed without a disc\n");
    return done;
}

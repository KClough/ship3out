#define _POSIX_C_SOURCE 200809L
#include "music_source.h"
#include "disc.h"
#include "music_decode.h"
#include "wipe/link.h"
#include "wipe/log.h"
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif !defined(__SWITCH__)
#include <sys/stat.h>
#endif
#ifdef __ANDROID__
#include <jni.h>
#endif

/* Ignore symlinks and reparse points inside a dropped folder. */
static SDL_PathType path_type(const char *path)
{
#if defined(_WIN32)
    wchar_t *wide = (wchar_t *)SDL_iconv_string("UTF-16LE", "UTF-8", path, SDL_strlen(path) + 1);
    if (!wide) return SDL_PATHTYPE_NONE;
    const DWORD flags = GetFileAttributesW(wide);
    SDL_free(wide);
    if (flags == INVALID_FILE_ATTRIBUTES || (flags & FILE_ATTRIBUTE_REPARSE_POINT)) return SDL_PATHTYPE_NONE;
    return flags & FILE_ATTRIBUTE_DIRECTORY ? SDL_PATHTYPE_DIRECTORY : SDL_PATHTYPE_FILE;
#elif defined(__SWITCH__)
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) ? info.type : SDL_PATHTYPE_NONE;
#else
    struct stat info;
    if (lstat(path, &info)) return SDL_PATHTYPE_NONE;
    return S_ISDIR(info.st_mode) ? SDL_PATHTYPE_DIRECTORY : S_ISREG(info.st_mode) ? SDL_PATHTYPE_FILE : SDL_PATHTYPE_OTHER;
#endif
}

static char *normalized_folder(const char *folder)
{
    char *path = SDL_strdup(folder);
    if (!path) return NULL;
    size_t length = SDL_strlen(path);
#ifdef _WIN32
    for (size_t i = 0; i < length; ++i) if (path[i] == '\\') path[i] = '/';
#endif
    while (length > 1 && path[length - 1] == '/' && path[length - 2] != ':') path[--length] = '\0';
    return path;
}

typedef struct Directory {
    struct Directory *next;
    char *path;
} Directory;

typedef struct {
    ShipMusicFileVisitor visit;
    void *context;
    const char *current, *base, *skip;
    size_t prefix;
    Directory *pending;
} Walk;

static bool push_directory(Walk *walk, char *path)
{
    Directory *dir = SDL_malloc(sizeof *dir);
    if (!dir) return false;
    *dir = (Directory){walk->pending, path};
    walk->pending = dir;
    return true;
}

static SDL_EnumerationResult SDLCALL visit_file(void *data, const char *directory, const char *name)
{
    (void)directory;
    Walk *walk = data;
    char *path;
    const size_t length = SDL_strlen(walk->current);
    const char *separator = walk->current[length - 1] == '/' ? "" : "/";
    if (SDL_asprintf(&path, "%s%s%s", walk->current, separator, name) < 0) return SDL_ENUM_FAILURE;
    bool ok = true;
    switch (path_type(path)) {
    case SDL_PATHTYPE_DIRECTORY:
        if (walk->skip && !SDL_strcmp(name, walk->skip)) break;
        if (push_directory(walk, path)) return SDL_ENUM_CONTINUE;
        ok = false;
        break;
    case SDL_PATHTYPE_FILE:
        if (ship_music_decode_supported(name)) {
            char *relative;
            ok = SDL_asprintf(&relative, "%s/%s", walk->base, path + walk->prefix) >= 0;
            if (ok) {
                ok = walk->visit(walk->context, path, relative);
                SDL_free(relative);
            }
        }
        break;
    default: break;
    }
    SDL_free(path);
    return ok ? SDL_ENUM_CONTINUE : SDL_ENUM_FAILURE;
}

#ifdef __ANDROID__
static bool visit_documents(const char *folder, ShipMusicFileVisitor visit, void *context)
{
    JNIEnv *env = SDL_GetAndroidJNIEnv();
    if (!env) return false;
    if ((*env)->PushLocalFrame(env, 5) < 0) {
        (*env)->ExceptionClear(env);
        return false;
    }
    jobject activity = SDL_GetAndroidActivity();
    jclass cls = activity ? (*env)->GetObjectClass(env, activity) : NULL;
    jmethodID enumerate = cls ? (*env)->GetMethodID(env, cls, "musicDocuments", "(Ljava/lang/String;)[B") : NULL;
    jstring tree = enumerate ? (*env)->NewStringUTF(env, folder) : NULL;
    jbyteArray result = tree ? (*env)->CallObjectMethod(env, activity, enumerate, tree) : NULL;
    bool ok = result && !(*env)->ExceptionCheck(env);
    if (ok) {
        const jsize length = (*env)->GetArrayLength(env, result);
        jbyte *bytes = (*env)->GetByteArrayElements(env, result, NULL);
        ok = bytes != NULL;
        if (bytes) {
            const char *name = (const char *)bytes, *end = name + length;
            while (ok && name < end) {
                const char *uri = name + SDL_strlen(name) + 1;
                if (ship_music_decode_supported(name)) ok = visit(context, uri, name);
                name = uri + SDL_strlen(uri) + 1;
            }
            (*env)->ReleaseByteArrayElements(env, result, bytes, JNI_ABORT);
        }
    }
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    (*env)->PopLocalFrame(env, NULL);
    return ok;
}
#endif

static bool visit_folder(const char *folder, const char *skip, ShipMusicFileVisitor visit, void *context)
{
#ifdef __ANDROID__
    if (!SDL_strncmp(folder, "content://", 10)) return visit_documents(folder, visit, context);
#endif
    char *root = normalized_folder(folder);
    if (!root) return false;
    const size_t length = SDL_strlen(root);
    const char *base = SDL_strrchr(root, '/');
    base = base ? base + 1 : root;
    Walk walk = {.visit = visit, .context = context, .base = *base ? base : "Music", .skip = skip,
                 .prefix = length + (length && root[length - 1] != '/')};
    /* The root owns the basename until every pending directory is visited. */
    bool ok = path_type(root) == SDL_PATHTYPE_DIRECTORY && push_directory(&walk, root);
    while (walk.pending) {
        Directory *dir = walk.pending;
        walk.pending = dir->next;
        walk.current = dir->path;
        if (ok) ok = SDL_EnumerateDirectory(walk.current, visit_file, &walk);
        if (dir->path != root) SDL_free(dir->path);
        SDL_free(dir);
    }
    SDL_free(root);
    return ok;
}

bool ship_music_visit_folder(const char *folder, ShipMusicFileVisitor visit, void *context)
{
    return visit_folder(folder, NULL, visit, context);
}

/* Each source has its own catalog. The key in the file detects a hash collision;
 * the final empty path detects torn/truncated writes. */
static const char catalog_magic[] = "SHIP3OUT MUSIC 1";

static char *cache_path(const char *assets, const char *folder, const char *extension)
{
    Uint64 hash = 14695981039346656037ULL;
    for (const unsigned char *p = (const unsigned char *)folder; *p; ++p)
        hash = (hash ^ *p) * 1099511628211ULL;
    char *path;
    return SDL_asprintf(&path, "%s/.music-cache/%016llx%s", assets, (unsigned long long)hash, extension) < 0
        ? NULL : path;
}

static bool save_cache(const char *assets, const char *path, const void *data, size_t length)
{
    char *directory = NULL, *temp = NULL;
    const bool ok = SDL_asprintf(&directory, "%s/.music-cache", assets) >= 0 &&
        SDL_asprintf(&temp, "%s.%llu-%llu.tmp", path, (unsigned long long)SDL_GetCurrentThreadID(),
                     (unsigned long long)SDL_GetPerformanceCounter()) >= 0 &&
        SDL_CreateDirectory(directory) && SDL_SaveFile(temp, data, length) && SDL_RenamePath(temp, path);
    if (!ok && temp) SDL_RemovePath(temp);
    SDL_free(temp);
    SDL_free(directory);
    return ok;
}

typedef struct {
    SDL_IOStream *io;
    ShipMusicFileVisitor visit;
    void *context;
    size_t count;
} Catalog;

static bool catalog_file(void *data, const char *path, const char *relative)
{
    Catalog *catalog = data;
    const size_t a = SDL_strlen(path) + 1, b = SDL_strlen(relative) + 1;
    if (SDL_WriteIO(catalog->io, path, a) != a || SDL_WriteIO(catalog->io, relative, b) != b) return false;
    ++catalog->count;
    return !catalog->visit || catalog->visit(catalog->context, path, relative);
}

static bool rebuild_catalog(const char *assets, const char *folder, const char *path,
                            ShipMusicFileVisitor visit, void *context, size_t *count)
{
    SDL_IOStream *io = SDL_IOFromDynamicMem();
    if (!io) return false;
    Catalog catalog = {.io = io, .visit = visit, .context = context};
    const size_t key = SDL_strlen(folder) + 1;
    const bool scanned = SDL_WriteIO(io, catalog_magic, sizeof catalog_magic) == sizeof catalog_magic &&
        SDL_WriteIO(io, folder, key) == key && ship_music_visit_folder(folder, catalog_file, &catalog) &&
        SDL_WriteU8(io, 0);
    if (count) *count = catalog.count;
    const bool saved = scanned && save_cache(assets, path,
        SDL_GetPointerProperty(SDL_GetIOProperties(io), SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER, NULL),
        (size_t)SDL_TellIO(io));
    SDL_CloseIO(io);
    return visit ? scanned : saved;
}

static bool catalog_valid(const char *data, size_t length, const char *folder, size_t header)
{
    if (length <= header || SDL_memcmp(data, catalog_magic, sizeof catalog_magic) ||
        SDL_memcmp(data + sizeof catalog_magic, folder, header - sizeof catalog_magic)) return false;
    const char *end = data + length;
    for (const char *p = data + header; p < end;) {
        if (!*p) return p == end - 1;
        const char *relative = memchr(p, 0, end - p);
        if (!relative || ++relative == end || !*relative) return false;
        const char *stop = memchr(relative, 0, end - relative);
        const char *separator = stop ? SDL_strchr(relative, '/') : NULL;
        if (!separator || separator == relative || separator + 1 == stop) return false;
        p = stop + 1;
    }
    return false;
}

static bool cached_file_exists(const char *path)
{
#ifdef __ANDROID__
    if (!SDL_strncmp(path, "content://", 10)) {
        SDL_IOStream *io = SDL_IOFromFile(path, "rb");
        if (!io) return false;
        SDL_CloseIO(io);
        return true;
    }
#endif
    return path_type(path) == SDL_PATHTYPE_FILE;
}

/* <hash>.ignore holds the linked folder, then the tracks and subfolders Remove Music took out. */
static char *load_ignored(const char *path, const char *folder, size_t *size)
{
    char *data = SDL_LoadFile(path, size);
    const size_t key = SDL_strlen(folder) + 1;
    if (data && (*size < key || data[*size - 1] || SDL_memcmp(data, folder, key))) {
        SDL_free(data);
        return NULL;
    }
    return data;
}

typedef struct {
    ShipMusicFileVisitor visit;
    void *context;
    const char *ignored, *end;
} Ignored;

static bool visit_kept(void *data, const char *path, const char *relative)
{
    const Ignored *ignored = data;
    for (const char *folder = ignored->ignored; folder < ignored->end; folder += SDL_strlen(folder) + 1) {
        const size_t length = SDL_strlen(folder);
        if (!SDL_strncmp(relative, folder, length) && (!relative[length] || relative[length] == '/')) return true;
    }
    return ignored->visit(ignored->context, path, relative);
}

bool ship_music_visit_cached(const char *assets, const char *folder, bool verify_files, ShipMusicFileVisitor visit, void *context)
{
    char *path = cache_path(assets, folder, ".index");
    if (!path) return ship_music_visit_folder(folder, visit, context);
    size_t length, ignored_size;
    char *ignore = cache_path(assets, folder, ".ignore");
    char *skipped = ignore ? load_ignored(ignore, folder, &ignored_size) : NULL;
    SDL_free(ignore);
    const size_t key = SDL_strlen(folder) + 1, header = sizeof catalog_magic + key;
    Ignored ignored = {.visit = visit, .context = context};
    if (skipped) {
        ignored.ignored = skipped + key;
        ignored.end = skipped + ignored_size;
        visit = visit_kept;
        context = &ignored;
    }
    char *data = SDL_LoadFile(path, &length);
    bool ok = true;
    if (data && catalog_valid(data, length, folder, header)) {
        char *out = data + header;
        for (char *p = out; *p && ok;) {
            const char *relative = p + SDL_strlen(p) + 1;
            char *next = p + (relative - p + SDL_strlen(relative) + 1);
            if (!verify_files || cached_file_exists(p)) {
                if (ship_music_decode_supported(relative)) ok = visit(context, p, relative);
                if (out != p) SDL_memmove(out, p, next - p);
                out += next - p;
            }
            p = next;
        }
        if (ok && out != data + length - 1) {
            *out = 0;
            save_cache(assets, path, data, out - data + 1);
        }
    } else ok = rebuild_catalog(assets, folder, path, visit, context, NULL);
    SDL_free(data);
    SDL_free(skipped);
    SDL_free(path);
    return ok;
}

static char *source_index(const char *assets, size_t *size)
{
    char *path;
    if (SDL_asprintf(&path, "%s/music-sources", assets) < 0) return NULL;
    char *data = SDL_LoadFile(path, size);
    SDL_free(path);
    return data;
}

void ship_music_sources_visit(const char *assets, ShipMusicFolderVisitor visit, void *context)
{
    size_t size;
    char *data = source_index(assets, &size);
    if (!data) return;
    for (size_t i = 1; i < size;) {
        size_t next = i + SDL_strlen(data + i);
        if (next == size || (next != i && !visit(context, data + i))) break;
        i = next + 1;
    }
    SDL_free(data);
}

bool ship_music_copy_preferred(const char *assets)
{
    size_t size;
    char *data = source_index(assets, &size);
    const bool copy = !data || !size || data[0] != 'P';
    SDL_free(data);
    return copy;
}

static bool save_sources(const char *assets, const char *data, size_t size)
{
    char *path = NULL, *temp = NULL;
    const bool ok = SDL_asprintf(&path, "%s/music-sources", assets) >= 0 &&
                    SDL_asprintf(&temp, "%s.tmp", path) >= 0 && SDL_CreateDirectory(assets) &&
                    SDL_SaveFile(temp, data, size) && SDL_RenamePath(temp, path);
    if (temp && !ok) SDL_RemovePath(temp);
    SDL_free(temp);
    SDL_free(path);
    return ok;
}

static bool save_source(const char *assets, const char *folder, bool copy)
{
    size_t size = 0;
    char *old = source_index(assets, &size);
    if (!old || (size > 1 && old[size - 1])) size = 0;
    if (!copy) {
        for (size_t i = 1; i < size; i += SDL_strlen(old + i) + 1)
            if (!SDL_strcmp(old + i, folder)) { folder = NULL; break; }
    }
    if (!size) size = 1;
    const size_t length = !copy && folder ? SDL_strlen(folder) + 1 : 0;
    char *data = SDL_realloc(old, size + length);
    if (!data) {
        SDL_free(old);
        return false;
    }
    data[0] = copy ? 'C' : 'P';
    if (length) SDL_memcpy(data + size, folder, length);
    const bool ok = save_sources(assets, data, size + length);
    SDL_free(data);
    return ok;
}

typedef struct {
    const char *stage;
    char *base;
    size_t count;
} Import;

static bool import_file(void *data, const char *path, const char *relative)
{
    Import *import = data;
    const char *name = SDL_strchr(relative, '/');
    if (!import->base) import->base = SDL_strndup(relative, name - relative);
    char *target;
    if (!import->base || SDL_asprintf(&target, "%s%s", import->stage, name) < 0) return false;
    char *slash = SDL_strrchr(target, '/');
    *slash = '\0';
    bool ok = SDL_CreateDirectory(target);
    *slash = '/';
#ifdef __ANDROID__
    if (ok && !SDL_strncmp(path, "content://", 10)) {
        SDL_IOStream *from = SDL_IOFromFile(path, "rb");
        SDL_IOStream *to = from ? SDL_IOFromFile(target, "wb") : NULL;
        ok = to != NULL;
        if (to) {
            char bytes[32768];
            size_t got;
            while (ok && (got = SDL_ReadIO(from, bytes, sizeof bytes)) != 0)
                ok = SDL_WriteIO(to, bytes, got) == got;
            ok = SDL_CloseIO(to) && ok && SDL_GetIOStatus(from) == SDL_IO_STATUS_EOF;
        }
        if (from) SDL_CloseIO(from);
    } else
#endif
    if (ok) ok = SDL_CopyFile(path, target);
    SDL_free(target);
    if (ok) ++import->count;
    return ok;
}

static SDL_EnumerationResult SDLCALL remove_entry(void *unused, const char *dir, const char *name)
{
    (void)unused;
    char *path;
    if (SDL_asprintf(&path, "%s%s", dir, name) < 0) return SDL_ENUM_FAILURE;
    if (path_type(path) == SDL_PATHTYPE_DIRECTORY) SDL_EnumerateDirectory(path, remove_entry, NULL);
    const bool ok = SDL_RemovePath(path);
    SDL_free(path);
    return ok ? SDL_ENUM_CONTINUE : SDL_ENUM_FAILURE;
}

static bool remove_copy(const char *path)
{
    SDL_EnumerateDirectory(path, remove_entry, NULL);
    return SDL_RemovePath(path);
}

static char *copied_name(const char *map, const char *selected)
{
    size_t size;
    char *data = SDL_LoadFile(map, &size);
    if (!data) return NULL;
    const size_t key = SDL_strlen(selected) + 1;
    char *name = data + SDL_min(key, size);
    if (size <= key + 1 || data[size - 1] || SDL_memcmp(data, selected, key) ||
        size != key + SDL_strlen(name) + 1 || name[0] == '.' ||
        SDL_strchr(name, '/') || SDL_strchr(name, '\\') || SDL_strchr(name, ':')) {
        SDL_free(data);
        return NULL;
    }
    SDL_memmove(data, name, size - key);
    return data;
}

static bool remember_copy(const char *assets, const char *map, const char *selected, const char *name)
{
    const size_t key = SDL_strlen(selected) + 1, length = SDL_strlen(name) + 1;
    char *data = SDL_malloc(key + length);
    if (!data) return false;
    SDL_memcpy(data, selected, key);
    SDL_memcpy(data + key, name, length);
    const bool ok = save_cache(assets, map, data, key + length);
    SDL_free(data);
    return ok;
}

static int add_source(const char *assets, const char *folder, bool copy, ShipMusicUnpack unpack)
{
    char *selected = normalized_folder(folder);
    char *stage = NULL, *target = NULL, *music = NULL, *index = NULL;
    char *map = NULL, *name = NULL, *backup = NULL;
    bool staged = false, displaced = false;
    Import import = {0};
    int result = LINK_MUSIC_ERROR;
    if (!selected) goto done;
    if (!copy) {
        index = cache_path(assets, selected, ".index");
        size_t count;
        if (!index || !rebuild_catalog(assets, selected, index, NULL, NULL, &count)) goto done;
        if (count && !save_source(assets, selected, false)) goto done;
        result = count ? LINK_MUSIC_ADDED : LINK_MUSIC_EMPTY;
        /* Adding the folder again brings back what Remove Music took out of it. */
        char *ignore = count ? cache_path(assets, selected, ".ignore") : NULL;
        if (ignore) SDL_RemovePath(ignore);
        SDL_free(ignore);
        goto done;
    }
    if (SDL_asprintf(&music, "%s/music", assets) < 0 || !SDL_CreateDirectory(music)) goto done;
    map = cache_path(assets, selected, ".copy");
    index = cache_path(assets, music, ".index");
    if (!map || !index ||
        SDL_asprintf(&stage, "%s/.music-copy-%llu", assets, (unsigned long long)SDL_GetPerformanceCounter()) < 0 ||
        path_type(stage) != SDL_PATHTYPE_NONE || !SDL_CreateDirectory(stage)) goto done;
    staged = true;
    import.stage = stage;
    if (unpack) {
        int status = unpack(selected, stage);
        if (status != LINK_MUSIC_ADDED) { result = status; goto done; }
        import.count = 1;
        import.base = SDL_strdup("Music ZIP");
        if (!import.base) goto done;
    } else if (!visit_folder(selected, SDL_strrchr(stage, '/') + 1, import_file, &import)) goto done;
    name = copied_name(map, selected);
    if (!name && !import.count) {
        result = LINK_MUSIC_EMPTY;
        goto done;
    }
    if (SDL_asprintf(&target, "%s/%s", music, name ? name : import.base) < 0) goto done;
    if (name) {
        if (path_type(target) != SDL_PATHTYPE_NONE) {
            if (SDL_asprintf(&backup, "%s.old", stage) < 0 || !SDL_RenamePath(target, backup)) goto done;
            displaced = true;
        }
    } else {
        SDL_PathInfo info;
        for (unsigned i = 2; SDL_GetPathInfo(target, &info); ++i) {
            SDL_free(target);
            if (SDL_asprintf(&target, "%s/%s (%u)", music, import.base, i) < 0) goto done;
        }
    }
    if (!SDL_RenamePath(stage, target)) goto done;
    staged = false;
    if (!name && !remember_copy(assets, map, selected, SDL_strrchr(target, '/') + 1)) {
        remove_copy(target);
        goto done;
    }
    if (displaced) {
        remove_copy(backup);
        displaced = false;
    }
    SDL_RemovePath(index);
    if (!save_source(assets, selected, true)) log_printf(stderr, LOG_WARNING, "could not remember music copy preference\n");
    result = import.count ? LINK_MUSIC_ADDED : LINK_MUSIC_EMPTY;

done:
    if (result == LINK_MUSIC_ERROR) log_printf(stderr, LOG_WARNING, "could not add music from %s: %s\n", folder, SDL_GetError());
    if (displaced && !SDL_RenamePath(backup, target))
        log_printf(stderr, LOG_WARNING, "previous music copy remains at %s: %s\n", backup, SDL_GetError());
    if (staged) remove_copy(stage);
    SDL_free(backup);
    SDL_free(index);
    SDL_free(map);
    SDL_free(name);
    SDL_free(import.base);
    SDL_free(target);
    SDL_free(stage);
    SDL_free(music);
    SDL_free(selected);
    return result;
}

int ship_music_source_add(const char *assets, const char *folder, bool copy)
{
    return add_source(assets, folder, copy, NULL);
}

int ship_music_source_unpack(const char *assets, const char *archive, ShipMusicUnpack unpack)
{
    return add_source(assets, archive, true, unpack);
}

typedef struct {
    ShipMusicEntries *list;
    const char *source;
    size_t capacity;
    bool failed;
} Listing;

static bool list_entry(Listing *listing, const char *path, size_t length)
{
    ShipMusicEntries *list = listing->list;
    if (list->count == listing->capacity) {
        const size_t capacity = listing->capacity ? 2 * listing->capacity : 64;
        ShipMusicEntry *items = SDL_realloc(list->items, capacity * sizeof *items);
        if (!items) return false;
        list->items = items;
        listing->capacity = capacity;
    }
    char *name = SDL_strndup(path, length);
    if (!name) return false;
    list->items[list->count++] = (ShipMusicEntry){listing->source, name};
    return true;
}

static bool list_file(void *data, const char *path, const char *relative)
{
    (void)path;
    Listing *listing = data;
    if (!listing->source) {
        /* Copies are the folders in <assets>/music; the extracted disc isn't one. */
        if (!SDL_strncmp(relative, SHIP_DISC_MUSIC_PATH, sizeof SHIP_DISC_MUSIC_PATH - 1)) return true;
        relative = SDL_strchr(relative, '/') + 1;
        if (!SDL_strchr(relative, '/')) return true;
    }
    if (list_entry(listing, relative, SDL_strlen(relative))) return true;
    listing->failed = true;
    return false;
}

/* Name order, with each folder's contents together. */
static int path_order(const void *a, const void *b)
{
    const char *x = ((const ShipMusicEntry *)a)->path, *y = ((const ShipMusicEntry *)b)->path;
    for (size_t i = 0;; ++i) {
        const int p = x[i] == '/' ? 1 : SDL_tolower((unsigned char)x[i]);
        const int q = y[i] == '/' ? 1 : SDL_tolower((unsigned char)y[i]);
        if (p != q) return p - q;
        if (!p) return SDL_strcmp(x, y);
    }
}

static void sort_entries(ShipMusicEntries *list, size_t first)
{
    if (list->count - first > 1) SDL_qsort(list->items + first, list->count - first, sizeof *list->items, path_order);
}

bool ship_music_entries(const char *assets, ShipMusicEntries *list)
{
    *list = (ShipMusicEntries){0};
    Listing listing = {.list = list};
    char *music;
    if (SDL_asprintf(&music, "%s/music", assets) < 0) return false;
    ship_music_visit_cached(assets, music, true, list_file, &listing);
    SDL_free(music);
    sort_entries(list, 0);
    size_t size = 0;
    list->sources = source_index(assets, &size);
    for (size_t i = 1; !listing.failed && i < size;) {
        const char *source = list->sources + i;
        const size_t length = SDL_strnlen(source, size - i);
        if (i + length == size) break;
        i += length + 1;
        if (!length) continue;
        const size_t first = list->count;
        listing.source = source;
        ship_music_visit_cached(assets, source, true, list_file, &listing);
        sort_entries(list, first);
        if (list->count > first) continue;
        /* Without tracks, name the folder as a scan would. */
        char *root = normalized_folder(source);
        const char *base = root ? SDL_strrchr(root, '/') : NULL;
        base = base ? base + 1 : root;
        if (base && !*base) base = "Music";
        listing.failed = !base || !list_entry(&listing, base, SDL_strlen(base));
        SDL_free(root);
    }
    if (!listing.failed) return true;
    ship_music_entries_free(list);
    return false;
}

void ship_music_entries_free(ShipMusicEntries *list)
{
    for (size_t i = 0; i < list->count; ++i) SDL_free(list->items[i].path);
    SDL_free(list->items);
    SDL_free(list->sources);
    *list = (ShipMusicEntries){0};
}

static bool forget_source(const char *assets, const char *source)
{
    size_t size;
    char *data = source_index(assets, &size);
    if (!data) return false;
    size_t kept = size ? 1 : 0;
    for (size_t i = 1; i < size;) {
        const size_t length = SDL_strnlen(data + i, size - i);
        if (i + length == size) break;
        if (SDL_strcmp(data + i, source)) {
            SDL_memmove(data + kept, data + i, length + 1);
            kept += length + 1;
        }
        i += length + 1;
    }
    const bool ok = save_sources(assets, data, kept);
    SDL_free(data);
    if (!ok) return false;
    static const char *const caches[] = {".index", ".ignore"};
    for (size_t i = 0; i < SDL_arraysize(caches); ++i) {
        char *path = cache_path(assets, source, caches[i]);
        if (path) SDL_RemovePath(path);
        SDL_free(path);
    }
    return true;
}

static bool ignore_path(const char *assets, const char *source, const char *ignored)
{
    char *path = cache_path(assets, source, ".ignore");
    if (!path) return false;
    size_t size = 0;
    char *data = load_ignored(path, source, &size);
    if (!data) size = 0;
    const size_t key = size ? 0 : SDL_strlen(source) + 1, length = SDL_strlen(ignored) + 1;
    char *grown = SDL_realloc(data, size + key + length);
    bool ok = grown != NULL;
    if (ok) {
        data = grown;
        SDL_memcpy(data + size, source, key);
        SDL_memcpy(data + size + key, ignored, length);
        ok = save_cache(assets, path, data, size + key + length);
    }
    SDL_free(data);
    SDL_free(path);
    return ok;
}

/* Drop the copy maps naming a removed copy, so another folder may take its name. */
static void forget_copy(const char *assets, const char *name)
{
    char *directory;
    if (SDL_asprintf(&directory, "%s/.music-cache", assets) < 0) return;
    int count = 0;
    char **maps = SDL_GlobDirectory(directory, "*.copy", 0, &count);
    for (int i = 0; i < count; ++i) {
        char *path;
        if (SDL_asprintf(&path, "%s/%s", directory, maps[i]) < 0) continue;
        size_t size;
        char *data = SDL_LoadFile(path, &size);
        const size_t key = data ? SDL_strnlen(data, size) + 1 : 0;
        if (data && key < size && !SDL_strcmp(data + key, name)) SDL_RemovePath(path);
        SDL_free(data);
        SDL_free(path);
    }
    SDL_free(maps);
    SDL_free(directory);
}

/* Delete a copied track or folder, then the folders that leaves empty. */
static bool delete_copy(const char *assets, const char *copied)
{
    char *path;
    if (SDL_asprintf(&path, "%s/music/%s", assets, copied) < 0) return false;
    const bool ok = remove_copy(path);
    char *const top = path + SDL_strlen(path) - SDL_strlen(copied), *slash;
    bool emptied = ok;
    while (emptied && (slash = SDL_strrchr(top, '/'))) {
        *slash = '\0';
        emptied = SDL_RemovePath(path); /* fails while the folder holds anything */
    }
    if (emptied) forget_copy(assets, top);
    SDL_free(path);
    return ok;
}

bool ship_music_remove(const char *assets, const char *source, const char *path)
{
    bool ok;
    if (!source) ok = delete_copy(assets, path);
    else ok = SDL_strchr(path, '/') ? ignore_path(assets, source, path) : forget_source(assets, source);
    if (!ok) log_printf(stderr, LOG_WARNING, "could not remove music %s: %s\n", path, SDL_GetError());
    return ok;
}

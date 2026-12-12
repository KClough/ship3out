#define _POSIX_C_SOURCE 200809L
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif

#define _POSIX_C_SOURCE 200809L

/* Writes the same extracted asset layout and manifest format as
 * src/web/disc-image.js. */
#include "disc_import.h"
#include "disc_zip.h"
#if SHIP_MUSIC_CODECS
#include "flac_encode.h"
#define MUSIC_EXTENSION ".flac"
#else
#define MUSIC_EXTENSION ".wav"
#endif
#include "modern/disc.h"

#include <SDL3/SDL.h>
#include <libchdr/cdrom.h>
#include <libchdr/chd.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#ifdef __APPLE__
#include <unistd.h>
#endif
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#elif !defined(__SWITCH__)
#include <sys/stat.h>
#endif
#ifdef __ANDROID__
#include <jni.h>
#endif

enum { RAW = 2352, USER = 2048, FORM2 = 2336, BATCH = 256, MAX_TRACKS = 99, NAME = 128, PATH = 256 };
enum { MODE1_2048, MODE1_2352, MODE2_2336, MODE2_2352, AUDIO };
static const struct { const char *name; unsigned stride, offset; } modes[] = {
    {"MODE1/2048", USER, 0}, {"MODE1/2352", RAW, 16}, {"MODE2/2336", FORM2, 8},
    {"MODE2/2352", RAW, 24}, {"AUDIO", RAW, 0},
};
static const struct { const char *type; unsigned mode; } chd_modes[] = {
    {"MODE1", MODE1_2048}, {"MODE1_RAW", MODE1_2352}, {"MODE2", MODE2_2336},
    {"MODE2_FORM_MIX", MODE2_2336}, {"MODE2_RAW", MODE2_2352}, {"AUDIO", AUDIO},
};

static const char *const game_music[] = {
#include "disc_track_names.inc"
};

typedef struct {
    unsigned number, mode, stride;
    int bin;        /* the CUE's BIN; -1 in a CHD */
    uint64_t first; /* first frame in the BIN or the CHD */
    uint32_t lba, count;
    bool big_endian;
    char title[NAME], performer[NAME];
    /* CUE positions, in frames from the first BIN */
    uint32_t base, end, start, pregap, gap, postgap;
    bool has_start, has_pregap;
} Track;

typedef struct {
    Track tracks[MAX_TRACKS];
    unsigned count, bin_count;
    SDL_IOStream *bins[MAX_TRACKS];
    char album[NAME];
    chd_file *chd;
    SDL_IOStream *chd_io;
    uint8_t *hunk;
    uint32_t frames_per_hunk, cached_hunk;
    uint64_t chd_frames;
    uint8_t buffer[RAW * BATCH];
    int16_t pcm[RAW * BATCH / 2];
    unsigned pcm_track, pcm_sectors;
    uint32_t pcm_sector;
    /* Per music track: names, file and whether a filesystem entry listed it. */
    char artist[MAX_TRACKS][NAME], title[MAX_TRACKS][NAME], music[MAX_TRACKS][PATH];
    bool listed[MAX_TRACKS];
} Image;

typedef struct { char path[PATH]; uint32_t lba, size; } Entry;
typedef struct { Entry *at; unsigned count, capacity; } Entries;

static bool fail(DiscImport *job, const char *format, ...)
{
    if (!job->error[0]) {
        va_list args;
        va_start(args, format);
        SDL_vsnprintf(job->error, sizeof job->error, format, args);
        va_end(args);
    }
    return false;
}

static bool running(DiscImport *job)
{
    return !SDL_GetAtomicInt(&job->cancel) || fail(job, "Cancelled");
}

static void set_item(DiscImport *job, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    if (job->lock) SDL_LockMutex(job->lock);
    SDL_vsnprintf(job->item, sizeof job->item, format, args);
    if (job->lock) SDL_UnlockMutex(job->lock);
    va_end(args);
}

static uint32_t le32(const uint8_t *p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

/* One CUE token, quoted or bare. */
static bool word(const char **text, char *out, size_t size)
{
    const char *s = *text;
    while (*s == ' ' || *s == '\t') ++s;
    if (!*s) return false;
    size_t n = 0;
    const bool quoted = *s == '"';
    if (quoted) ++s;
    while (*s && (quoted ? *s != '"' : *s != ' ' && *s != '\t')) {
        if (n + 1 < size) out[n++] = *s;
        ++s;
    }
    if (quoted && *s) ++s;
    out[n] = '\0';
    *text = s;
    return true;
}

static bool msf(const char *text, uint32_t *frames)
{
    unsigned m, s, f;
    char tail;
    if (sscanf(text, "%u:%u:%u%c", &m, &s, &f, &tail) != 3 || s >= 60 || f >= 75) return false;
    *frames = (m * 60 + s) * 75 + f;
    return true;
}

typedef struct { const char *name; char found[PATH]; } Lookup;

static SDL_EnumerationResult find_name(void *data, const char *dir, const char *name)
{
    (void)dir;
    Lookup *lookup = data;
    if (SDL_strcasecmp(name, lookup->name)) return SDL_ENUM_CONTINUE;
    SDL_strlcpy(lookup->found, name, sizeof lookup->found);
    return SDL_ENUM_SUCCESS;
}

/* A BIN beside its CUE, matched without case when the exact name is absent. */
static SDL_IOStream *open_beside(const char *dir, const char *name)
{
    char path[1024];
    SDL_snprintf(path, sizeof path, "%s%s", dir, name);
    SDL_IOStream *io = SDL_IOFromFile(path, "rb");
    if (io) return io;
    Lookup lookup = {.name = name};
    if (!SDL_EnumerateDirectory(*dir ? dir : ".", find_name, &lookup) || !lookup.found[0]) return NULL;
    SDL_snprintf(path, sizeof path, "%s%s", dir, lookup.found);
    return SDL_IOFromFile(path, "rb");
}

#ifdef __ANDROID__
/* The Android picker saves a tree document URI for a CUE, and a single
 * document URI for a CHD. Document IDs need not contain filenames. */
static bool android_tree_document(const char *path)
{
    if (SDL_strncmp(path, "content://", 10) != 0) return false;
    const char *route = SDL_strchr(path + 10, '/');
    return route && SDL_strncmp(route, "/tree/", 6) == 0;
}

static SDL_IOStream *open_android_sibling(const char *cue, const char *name)
{
    JNIEnv *env = SDL_GetAndroidJNIEnv();
    if (!env) return NULL;
    if ((*env)->PushLocalFrame(env, 5) < 0) {
        (*env)->ExceptionClear(env);
        return NULL;
    }
    SDL_IOStream *io = NULL;
    jobject activity = SDL_GetAndroidActivity();
    jclass cls = activity ? (*env)->GetObjectClass(env, activity) : NULL;
    jmethodID sibling = cls ? (*env)->GetMethodID(env, cls, "discSibling", "(Ljava/lang/String;[B)Ljava/lang/String;") : NULL;
    if (sibling) {
        const jsize length = (jsize)strlen(name);
        jstring path = (*env)->NewStringUTF(env, cue);
        jbyteArray filename = path ? (*env)->NewByteArray(env, length) : NULL;
        if (filename) {
            (*env)->SetByteArrayRegion(env, filename, 0, length, (const jbyte *)name);
            jstring result = (*env)->CallObjectMethod(env, activity, sibling, path, filename);
            if (result) {
                const char *uri = (*env)->GetStringUTFChars(env, result, NULL);
                if (uri) {
                    io = SDL_IOFromFile(uri, "rb");
                    (*env)->ReleaseStringUTFChars(env, result, uri);
                }
            }
        }
    }
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    (*env)->PopLocalFrame(env, NULL);
    return io;
}
#endif

static bool cue_load(Image *img, const char *path, DiscImport *job)
{
    size_t size;
    char *text = SDL_LoadFile(path, &size);
    if (!text) return fail(job, "%s: %s", path, SDL_GetError());
    char dir[1024];
    SDL_strlcpy(dir, path, sizeof dir);
    char *slash = SDL_strrchr(dir, '/'), *backslash = SDL_strrchr(dir, '\\');
    if (backslash > slash) slash = backslash;
    if (slash) slash[1] = '\0';
    else dir[0] = '\0';

    char missing[256] = "";
    Track *track = NULL;
    int bin = -1;
    uint32_t base = 0, end = 0;
    bool ok = true;
    char *line = text;
    if (size >= 3 && !SDL_memcmp(line, "\xef\xbb\xbf", 3)) line += 3;
    while (ok && line) {
        char *next = strpbrk(line, "\r\n");
        if (next) *next++ = '\0';
        const char *p = line;
        char key[16], arg[PATH], arg2[32];
        line = next;
        if (!word(&p, key, sizeof key)) continue;
        if (!SDL_strcasecmp(key, "FILE")) {
            if (!word(&p, arg, sizeof arg) || !word(&p, arg2, sizeof arg2)) {
                ok = fail(job, "Invalid CUE FILE line");
                break;
            }
            const char *name = arg;
            for (const char *c = arg; *c; ++c)
                if (*c == '/' || *c == '\\') name = c + 1;
            if (job->zip && (!disc_zip_safe_path(name) || !SDL_strrchr(name, '.') || SDL_strcasecmp(SDL_strrchr(name, '.'), ".bin"))) {
                ok = fail(job, "Expected a BIN beside the CUE in the ZIP: %s", name);
                break;
            }
            if (SDL_strcasecmp(arg2, "BINARY")) {
                ok = fail(job, "Unsupported CUE file type: %s", arg2);
                break;
            }
            if (img->bin_count == MAX_TRACKS) {
                ok = fail(job, "Too many files in the CUE");
                break;
            }
            SDL_IOStream *io =
#ifdef __ANDROID__
                android_tree_document(path) ? open_android_sibling(path, name) :
#endif
                open_beside(dir, name);
            if (!io) {
                if (missing[0]) SDL_strlcat(missing, ", ", sizeof missing);
                SDL_strlcat(missing, name, sizeof missing);
            }
            bin = (int)img->bin_count;
            img->bins[img->bin_count++] = io;
            base = end;
            track = NULL;
        } else if (!SDL_strcasecmp(key, "TRACK")) {
            if (!word(&p, arg, sizeof arg) || !word(&p, arg2, sizeof arg2)) {
                ok = fail(job, "Invalid CUE TRACK line");
                break;
            }
            if (bin < 0) {
                ok = fail(job, "CUE track has no FILE");
                break;
            }
            unsigned mode = 0;
            while (mode < SDL_arraysize(modes) && SDL_strcasecmp(arg2, modes[mode].name)) ++mode;
            if (mode == SDL_arraysize(modes)) {
                ok = fail(job, "Unsupported CUE track mode: %s", arg2);
                break;
            }
            if (img->count == MAX_TRACKS) {
                ok = fail(job, "Too many tracks in the CUE");
                break;
            }
            const unsigned stride = modes[mode].stride;
            if (img->bins[bin]) {
                const Sint64 bytes = SDL_GetIOSize(img->bins[bin]);
                if (track && track->stride != stride) {
                    ok = fail(job, "Mixed sector sizes in one BIN");
                    break;
                }
                if (bytes < 0 || bytes % stride) {
                    ok = fail(job, "Truncated sector in the BIN of track %s", arg);
                    break;
                }
                end = base + (uint32_t)(bytes / stride);
            }
            track = &img->tracks[img->count++];
            *track = (Track){.number = (unsigned)SDL_strtoul(arg, NULL, 10), .mode = mode, .stride = stride,
                             .bin = bin, .base = base, .end = end};
        } else if (!SDL_strcasecmp(key, "INDEX")) {
            uint32_t at;
            if (!word(&p, arg, sizeof arg) || !word(&p, arg2, sizeof arg2) || !track || !msf(arg2, &at)) {
                ok = fail(job, "Invalid CUE index");
                break;
            }
            if (!SDL_strcmp(arg, "00")) {
                track->pregap = base + at;
                track->has_pregap = true;
            } else if (!SDL_strcmp(arg, "01")) {
                track->start = base + at;
                track->has_start = true;
            }
        } else if (!SDL_strcasecmp(key, "PREGAP") || !SDL_strcasecmp(key, "POSTGAP")) {
            uint32_t length;
            if (!word(&p, arg, sizeof arg) || !track || !msf(arg, &length)) {
                ok = fail(job, "Invalid CUE gap");
                break;
            }
            if (!SDL_strcasecmp(key, "PREGAP")) track->gap = length;
            else track->postgap = length;
        } else if (!SDL_strcasecmp(key, "TITLE") || !SDL_strcasecmp(key, "PERFORMER")) {
            /* CD-Text: before the first track it names the disc. */
            if (!word(&p, arg, sizeof arg)) continue;
            const bool title = !SDL_strcasecmp(key, "TITLE");
            if (track) SDL_utf8strlcpy(title ? track->title : track->performer, arg, NAME);
            else if (title) SDL_utf8strlcpy(img->album, arg, NAME);
        }
    }
    SDL_free(text);
    if (!ok) return false;
    if (missing[0]) return fail(job, "Not found beside the CUE: %s", missing);
    if (!img->count) return fail(job, "The CUE has no tracks");
    uint32_t shift = 0;
    for (unsigned i = 0; i < img->count; ++i) {
        Track *t = &img->tracks[i];
        const Track *next = i + 1 < img->count ? &img->tracks[i + 1] : NULL;
        uint32_t stop = t->end;
        if (next && (next->has_pregap || next->has_start)) {
            const uint32_t follow = next->has_pregap ? next->pregap : next->start;
            if (follow < stop) stop = follow;
        }
        if (t->number != i + 1 || !t->has_start || t->start < t->base || t->start >= stop ||
            (t->has_pregap && (t->pregap < t->base || t->pregap > t->start)))
            return fail(job, "Invalid CUE track extent (track %u)", i + 1);
        t->count = stop - t->start;
        t->first = t->start - t->base;
        shift += i ? t->gap : 0;
        t->lba = t->start + shift;
        shift += t->postgap;
    }
    return true;
}

static uint64_t chd_file_size(void *data)
{
    const Sint64 size = SDL_GetIOSize(((Image *)data)->chd_io);
    return size < 0 ? UINT64_MAX : (uint64_t)size;
}

static size_t chd_file_read(void *buffer, size_t size, size_t count, void *data)
{
    return size ? SDL_ReadIO(((Image *)data)->chd_io, buffer, size * count) / size : 0;
}

static int chd_file_close(void *data)
{
    Image *img = data;
    const bool ok = SDL_CloseIO(img->chd_io);
    img->chd_io = NULL;
    return ok ? 0 : -1;
}

static int chd_file_seek(void *data, int64_t offset, int whence)
{
    const SDL_IOWhence from = whence == SEEK_SET ? SDL_IO_SEEK_SET : whence == SEEK_CUR ? SDL_IO_SEEK_CUR : SDL_IO_SEEK_END;
    return SDL_SeekIO(((Image *)data)->chd_io, offset, from) < 0 ? -1 : 0;
}

static bool chd_load(Image *img, const char *path, DiscImport *job)
{
    static const core_file_callbacks callbacks = {chd_file_size, chd_file_read, chd_file_close, chd_file_seek};
    img->chd_io = SDL_IOFromFile(path, "rb");
    if (!img->chd_io) return fail(job, "%s: %s", path, SDL_GetError());
    /* The CHD owns the stream from here, unless opening failed before it took it. */
    const chd_error err = chd_open_core_file_callbacks(&callbacks, img, CHD_OPEN_READ, NULL, &img->chd);
    if (err != CHDERR_NONE) {
        img->chd = NULL;
        return fail(job, "%s: %s", path, chd_error_string(err));
    }
    const chd_header *header = chd_get_header(img->chd);
    if (header->unitbytes != CD_FRAME_SIZE || !header->hunkbytes || header->hunkbytes % CD_FRAME_SIZE)
        return fail(job, "Not a CD CHD");
    if (!(img->hunk = malloc(header->hunkbytes))) return fail(job, "Cannot allocate the CHD hunk buffer");
    img->chd_frames = header->unitcount;
    img->frames_per_hunk = header->hunkbytes / CD_FRAME_SIZE;
    img->cached_hunk = UINT32_MAX;

    uint64_t file_frame = 0;
    uint32_t lba = 0;
    for (unsigned i = 0; i < MAX_TRACKS; ++i) {
        char metadata[256];
        uint32_t size;
        chd_error found = chd_get_metadata(img->chd, CDROM_TRACK_METADATA2_TAG, i, metadata,
                                           sizeof metadata, &size, NULL, NULL);
        if (found == CHDERR_METADATA_NOT_FOUND)
            found = chd_get_metadata(img->chd, CDROM_TRACK_METADATA_TAG, i, metadata,
                                     sizeof metadata, &size, NULL, NULL);
        if (found == CHDERR_METADATA_NOT_FOUND) break;
        if (found != CHDERR_NONE || size >= sizeof metadata) return fail(job, "Invalid CHD track metadata");
        metadata[size] = '\0';
        char type[32], subtype[32], pgtype[32] = "", pgsub[32];
        unsigned number, frames, pregap = 0, postgap = 0;
        const int fields = sscanf(metadata, "TRACK:%u TYPE:%31s SUBTYPE:%31s FRAMES:%u PREGAP:%u PGTYPE:%31s PGSUB:%31s POSTGAP:%u",
                                  &number, type, subtype, &frames, &pregap, pgtype, pgsub, &postgap);
        if (fields != 4 && fields != 8) return fail(job, "Invalid CHD track metadata");
        unsigned m = 0;
        while (m < SDL_arraysize(chd_modes) && SDL_strcmp(type, chd_modes[m].type)) ++m;
        const uint32_t stored_gap = pgtype[0] == 'V' ? pregap : 0;
        if (m == SDL_arraysize(chd_modes) || number != i + 1 || frames <= stored_gap)
            return fail(job, "Invalid CHD track %u (%s)", number, type);
        lba += i ? pregap : 0;
        img->tracks[img->count++] = (Track){.number = number, .mode = chd_modes[m].mode, .stride = RAW, .bin = -1,
                                            .first = file_frame + stored_gap, .lba = lba, .count = frames - stored_gap,
                                            .big_endian = chd_modes[m].mode == AUDIO};
        lba += frames - stored_gap + postgap;
        file_frame += (frames + 3) / 4 * 4;
    }
    return img->count || fail(job, "The CHD has no CD tracks");
}

static uint8_t *read_frames(Image *img, const Track *t, uint32_t frame, unsigned count, DiscImport *job)
{
    if (t->bin >= 0) {
        SDL_IOStream *io = img->bins[t->bin];
        const size_t bytes = (size_t)count * t->stride;
        if (SDL_SeekIO(io, (Sint64)((t->first + frame) * t->stride), SDL_IO_SEEK_SET) < 0 ||
            SDL_ReadIO(io, img->buffer, bytes) != bytes) {
            fail(job, "Short read in track %u", t->number);
            return NULL;
        }
    } else {
        uint64_t at = t->first + frame;
        if (at + count > img->chd_frames) {
            fail(job, "Track %u extends past the CHD", t->number);
            return NULL;
        }
        uint8_t *out = img->buffer;
        for (unsigned left = count; left;) {
            const uint32_t hunk = (uint32_t)(at / img->frames_per_hunk);
            if (hunk != img->cached_hunk) {
                const chd_error err = chd_read(img->chd, hunk, img->hunk);
                if (err != CHDERR_NONE) {
                    fail(job, "CHD: %s", chd_error_string(err));
                    return NULL;
                }
                img->cached_hunk = hunk;
            }
            const uint32_t offset = (uint32_t)(at % img->frames_per_hunk);
            uint32_t n = img->frames_per_hunk - offset;
            if (n > left) n = left;
            for (uint32_t i = 0; i < n; ++i, out += RAW)
                memcpy(out, img->hunk + (size_t)(offset + i) * CD_FRAME_SIZE, CD_MAX_SECTOR_DATA);
            at += n;
            left -= n;
        }
    }
    SDL_AddAtomicInt(&job->done, (int)count);
    return img->buffer;
}

typedef bool (*Sink)(void *target, const uint8_t *data, size_t size);

static bool to_memory(void *target, const uint8_t *data, size_t size)
{
    uint8_t **at = target;
    memcpy(*at, data, size);
    *at += size;
    return true;
}

static bool to_stream(void *target, const uint8_t *data, size_t size)
{
    return SDL_WriteIO(target, data, size) == size;
}

/* User data from the data track; a stream keeps whole Mode 2 sectors. */
static bool extent(Image *img, const Track *data, uint32_t lba, uint64_t size, bool stream,
                   Sink sink, void *target, DiscImport *job)
{
    const unsigned width = stream ? FORM2 : USER;
    const unsigned offset = stream ? (data->mode == MODE2_2352 ? 16 : 0) : modes[data->mode].offset;
    const uint64_t count = (size + width - 1) / width;
    if (lba < data->lba || lba - data->lba + count > data->count)
        return fail(job, "ISO extent outside the data track");
    const uint32_t start = lba - data->lba;
    for (uint32_t i = 0; i < count; i += BATCH) {
        if (!running(job)) return false;
        const unsigned n = count - i < BATCH ? (unsigned)(count - i) : BATCH;
        const uint8_t *bytes = read_frames(img, data, start + i, n, job);
        if (!bytes) return false;
        for (unsigned j = 0; j < n; ++j) {
            const size_t take = size < width ? (size_t)size : width;
            if (!sink(target, bytes + (size_t)j * data->stride + offset, take)) return fail(job, "Write failed: %s", SDL_GetError());
            size -= take;
        }
    }
    return true;
}

/* Output goes out in large blocks: on the Switch every write is a call to
 * the SD card's filesystem service, and newlib buffers only 1 KiB, so
 * sector-sized writes ran at a few hundred KiB/s. Seeks flush first. */
enum { WRITE_BLOCK = 1 << 20 };
typedef struct {
    SDL_IOStream *io;
    size_t used;
    uint8_t data[WRITE_BLOCK];
} Buffered;

static bool drain(Buffered *b)
{
    const bool ok = SDL_WriteIO(b->io, b->data, b->used) == b->used;
    b->used = 0;
    return ok;
}

static Sint64 SDLCALL buffered_size(void *data)
{
    Buffered *b = data;
    return drain(b) ? SDL_GetIOSize(b->io) : -1;
}

static Sint64 SDLCALL buffered_seek(void *data, Sint64 offset, SDL_IOWhence whence)
{
    Buffered *b = data;
    return drain(b) ? SDL_SeekIO(b->io, offset, whence) : -1;
}

static size_t SDLCALL buffered_write(void *data, const void *bytes, size_t size, SDL_IOStatus *status)
{
    Buffered *b = data;
    if (size > WRITE_BLOCK - b->used) {
        if (!drain(b)) {
            *status = SDL_IO_STATUS_ERROR;
            return 0;
        }
        if (size >= WRITE_BLOCK) {
            const size_t written = SDL_WriteIO(b->io, bytes, size);
            if (written != size) *status = SDL_IO_STATUS_ERROR;
            return written;
        }
    }
    memcpy(b->data + b->used, bytes, size);
    b->used += size;
    return size;
}

static bool SDLCALL buffered_flush(void *data, SDL_IOStatus *status)
{
    Buffered *b = data;
    if (drain(b) && SDL_FlushIO(b->io)) return true;
    *status = SDL_IO_STATUS_ERROR;
    return false;
}

static bool SDLCALL buffered_close(void *data)
{
    Buffered *b = data;
    const bool drained = drain(b), closed = SDL_CloseIO(b->io);
    free(b);
    return drained && closed;
}

static SDL_IOStream *create(const char *assets, const char *relative, DiscImport *job)
{
    char path[1024];
    if (SDL_snprintf(path, sizeof path, "%s/%s", assets, relative) >= (int)sizeof path) {
        fail(job, "Asset path too long: %s/%s", assets, relative);
        return NULL;
    }
    char *slash = SDL_strrchr(path, '/');
    *slash = '\0';
    const bool dir = SDL_CreateDirectory(path);
    *slash = '/';
    Buffered *b = dir ? malloc(sizeof *b) : NULL;
    SDL_IOStream *io = NULL;
    if (b && (b->io = SDL_IOFromFile(path, "wb"))) {
        b->used = 0;
        SDL_IOStreamInterface calls;
        SDL_INIT_INTERFACE(&calls);
        calls.size = buffered_size;
        calls.seek = buffered_seek;
        calls.write = buffered_write;
        calls.flush = buffered_flush;
        calls.close = buffered_close;
        if (!(io = SDL_OpenIO(&calls, b))) SDL_CloseIO(b->io);
    }
    if (!io) {
        if (dir && !b) SDL_OutOfMemory();
        free(b);
        fail(job, "%s: %s", path, SDL_GetError());
    }
    return io;
}

static bool finish(SDL_IOStream *io, bool ok, DiscImport *job)
{
    if (!SDL_CloseIO(io) && ok) return fail(job, "Write failed: %s", SDL_GetError());
    return ok;
}

static bool save_extent(Image *img, const Track *data, const char *assets, const char *relative,
                        uint32_t lba, uint64_t size, bool stream, DiscImport *job)
{
    SDL_IOStream *io = create(assets, relative, job);
    return io && finish(io, extent(img, data, lba, size, stream, to_stream, io, job), job);
}

static bool push(Entries *list, const Entry *entry)
{
    if (list->count == list->capacity) {
        const unsigned capacity = list->capacity ? list->capacity * 2 : 64;
        Entry *grown = realloc(list->at, capacity * sizeof *grown);
        if (!grown) return false;
        list->at = grown;
        list->capacity = capacity;
    }
    list->at[list->count++] = *entry;
    return true;
}

static int by_path(const void *a, const void *b)
{
    return strcmp(((const Entry *)a)->path, ((const Entry *)b)->path);
}

static bool walk(Image *img, const Track *data, Entries *files, DiscImport *job)
{
    uint8_t pvd[USER], *at = pvd;
    if (!extent(img, data, 16, USER, false, to_memory, &at, job)) return false;
    if (pvd[0] != 1 || memcmp(pvd + 1, "CD001", 5)) return fail(job, "No ISO9660 volume at sector 16");
    Entries todo = {0}, visited = {0};
    bool ok = push(&todo, &(Entry){.lba = le32(pvd + 158), .size = le32(pvd + 166)}) || fail(job, "Out of memory");
    while (ok && todo.count) {
        const Entry dir = todo.at[--todo.count];
        bool seen = dir.size > 16 * 1024 * 1024;
        for (unsigned i = 0; i < visited.count; ++i) seen |= visited.at[i].lba == dir.lba;
        if (seen) {
            ok = fail(job, "Invalid ISO directory extent");
            break;
        }
        uint8_t *bytes = malloc(dir.size ? dir.size : 1);
        at = bytes;
        ok = bytes ? extent(img, data, dir.lba, dir.size, false, to_memory, &at, job) : fail(job, "Out of memory");
        ok = ok && (push(&visited, &dir) || fail(job, "Out of memory"));
        for (uint32_t pos = 0; ok && pos < dir.size;) {
            const unsigned length = bytes[pos];
            if (!length) {
                pos = (pos / USER + 1) * USER;
                continue;
            }
            if (length < 34 || length > USER - pos % USER || pos + length > dir.size || bytes[pos + 32] > length - 33) {
                ok = fail(job, "Malformed ISO directory record");
                break;
            }
            const uint8_t *name = bytes + pos + 33;
            const unsigned name_length = bytes[pos + 32];
            if (name_length != 1 || name[0] > 1) {
                unsigned part = 0;
                bool safe = true;
                while (part < name_length && name[part] != ';') {
                    safe &= name[part] >= 0x21 && name[part] <= 0x7e && name[part] != '/' && name[part] != '\\';
                    ++part;
                }
                Entry entry = {.lba = le32(bytes + pos + 2), .size = le32(bytes + pos + 10)};
                const int n = SDL_snprintf(entry.path, sizeof entry.path, "%s%s%.*s", dir.path,
                                           dir.path[0] ? "/" : "", (int)part, (const char *)name);
                if (n >= (int)sizeof entry.path || !part || !safe ||
                    !strcmp(entry.path + n - part, ".") || !strcmp(entry.path + n - part, "..")) {
                    ok = fail(job, "Unsafe ISO filename");
                    break;
                }
                ok = push(bytes[pos + 25] & 2 ? &todo : files, &entry) || fail(job, "Out of memory");
            }
            pos += length;
        }
        free(bytes);
    }
    free(todo.at);
    free(visited.at);
    return ok;
}

/* "Artist - Title", safe as a file name on every target. */
static void track_name(const Track *t, char *artist, char *title, char *file, size_t size)
{
    artist[0] = title[0] = '\0';
    if (t->title[0]) {
        SDL_strlcpy(title, t->title, NAME);
        SDL_strlcpy(artist, t->performer, NAME);
    } else if (t->number >= 2 && t->number - 2 < SDL_arraysize(game_music) / 2) {
        unsigned pair = (t->number - 2) * 2;
        SDL_strlcpy(artist, game_music[pair], NAME);
        SDL_strlcpy(title, game_music[pair + 1], NAME);
    } else {
        SDL_snprintf(title, NAME, "Track %02u", t->number);
    }
    char display[2 * NAME + 3];
    SDL_snprintf(display, sizeof display, artist[0] ? "%s - %s" : "%s%s", artist, title);
    SDL_utf8strlcpy(file, display, size);
    for (char *c = file; *c; ++c)
        if ((unsigned char)*c < 0x20 || strchr("<>:\"/\\|?*", *c)) *c = '_';
    size_t n = strlen(file);
    while (n && (file[n - 1] == ' ' || file[n - 1] == '.')) file[--n] = '\0';
    if (!n) SDL_snprintf(file, size, "Track %02u", t->number);
}

static void decode_pcm(int16_t *out, const uint8_t *bytes, size_t samples, bool big_endian)
{
    const unsigned hi = big_endian ? 0 : 1, lo = hi ^ 1;
    for (size_t j = 0; j < samples; ++j)
        out[j] = (int16_t)((unsigned)bytes[2 * j + hi] << 8 | bytes[2 * j + lo]);
}

#if !SHIP_MUSIC_CODECS
static bool wave_header(SDL_IOStream *io, uint32_t sectors, const char *title, const char *album,
                        const char *number, const char *artist)
{
    const struct { const char *id, *value; } tags[] = {
        {"INAM", title}, {"IPRD", album}, {"ITRK", number}, {"IART", artist},
    };
    const unsigned count = SDL_arraysize(tags) - !artist[0];
    uint32_t lengths[SDL_arraysize(tags)], info = 4;
    for (unsigned i = 0; i < count; ++i) {
        lengths[i] = (uint32_t)strlen(tags[i].value) + 1;
        info += 8 + lengths[i] + (lengths[i] & 1);
    }
    const uint64_t data = (uint64_t)sectors * RAW;
    const uint64_t riff = 44 + info + data;
    if (riff > UINT32_MAX) return false;
    if (SDL_WriteIO(io, "RIFF", 4) != 4 || !SDL_WriteU32LE(io, (uint32_t)riff) ||
        SDL_WriteIO(io, "WAVEfmt ", 8) != 8 || !SDL_WriteU32LE(io, 16) ||
        !SDL_WriteU16LE(io, 1) || !SDL_WriteU16LE(io, 2) ||
        !SDL_WriteU32LE(io, 44100) || !SDL_WriteU32LE(io, 44100 * 4) ||
        !SDL_WriteU16LE(io, 4) || !SDL_WriteU16LE(io, 16) ||
        SDL_WriteIO(io, "LIST", 4) != 4 || !SDL_WriteU32LE(io, info) ||
        SDL_WriteIO(io, "INFO", 4) != 4) return false;
    for (unsigned i = 0; i < count; ++i) {
        const uint32_t n = lengths[i];
        if (SDL_WriteIO(io, tags[i].id, 4) != 4 || !SDL_WriteU32LE(io, n) ||
            SDL_WriteIO(io, tags[i].value, n) != n ||
            ((n & 1) && !SDL_WriteU8(io, 0))) return false;
    }
    return SDL_WriteIO(io, "data", 4) == 4 && SDL_WriteU32LE(io, (uint32_t)data);
}
#endif

static bool encode_track(Image *img, const Track *t, const char *assets, const char *relative,
                         const char *artist, const char *title, DiscImport *job)
{
    const char *album = img->album[0] ? img->album : "Wip3out";
    char number[8];
    SDL_snprintf(number, sizeof number, "%u", t->number);
    SDL_IOStream *io = create(assets, relative, job);
    if (!io) return false;
#if SHIP_MUSIC_CODECS
    const FlacTag tags[] = {{"TITLE", title}, {"ALBUM", album}, {"TRACKNUMBER", number}, {"ARTIST", artist}};
    FlacEncoder *flac = flac_open(io, (uint64_t)t->count * 588, tags, artist[0] ? 4 : 3);
    bool ok = flac != NULL;
#else
    bool ok = wave_header(io, t->count, title, album, number, artist);
#endif
    if (!ok) fail(job, "%s: cannot start the %s stream", relative, &MUSIC_EXTENSION[1]);
    for (uint32_t i = 0; ok && i < t->count; i += BATCH) {
        const unsigned n = t->count - i < BATCH ? t->count - i : BATCH;
        uint8_t *bytes = running(job) ? read_frames(img, t, i, n, job) : NULL;
        if (!bytes) {
            ok = false;
            break;
        }
        const size_t size = (size_t)n * RAW;
#if SHIP_MUSIC_CODECS
        decode_pcm(img->pcm, bytes, size / 2, t->big_endian);
        ok = flac_write(flac, img->pcm, size / 4);
#else
        if (t->big_endian) {
            for (size_t j = 0; j < size; j += 2) {
                const uint8_t hi = bytes[j];
                bytes[j] = bytes[j + 1];
                bytes[j + 1] = hi;
            }
        }
        ok = to_stream(io, bytes, size);
#endif
        if (!ok) fail(job, "%s: write failed", relative);
    }
#if SHIP_MUSIC_CODECS
    if (flac && !flac_close(flac) && ok) ok = fail(job, "%s: write failed", relative);
#endif
    return finish(io, ok, job);
}

static bool index_files(Image *img, Entries *files, DiscImport *job)
{
    const Track *data = &img->tracks[0];
    for (unsigned i = 1; i < img->count; ++i)
        if (img->tracks[i].mode != AUDIO) return fail(job, "Expected one ISO data track followed by CD audio tracks");
    if (data->mode == AUDIO) return fail(job, "Expected one ISO data track followed by CD audio tracks");

    set_item(job, "Reading the ISO directories");
    if (!walk(img, data, files, job)) return false;
    for (unsigned i = 0; i < files->count; ++i) {
        const Entry *file = &files->at[i];
        if (!strcmp(file->path, "SCES_028.45") && file->size && file->lba >= data->lba &&
            (uint64_t)file->lba + ((uint64_t)file->size + USER - 1) / USER <= (uint64_t)data->lba + data->count)
            return true;
    }
    return fail(job, "Expected SCES_028.45 on CD data track 1 (European WipEout 3 disc)");
}

static bool is_stream(const Track *data, const char *path)
{
    const size_t len = strlen(path);
    return len >= 4 && !SDL_strcasecmp(path + len - 4, ".STR") &&
           (data->mode == MODE2_2336 || data->mode == MODE2_2352);
}

static bool extract(Image *img, const char *assets, DiscImport *job)
{
    const Track *data = &img->tracks[0];
    Entries files = {0};
    bool ok = index_files(img, &files, job);

    char (*artist)[NAME] = img->artist, (*title)[NAME] = img->title, (*music)[PATH] = img->music;
    bool *listed = img->listed;
    uint64_t total = (uint64_t)SDL_GetAtomicInt(&job->done);
    for (unsigned i = 1; ok && i < img->count; ++i) {
        /* Fit the longer .flac filename in the manifest's 191-byte path. */
        char name[192 - (sizeof(SHIP_DISC_MUSIC_PATH "99 .flac") - 1)];
        track_name(&img->tracks[i], artist[i], title[i], name, sizeof name);
        SDL_snprintf(music[i], sizeof music[i], SHIP_DISC_MUSIC_PATH "%02u %s" MUSIC_EXTENSION, img->tracks[i].number, name);
        total += img->tracks[i].count;
    }
    if (ok) {
        qsort(files.at, files.count, sizeof *files.at, by_path);
        for (unsigned i = 0; i < files.count; ++i)
            if (files.at[i].lba < data->lba + data->count) total += (files.at[i].size + USER - 1) / USER;
        SDL_SetAtomicInt(&job->total, (int)total);
    }

    SDL_IOStream *list = ok ? create(assets, "manifest.txt", job) : NULL;
    ok = ok && list;
    for (unsigned i = 0; ok && i < files.count; ++i) {
        const Entry *f = &files.at[i];
        const uint32_t sectors = (f->size + USER - 1) / USER;
        if (f->lba >= data->lba + data->count) {
            unsigned t = 1;
            while (t < img->count && (listed[t] || img->tracks[t].lba != f->lba)) ++t;
            if (t == img->count) {
                ok = fail(job, "No CD audio track for %s at LBA %u", f->path, f->lba);
                break;
            }
            listed[t] = true;
            ok = SDL_IOprintf(list, "%u %u %u audio %s\n", f->lba, sectors, f->size, music[t]) > 0 ||
                 fail(job, "Write failed: %s", SDL_GetError());
            continue;
        }
        const bool stream = is_stream(data, f->path);
        const uint64_t length = stream ? (uint64_t)sectors * FORM2 : f->size;
        char relative[PATH + 8];
        SDL_snprintf(relative, sizeof relative, "files/%s", f->path);
        set_item(job, "%s", f->path);
        ok = save_extent(img, data, assets, relative, f->lba, length, stream, job) &&
             (SDL_IOprintf(list, "%u %u %llu %s %s\n", f->lba, sectors, (unsigned long long)length,
                           stream ? "stream" : "data", f->path) > 0 || fail(job, "Write failed: %s", SDL_GetError()));
    }
    for (unsigned t = 1; ok && t < img->count; ++t)
        if (!listed[t])
            ok = SDL_IOprintf(list, "%u %u %u audio %s\n", img->tracks[t].lba, img->tracks[t].count,
                              img->tracks[t].count * USER, music[t]) > 0 || fail(job, "Write failed: %s", SDL_GetError());
    for (unsigned t = 1; ok && t < img->count; ++t) {
        set_item(job, "%s", music[t] + sizeof(SHIP_DISC_MUSIC_PATH) - 1);
        ok = encode_track(img, &img->tracks[t], assets, music[t], artist[t], title[t], job);
    }
    if (list) ok = finish(list, ok, job);
    free(files.at);
    return ok;
}

static bool plain_directory(const char *path)
{
#ifdef _WIN32
    wchar_t *wide = (wchar_t *)SDL_iconv_string("UTF-16LE", "UTF-8", path, strlen(path) + 1);
    if (!wide) return false;
    const DWORD flags = GetFileAttributesW(wide);
    SDL_free(wide);
    return flags != INVALID_FILE_ATTRIBUTES && (flags & FILE_ATTRIBUTE_DIRECTORY) &&
           !(flags & FILE_ATTRIBUTE_REPARSE_POINT);
#elif defined(__SWITCH__)
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_DIRECTORY;
#else
    struct stat info;
    return lstat(path, &info) == 0 && S_ISDIR(info.st_mode);
#endif
}

static SDL_EnumerationResult SDLCALL discard_entry(void *data, const char *directory, const char *name)
{
    (void)data;
    char path[2048];
    return SDL_snprintf(path, sizeof path, "%s%s", directory, name) < (int)sizeof path &&
           disc_discard_tree(path) ? SDL_ENUM_CONTINUE : SDL_ENUM_FAILURE;
}

bool disc_discard_tree(const char *path)
{
    return (!plain_directory(path) || SDL_EnumerateDirectory(path, discard_entry, NULL)) &&
           SDL_RemovePath(path);
}

bool disc_move_payload(const char *from, const char *to)
{
    static const char *const names[] = {"files", "music/original", "manifest.txt"};
    char source[2048], dest[2048];
    if (SDL_snprintf(source, sizeof source, "%s/music", from) >= (int)sizeof source ||
        (SDL_GetPathInfo(source, NULL) && !plain_directory(source)))
        return false;
    if (SDL_snprintf(dest, sizeof dest, "%s/music", to) >= (int)sizeof dest ||
        !SDL_CreateDirectory(dest) || !plain_directory(dest))
        return false;
    unsigned moved = 0;
    for (unsigned i = 0; i < SDL_arraysize(names); ++i) {
        SDL_snprintf(source, sizeof source, "%s/%s", from, names[i]);
        SDL_snprintf(dest, sizeof dest, "%s/%s", to, names[i]);
        if (!SDL_GetPathInfo(source, NULL)) continue;
        if (SDL_GetPathInfo(dest, NULL) || !SDL_RenamePath(source, dest)) {
            while (i-- > 0) {
                if (!(moved & (1u << i))) continue;
                SDL_snprintf(source, sizeof source, "%s/%s", from, names[i]);
                SDL_snprintf(dest, sizeof dest, "%s/%s", to, names[i]);
                if (!SDL_RenamePath(dest, source))
                    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "could not restore %s: %s", source, SDL_GetError());
            }
            return false;
        }
        moved |= 1u << i;
    }
    return true;
}

bool disc_zip_filename(const char *path)
{
    const char *ext = SDL_strrchr(path, '.');
    return ext && !SDL_strcasecmp(ext, ".zip");
}

static size_t zip_read(void *data, mz_uint64 offset, void *out, size_t size)
{
    return SDL_SeekIO(data, (Sint64)offset, SDL_IO_SEEK_SET) < 0 ? 0 : SDL_ReadIO(data, out, size);
}

typedef struct { DiscImport *job; SDL_IOStream *io; mz_uint64 size; } ZipOutput;

static size_t zip_write(void *data, mz_uint64 offset, const void *bytes, size_t size)
{
    ZipOutput *out = data;
    if (!running(out->job) || offset > out->size || size > out->size - offset) return 0;
    size_t wrote = SDL_WriteIO(out->io, bytes, size);
    if (wrote != size) fail(out->job, "Cannot write unpacked file: %s", SDL_GetError());
    return wrote;
}

bool disc_unpack_zip(DiscImport *job, const char *path, const char *stage, char descriptor[1024],
                     bool (*music)(const char *), size_t *count)
{
    SDL_IOStream *io = SDL_IOFromFile(path, "rb");
    if (!io) return fail(job, "Cannot open ZIP: %s", SDL_GetError());
    DiscZip zip = {.music = music, .reader = {.m_pRead = zip_read, .m_pIO_opaque = io}};
    Sint64 size = SDL_GetIOSize(io);
    bool ok = size >= 0 && mz_zip_reader_init(&zip.reader, (mz_uint64)size, 0);
    if (!ok) fail(job, "Cannot read ZIP (invalid or truncated archive): %s", mz_zip_get_error_string(zip.reader.m_last_error));
    else {
        const char *error = disc_zip_scan(&zip);
        if (error) ok = fail(job, "%s", error);
    }
    *count = 0;
    for (mz_uint i = 0; ok && i < mz_zip_reader_get_num_files(&zip.reader); ++i) {
        mz_zip_archive_file_stat entry;
        const char *name = disc_zip_member(&zip, i, &entry);
        if (!name) continue;
        char target[1024];
        if (!*name || SDL_snprintf(target, sizeof target, "%s/%s", stage, name) >= (int)sizeof target)
            ok = fail(job, "Unsafe path or oversized file in ZIP");
        else if (!entry.m_is_supported)
            ok = fail(job, "Cannot unpack %s: encrypted or unsupported ZIP compression", name);
        else if (SDL_GetPathInfo(target, NULL) || mz_zip_reader_locate_file(&zip.reader, entry.m_filename, NULL, 0) != (int)i)
            ok = fail(job, "Duplicate filename in ZIP: %s", name);
        if (!ok) break;
        set_item(job, "Unpacking %s", name);
        ZipOutput out = {job, create(stage, name, job), entry.m_uncomp_size};
        ok = out.io && finish(out.io, mz_zip_reader_extract_to_callback(&zip.reader, i, zip_write, &out, 0), job);
        if (!ok) fail(job, "Could not unpack %s: %s", name, mz_zip_get_error_string(zip.reader.m_last_error));
        else if (!music && i == zip.index) SDL_strlcpy(descriptor, target, 1024);
        if (ok) ++*count;
    }
    mz_zip_reader_end(&zip.reader);
    SDL_CloseIO(io);
    return ok;
}

static Image *open_image(DiscImport *job, const char *path);
static void close_image(void *source);

bool disc_import(DiscImport *job, const char *path, const char *assets)
{
    job->error[0] = '\0';
    job->zip = job->zip || disc_zip_filename(path);
    char stage[1024], backup[1024];
    if (SDL_snprintf(stage, sizeof stage, "%s/.disc-import", assets) >= (int)sizeof stage ||
        SDL_snprintf(backup, sizeof backup, "%s/.disc-backup", assets) >= (int)sizeof backup)
        return fail(job, "Assets directory path is too long: %s", assets);
    if (SDL_GetPathInfo(backup, NULL))
        return fail(job, "Previous import backup still exists: %s", backup);
    if ((SDL_GetPathInfo(stage, NULL) && !disc_discard_tree(stage)) ||
        !SDL_CreateDirectory(stage))
        return fail(job, "%s: %s", stage, SDL_GetError());

    char scratch[sizeof stage + sizeof "/zip"], descriptor[1024];
    SDL_snprintf(scratch, sizeof scratch, "%s/zip", stage);
    size_t count;
    bool ok = !job->zip || disc_unpack_zip(job, path, scratch, descriptor, NULL, &count);
    Image *img = ok ? open_image(job, job->zip ? descriptor : path) : NULL;
    ok = img && extract(img, stage, job);
    if (img) close_image(img);
    if (job->zip && SDL_GetPathInfo(scratch, NULL) && !disc_discard_tree(scratch))
        ok = fail(job, "Cannot remove temporary ZIP files: %s", SDL_GetError());
    if (ok && SDL_GetAtomicInt(&job->cancel)) ok = fail(job, "Import cancelled");
    if (ok && !SDL_CreateDirectory(backup))
        ok = fail(job, "%s: %s", backup, SDL_GetError());
    else if (ok && !disc_move_payload(assets, backup)) {
        ok = fail(job, "Could not stage the previous disc files: %s", SDL_GetError());
        char empty_music[sizeof backup + sizeof "/music"];
        SDL_snprintf(empty_music, sizeof empty_music, "%s/music", backup);
        SDL_RemovePath(empty_music);
        SDL_RemovePath(backup);
    } else if (ok) {
        if (!disc_move_payload(stage, assets)) {
            ok = fail(job, "Could not publish disc files: %s", SDL_GetError());
            if (disc_move_payload(backup, assets)) disc_discard_tree(backup);
        } else if (!disc_discard_tree(backup))
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Could not remove %s: %s", backup, SDL_GetError());
    }
    if (!disc_discard_tree(stage))
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Could not remove %s: %s", stage, SDL_GetError());
    return ok;
}

static void close_image(void *source)
{
    Image *img = source;
    for (unsigned i = 0; i < img->bin_count; ++i)
        if (img->bins[i]) SDL_CloseIO(img->bins[i]);
    if (img->chd) chd_close(img->chd);
    else if (img->chd_io) SDL_CloseIO(img->chd_io);
    free(img->hunk);
    free(img);
}

static Image *open_image(DiscImport *job, const char *path)
{
    job->error[0] = '\0';
    SDL_SetAtomicInt(&job->done, 0);
    SDL_SetAtomicInt(&job->total, 0);
    Image *img = calloc(1, sizeof *img);
    if (!img) {
        fail(job, "Out of memory");
        return NULL;
    }
    const char *ext = SDL_strrchr(path, '.');
    bool ok;
#ifdef __ANDROID__
    if (android_tree_document(path)) ok = cue_load(img, path, job);
    else if (SDL_strncmp(path, "content://", 10) == 0) ok = chd_load(img, path, job);
    else
#endif
    if (ext && !SDL_strcasecmp(ext, ".cue")) ok = cue_load(img, path, job);
    else if (ext && !SDL_strcasecmp(ext, ".chd")) ok = chd_load(img, path, job);
    else ok = fail(job, "Choose a .cue or .chd file");
    if (ok) return img;
    close_image(img);
    return NULL;
}


static bool image_read_extent(void *source, uint32_t lba, size_t bytes, bool stream, void *out)
{
    Image *img = source;
    if (stream && img->tracks[0].mode != MODE2_2336 && img->tracks[0].mode != MODE2_2352)
        return false;
    DiscImport job = {0};
    uint8_t *dst = out;
    if (extent(img, &img->tracks[0], lba, bytes, stream, to_memory, &dst, &job)) return true;
    fprintf(stderr, "[M] disc read at sector %u: %s\n", lba, job.error);
    return false;
}

static size_t image_read_pcm(void *source, unsigned track, uint32_t frame, size_t frames, int16_t *out)
{
    enum { SAMPLES_PER_SECTOR = 588, PCM_READ_AHEAD = 32 };
    Image *img = source;
    const Track *t = &img->tracks[track - 1];
    size_t done = 0;
    while (done < frames) {
        uint32_t sector = frame / SAMPLES_PER_SECTOR;
        if (sector >= t->count) break;
        if (img->pcm_track != track || sector < img->pcm_sector || sector - img->pcm_sector >= img->pcm_sectors) {
            unsigned n = SDL_min(t->count - sector, PCM_READ_AHEAD);
            /* A CHD decompresses whole hunks and read_frames keeps only the last one. Ending the
               refill at a hunk's end means each refill decompresses at most one new hunk, so the
               game thread pays for one hunk every few frames instead of up to five at once. */
            if (t->bin < 0)
                n = SDL_min(n, img->frames_per_hunk - (unsigned)((t->first + sector) % img->frames_per_hunk));
            DiscImport job = {0};
            const uint8_t *bytes = read_frames(img, t, sector, n, &job);
            if (!bytes) {
                fprintf(stderr, "[M] disc audio at track %u, sector %u: %s\n", track, sector, job.error);
                break;
            }
            decode_pcm(img->pcm, bytes, (size_t)n * SAMPLES_PER_SECTOR * 2, t->big_endian);
            img->pcm_track = track;
            img->pcm_sector = sector;
            img->pcm_sectors = n;
        }
        const unsigned offset = frame - img->pcm_sector * SAMPLES_PER_SECTOR;
        const size_t n = SDL_min(frames - done, (size_t)img->pcm_sectors * SAMPLES_PER_SECTOR - offset);
        memcpy(out + done * 2, img->pcm + offset * 2, n * 2 * sizeof *out);
        frame += (uint32_t)n;
        done += n;
    }
    return done;
}

bool disc_image_open(DiscImport *job, const char *path, ShipDisc *disc)
{
    Image *img = open_image(job, path);
    if (!img) return false;
    Entries files = {0};
    bool ok = index_files(img, &files, job);
    const Track *data = &img->tracks[0];
    ShipDisc next = {.track_count = img->count, .image = img, .read_extent = image_read_extent,
                     .read_pcm = image_read_pcm, .close_image = close_image};
    if (ok) {
        next.entries = calloc((size_t)files.count + img->count - 1, sizeof *next.entries);
        if (!next.entries) ok = fail(job, "Out of memory");
    }
    for (unsigned i = 0; ok && i < files.count; ++i) {
        const Entry *file = &files.at[i];
        const uint32_t sectors = (uint32_t)(((uint64_t)file->size + USER - 1) / USER);
        if (file->lba >= data->lba + data->count) {
            unsigned t = 1;
            while (t < img->count && img->tracks[t].lba != file->lba) ++t;
            if (t == img->count || img->listed[t]) {
                ok = fail(job, "No CD audio track for %s at LBA %u", file->path, file->lba);
                break;
            }
            img->listed[t] = true;
            next.leadout = SDL_max(next.leadout, file->lba + sectors);
            continue;
        }
        const bool stream = is_stream(data, file->path);
        const size_t length = strlen(file->path);
        if (file->lba < data->lba || sectors > data->count - (file->lba - data->lba) ||
            length >= sizeof next.entries[0].path || (stream && sectors > UINT32_MAX / FORM2)) {
            ok = fail(job, "Invalid ISO file extent: %s", file->path);
            break;
        }
        ShipDiscEntry *entry = &next.entries[next.count++];
        *entry = (ShipDiscEntry){.lba = file->lba, .sectors = sectors,
                                 .bytes = stream ? sectors * FORM2 : file->size, .stream = stream};
        memcpy(entry->path, file->path, length + 1);
        next.leadout = SDL_max(next.leadout, file->lba + sectors);
    }
    for (unsigned i = 1; ok && i < img->count; ++i) {
        const Track *t = &img->tracks[i];
        if (t->number != i + 1) {
            ok = fail(job, "Expected consecutive CD audio track numbers");
            break;
        }
        next.audio_tracks[t->number] = next.count;
        next.entries[next.count++] = (ShipDiscEntry){.lba = t->lba, .sectors = t->count, .audio = true};
        if (!img->listed[i]) next.leadout = SDL_max(next.leadout, t->lba + t->count);
    }
    free(files.at);
    if (!ok) {
        free(next.entries);
        close_image(img);
        return false;
    }
    *disc = next;
    return true;
}

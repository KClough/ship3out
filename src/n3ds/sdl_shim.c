/* The SDL3 subset G uses (SDL3/SDL.h here), on newlib and libctru. */
#include "SDL3/SDL.h"

#include <3ds.h>
#include <dirent.h>
#include <errno.h>
#include <fnmatch.h>
#include <sys/stat.h>
#include <unistd.h>

static __thread char error_text[160];

const char *SDL_GetError(void) { return error_text; }

bool SDL_SetError(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(error_text, sizeof error_text, fmt, ap);
    va_end(ap);
    return false;
}

static bool errno_error(void) { return SDL_SetError("%s", strerror(errno)); }

static void log_line(const char *kind, const char *fmt, va_list ap)
{
    fputs(kind, stderr);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
}

void SDL_LogError(int category, const char *fmt, ...)
{
    (void)category;
    va_list ap;
    va_start(ap, fmt);
    log_line("ERROR: ", fmt, ap);
    va_end(ap);
}

void SDL_LogWarn(int category, const char *fmt, ...)
{
    (void)category;
    va_list ap;
    va_start(ap, fmt);
    log_line("WARN: ", fmt, ap);
    va_end(ap);
}

size_t SDL_strlcpy(char *dst, const char *src, size_t size)
{
    const size_t n = strlen(src);
    if (size) {
        const size_t c = n < size - 1 ? n : size - 1;
        memcpy(dst, src, c);
        dst[c] = 0;
    }
    return n;
}

size_t SDL_strlcat(char *dst, const char *src, size_t size)
{
    const size_t d = strnlen(dst, size);
    return d + SDL_strlcpy(dst + d, src, size - d);
}

size_t SDL_utf8strlcpy(char *dst, const char *src, size_t size)
{
    if (!size) return 0;
    size_t n = strlen(src);
    if (n >= size) {
        n = size - 1;
        while (n && ((unsigned char)src[n] & 0xc0) == 0x80) --n; /* no cut code point */
    }
    memcpy(dst, src, n);
    dst[n] = 0;
    return n;
}

char *SDL_iconv_string(const char *to, const char *from, const char *in, size_t bytes)
{
    (void)to; (void)from; (void)in; (void)bytes;
    return NULL; /* only Windows paths convert */
}

struct SDL_Mutex { LightLock lock; };

SDL_Mutex *SDL_CreateMutex(void)
{
    SDL_Mutex *m = malloc(sizeof *m);
    if (m) LightLock_Init(&m->lock);
    return m;
}

void SDL_DestroyMutex(SDL_Mutex *m) { free(m); }
void SDL_LockMutex(SDL_Mutex *m) { if (m) LightLock_Lock(&m->lock); }
void SDL_UnlockMutex(SDL_Mutex *m) { if (m) LightLock_Unlock(&m->lock); }

SDL_ThreadID SDL_GetCurrentThreadID(void) { return (SDL_ThreadID)(uintptr_t)threadGetCurrent(); }
Uint64 SDL_GetPerformanceCounter(void) { return svcGetSystemTick(); }
Uint64 SDL_GetPerformanceFrequency(void) { return SYSCLOCK_ARM11; }
Uint64 SDL_GetTicksNS(void) { return svcGetSystemTick() * 1000000000ull / SYSCLOCK_ARM11; }
void SDL_WaitThread(SDL_Thread *t, int *status) { (void)t; if (status) *status = 0; }

bool SDL_GetPathInfo(const char *path, SDL_PathInfo *info)
{
    struct stat st;
    if (stat(path, &st)) {
        if (info) memset(info, 0, sizeof *info);
        return errno_error();
    }
    if (info) {
        memset(info, 0, sizeof *info);
        info->type = S_ISDIR(st.st_mode) ? SDL_PATHTYPE_DIRECTORY : S_ISREG(st.st_mode) ? SDL_PATHTYPE_FILE
                                                                                         : SDL_PATHTYPE_OTHER;
        info->size = (Uint64)st.st_size;
        info->modify_time = (Sint64)st.st_mtime * 1000000000ll;
    }
    return true;
}

bool SDL_CreateDirectory(const char *path)
{
    char buf[512];
    SDL_strlcpy(buf, path, sizeof buf);
    for (char *p = buf + 1; *p; ++p) {
        if (*p != '/') continue;
        *p = 0;
        if (p[-1] != ':') mkdir(buf, 0777);
        *p = '/';
    }
    if (mkdir(buf, 0777) && errno != EEXIST) return errno_error();
    return true;
}

bool SDL_RemovePath(const char *path)
{
    if (!remove(path) || !rmdir(path)) return true;
    return errno == ENOENT ? true : errno_error();
}

bool SDL_RenamePath(const char *from, const char *to)
{
    remove(to); /* FAT rename does not replace */
    return rename(from, to) ? errno_error() : true;
}

bool SDL_CopyFile(const char *from, const char *to)
{
    size_t n;
    void *data = SDL_LoadFile(from, &n);
    if (!data) return false;
    const bool ok = SDL_SaveFile(to, data, n);
    free(data);
    return ok;
}

bool SDL_EnumerateDirectory(const char *path, SDL_EnumerateDirectoryCallback cb, void *userdata)
{
    DIR *d = opendir(path);
    if (!d) return errno_error();
    char dir[512];
    snprintf(dir, sizeof dir, "%s%s", path, *path && path[strlen(path) - 1] == '/' ? "" : "/");
    struct dirent *e;
    SDL_EnumerationResult r = SDL_ENUM_CONTINUE;
    while (r == SDL_ENUM_CONTINUE && (e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        r = cb(userdata, dir, e->d_name);
    }
    closedir(d);
    return r != SDL_ENUM_FAILURE;
}

char **SDL_GlobDirectory(const char *path, const char *pattern, int flags, int *count)
{
    (void)flags;
    if (count) *count = 0;
    DIR *d = opendir(path);
    if (!d) { errno_error(); return NULL; }
    size_t n = 0, cap = 8, bytes = 0;
    char **names = malloc(cap * sizeof *names);
    struct dirent *e;
    while (names && (e = readdir(d))) {
        if (pattern && fnmatch(pattern, e->d_name, 0)) continue;
        if (n + 1 >= cap) {
            char **grown = realloc(names, (cap *= 2) * sizeof *names);
            if (!grown) break;
            names = grown;
        }
        names[n++] = strdup(e->d_name);
        bytes += strlen(e->d_name) + 1;
    }
    closedir(d);
    if (!names) return NULL;
    /* SDL returns one allocation: the pointers, then the strings. */
    char **out = malloc((n + 1) * sizeof *out + bytes);
    if (out) {
        char *at = (char *)(out + n + 1);
        for (size_t i = 0; i < n; ++i) {
            out[i] = at;
            at = stpcpy(at, names[i]) + 1;
        }
        out[n] = NULL;
        if (count) *count = (int)n;
    }
    for (size_t i = 0; i < n; ++i) free(names[i]);
    free(names);
    return out;
}

const char *SDL_GetBasePath(void) { return "sdmc:/3ds/ship3out/"; }

void *SDL_LoadFile(const char *file, size_t *datasize)
{
    FILE *f = fopen(file, "rb");
    if (!f) { errno_error(); return NULL; }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *data = n >= 0 ? malloc((size_t)n + 1) : NULL;
    if (data && fread(data, 1, (size_t)n, f) != (size_t)n) { free(data); data = NULL; }
    fclose(f);
    if (!data) { SDL_SetError("cannot read %s", file); return NULL; }
    data[n] = 0;
    if (datasize) *datasize = (size_t)n;
    return data;
}

bool SDL_SaveFile(const char *file, const void *data, size_t datasize)
{
    FILE *f = fopen(file, "wb");
    if (!f) return errno_error();
    const bool ok = fwrite(data, 1, datasize, f) == datasize;
    return (fclose(f) == 0 && ok) ? true : SDL_SetError("cannot write %s", file);
}

/* IO streams: a callback table, as SDL's own. */
struct SDL_IOStream {
    SDL_IOStreamInterface iface;
    void *userdata;
    SDL_IOStatus status;
};

typedef struct { FILE *f; } FileIO;

static Sint64 file_size(void *u)
{
    FILE *f = ((FileIO *)u)->f;
    const long at = ftell(f);
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, at, SEEK_SET);
    return n;
}

static Sint64 file_seek(void *u, Sint64 offset, SDL_IOWhence whence)
{
    FILE *f = ((FileIO *)u)->f;
    const int w = whence == SDL_IO_SEEK_SET ? SEEK_SET : whence == SDL_IO_SEEK_CUR ? SEEK_CUR : SEEK_END;
    if (fseeko(f, (off_t)offset, w)) return -1;
    return (Sint64)ftello(f);
}

static size_t file_read(void *u, void *ptr, size_t size, SDL_IOStatus *status)
{
    FILE *f = ((FileIO *)u)->f;
    const size_t n = fread(ptr, 1, size, f);
    if (n < size) *status = ferror(f) ? SDL_IO_STATUS_ERROR : SDL_IO_STATUS_EOF;
    return n;
}

static size_t file_write(void *u, const void *ptr, size_t size, SDL_IOStatus *status)
{
    const size_t n = fwrite(ptr, 1, size, ((FileIO *)u)->f);
    if (n < size) *status = SDL_IO_STATUS_ERROR;
    return n;
}

static bool file_flush(void *u, SDL_IOStatus *status)
{
    if (fflush(((FileIO *)u)->f)) { *status = SDL_IO_STATUS_ERROR; return false; }
    return true;
}

static bool file_close(void *u)
{
    const bool ok = fclose(((FileIO *)u)->f) == 0;
    free(u);
    return ok;
}

SDL_IOStream *SDL_OpenIO(const SDL_IOStreamInterface *iface, void *userdata)
{
    SDL_IOStream *io = calloc(1, sizeof *io);
    if (!io) { SDL_OutOfMemory(); return NULL; }
    io->iface = *iface;
    io->userdata = userdata;
    return io;
}

SDL_IOStream *SDL_IOFromFile(const char *file, const char *mode)
{
    FILE *f = fopen(file, mode);
    if (!f) { errno_error(); return NULL; }
    setvbuf(f, NULL, _IOFBF, 32 << 10);
    FileIO *u = malloc(sizeof *u);
    if (!u) { fclose(f); SDL_OutOfMemory(); return NULL; }
    u->f = f;
    SDL_IOStreamInterface iface;
    SDL_INIT_INTERFACE(&iface);
    iface.size = file_size;
    iface.seek = file_seek;
    iface.read = file_read;
    iface.write = file_write;
    iface.flush = file_flush;
    iface.close = file_close;
    SDL_IOStream *io = SDL_OpenIO(&iface, u);
    if (!io) file_close(u);
    return io;
}

typedef struct { uint8_t *data; size_t size, cap, at; } MemIO;

static Sint64 mem_size(void *u) { return (Sint64)((MemIO *)u)->size; }

static Sint64 mem_seek(void *u, Sint64 offset, SDL_IOWhence whence)
{
    MemIO *m = u;
    const Sint64 base = whence == SDL_IO_SEEK_SET ? 0 : whence == SDL_IO_SEEK_CUR ? (Sint64)m->at : (Sint64)m->size;
    const Sint64 to = base + offset;
    if (to < 0) return -1;
    m->at = (size_t)to;
    return to;
}

static size_t mem_read(void *u, void *ptr, size_t size, SDL_IOStatus *status)
{
    MemIO *m = u;
    const size_t left = m->at < m->size ? m->size - m->at : 0, n = size < left ? size : left;
    memcpy(ptr, m->data + m->at, n);
    m->at += n;
    if (n < size) *status = SDL_IO_STATUS_EOF;
    return n;
}

static size_t mem_write(void *u, const void *ptr, size_t size, SDL_IOStatus *status)
{
    MemIO *m = u;
    if (m->at + size + 1 > m->cap) {
        size_t cap = m->cap ? m->cap : 1024;
        while (cap < m->at + size + 1) cap *= 2;
        uint8_t *grown = realloc(m->data, cap);
        if (!grown) { *status = SDL_IO_STATUS_ERROR; return 0; }
        m->data = grown;
        m->cap = cap;
    }
    if (m->at > m->size) memset(m->data + m->size, 0, m->at - m->size);
    memcpy(m->data + m->at, ptr, size);
    m->at += size;
    if (m->at > m->size) m->size = m->at;
    m->data[m->size] = 0;
    return size;
}

static bool mem_close(void *u)
{
    free(((MemIO *)u)->data);
    free(u);
    return true;
}

SDL_IOStream *SDL_IOFromDynamicMem(void)
{
    MemIO *m = calloc(1, sizeof *m);
    if (!m) { SDL_OutOfMemory(); return NULL; }
    SDL_IOStreamInterface iface;
    SDL_INIT_INTERFACE(&iface);
    iface.size = mem_size;
    iface.seek = mem_seek;
    iface.read = mem_read;
    iface.write = mem_write;
    iface.close = mem_close;
    SDL_IOStream *io = SDL_OpenIO(&iface, m);
    if (!io) free(m);
    return io;
}

SDL_PropertiesID SDL_GetIOProperties(SDL_IOStream *io) { return (SDL_PropertiesID)(uintptr_t)io; }

void *SDL_GetPointerProperty(SDL_PropertiesID id, const char *name, void *default_value)
{
    SDL_IOStream *io = (SDL_IOStream *)(uintptr_t)id;
    if (io && io->iface.write == mem_write && !strcmp(name, SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER))
        return ((MemIO *)io->userdata)->data;
    return default_value;
}

bool SDL_CloseIO(SDL_IOStream *io)
{
    if (!io) return false;
    const bool ok = io->iface.close ? io->iface.close(io->userdata) : true;
    free(io);
    return ok;
}

size_t SDL_ReadIO(SDL_IOStream *io, void *ptr, size_t size)
{
    if (!io->iface.read) { io->status = SDL_IO_STATUS_WRITEONLY; return 0; }
    io->status = SDL_IO_STATUS_READY;
    return size ? io->iface.read(io->userdata, ptr, size, &io->status) : 0;
}

size_t SDL_WriteIO(SDL_IOStream *io, const void *ptr, size_t size)
{
    if (!io->iface.write) { io->status = SDL_IO_STATUS_READONLY; return 0; }
    io->status = SDL_IO_STATUS_READY;
    return size ? io->iface.write(io->userdata, ptr, size, &io->status) : 0;
}

Sint64 SDL_SeekIO(SDL_IOStream *io, Sint64 offset, SDL_IOWhence whence)
{
    return io->iface.seek ? io->iface.seek(io->userdata, offset, whence) : -1;
}

Sint64 SDL_TellIO(SDL_IOStream *io) { return SDL_SeekIO(io, 0, SDL_IO_SEEK_CUR); }
Sint64 SDL_GetIOSize(SDL_IOStream *io) { return io->iface.size ? io->iface.size(io->userdata) : -1; }

bool SDL_FlushIO(SDL_IOStream *io)
{
    io->status = SDL_IO_STATUS_READY;
    return io->iface.flush ? io->iface.flush(io->userdata, &io->status) : true;
}

SDL_IOStatus SDL_GetIOStatus(SDL_IOStream *io) { return io->status; }

size_t SDL_IOprintf(SDL_IOStream *io, const char *fmt, ...)
{
    char *text = NULL;
    va_list ap;
    va_start(ap, fmt);
    const int n = vasprintf(&text, fmt, ap);
    va_end(ap);
    if (n < 0) return 0;
    const size_t w = SDL_WriteIO(io, text, (size_t)n);
    free(text);
    return w;
}

bool SDL_WriteU8(SDL_IOStream *io, Uint8 v) { return SDL_WriteIO(io, &v, 1) == 1; }
bool SDL_WriteU16LE(SDL_IOStream *io, Uint16 v) { return SDL_WriteIO(io, &v, 2) == 2; }
bool SDL_WriteU32LE(SDL_IOStream *io, Uint32 v) { return SDL_WriteIO(io, &v, 4) == 4; }

/* Audio streams: to signed 16-bit stereo at the target rate, linear. */
struct SDL_AudioStream {
    SDL_AudioSpec src, dst;
    int16_t *in;           /* source frames, converted to S16 stereo, not yet resampled */
    size_t frames, cap;
    uint64_t pos;          /* 32.32 position into `in` */
    uint64_t step;
    uint8_t partial[8];
    size_t partial_bytes;
};

SDL_AudioStream *SDL_CreateAudioStream(const SDL_AudioSpec *src, const SDL_AudioSpec *dst)
{
    if (!src || !dst || src->channels < 1 || src->channels > 2 || src->freq <= 0 || dst->freq <= 0 ||
        dst->channels != 2 || dst->format != SDL_AUDIO_S16) {
        SDL_SetError("unsupported audio conversion");
        return NULL;
    }
    SDL_AudioStream *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    s->src = *src;
    s->dst = *dst;
    s->step = ((uint64_t)src->freq << 32) / (uint64_t)dst->freq;
    return s;
}

void SDL_DestroyAudioStream(SDL_AudioStream *s)
{
    if (!s) return;
    free(s->in);
    free(s);
}

static int16_t clamp16(float v)
{
    v *= 32768.0f;
    return v >= 32767.0f ? 32767 : v <= -32768.0f ? -32768 : (int16_t)v;
}

bool SDL_PutAudioStreamData(SDL_AudioStream *s, const void *buf, int len)
{
    const size_t sample = s->src.format == SDL_AUDIO_F32 ? 4 : 2;
    const size_t frame = sample * (size_t)s->src.channels;
    const uint8_t *p = buf;
    size_t n = (size_t)len;
    while (n) {
        if (s->partial_bytes || n < frame) {
            const size_t take = SDL_min(frame - s->partial_bytes, n);
            memcpy(s->partial + s->partial_bytes, p, take);
            s->partial_bytes += take;
            p += take;
            n -= take;
            if (s->partial_bytes < frame) break;
            s->partial_bytes = 0;
            if (!SDL_PutAudioStreamData(s, s->partial, (int)frame)) return false;
            continue;
        }
        const size_t frames = n / frame;
        if (s->frames + frames > s->cap) {
            size_t cap = s->cap ? s->cap : 4096;
            while (cap < s->frames + frames) cap *= 2;
            int16_t *grown = realloc(s->in, cap * 2 * sizeof *grown);
            if (!grown) return SDL_OutOfMemory();
            s->in = grown;
            s->cap = cap;
        }
        int16_t *out = s->in + s->frames * 2;
        for (size_t i = 0; i < frames; ++i, p += frame) {
            int16_t l, r;
            if (sample == 4) {
                float fl, fr;
                memcpy(&fl, p, 4);
                if (s->src.channels == 2) memcpy(&fr, p + 4, 4); else fr = fl;
                l = clamp16(fl);
                r = clamp16(fr);
            } else {
                memcpy(&l, p, 2);
                if (s->src.channels == 2) memcpy(&r, p + 2, 2); else r = l;
            }
            out[2 * i] = l;
            out[2 * i + 1] = r;
        }
        s->frames += frames;
        n -= frames * frame;
    }
    return true;
}

int SDL_GetAudioStreamData(SDL_AudioStream *s, void *buf, int len)
{
    int16_t *out = buf;
    const size_t want = (size_t)len / 4;
    size_t made = 0;
    while (made < want) {
        const size_t i = (size_t)(s->pos >> 32);
        if (i + 1 >= s->frames) break;
        const int32_t f = (int32_t)((s->pos >> 16) & 0xffff);
        const int16_t *a = s->in + i * 2;
        out[2 * made] = (int16_t)(a[0] + (((a[2] - a[0]) * f) >> 16));
        out[2 * made + 1] = (int16_t)(a[1] + (((a[3] - a[1]) * f) >> 16));
        ++made;
        s->pos += s->step;
    }
    const size_t used = (size_t)(s->pos >> 32);
    if (used) {
        memmove(s->in, s->in + used * 2, (s->frames - used) * 2 * sizeof *s->in);
        s->frames -= used;
        s->pos -= (uint64_t)used << 32;
    }
    return (int)(made * 4);
}

bool SDL_FlushAudioStream(SDL_AudioStream *s)
{
    if (s->frames) { /* let the last frame play: duplicate it */
        SDL_PutAudioStreamData(s, s->in + (s->frames - 1) * 2, 4 * (s->src.format == SDL_AUDIO_F32 ? 2 : 1) *
                                                                       (size_t)s->src.channels / 2);
    }
    return true;
}

static const char *const button_names[SDL_GAMEPAD_BUTTON_COUNT] = {
    "a", "b", "x", "y", "back", "guide", "start", "leftstick", "rightstick", "leftshoulder", "rightshoulder",
    "dpup", "dpdown", "dpleft", "dpright", "misc1", "paddle1", "paddle2", "paddle3", "paddle4", "touchpad",
    "misc2", "misc3", "misc4", "misc5", "misc6",
};
static const char *const axis_names[SDL_GAMEPAD_AXIS_COUNT] = {
    "leftx", "lefty", "rightx", "righty", "lefttrigger", "righttrigger",
};

const char *SDL_GetGamepadStringForButton(SDL_GamepadButton b)
{
    return b >= 0 && b < SDL_GAMEPAD_BUTTON_COUNT ? button_names[b] : NULL;
}

const char *SDL_GetGamepadStringForAxis(SDL_GamepadAxis a)
{
    return a >= 0 && a < SDL_GAMEPAD_AXIS_COUNT ? axis_names[a] : NULL;
}

SDL_GamepadButton SDL_GetGamepadButtonFromString(const char *s)
{
    for (int i = 0; s && i < SDL_GAMEPAD_BUTTON_COUNT; ++i)
        if (!strcasecmp(s, button_names[i])) return (SDL_GamepadButton)i;
    return SDL_GAMEPAD_BUTTON_INVALID;
}

SDL_GamepadAxis SDL_GetGamepadAxisFromString(const char *s)
{
    for (int i = 0; s && i < SDL_GAMEPAD_AXIS_COUNT; ++i)
        if (!strcasecmp(s, axis_names[i])) return (SDL_GamepadAxis)i;
    return SDL_GAMEPAD_AXIS_INVALID;
}

static const struct { SDL_Scancode code; const char *name; } scancodes[] = {
    {SDL_SCANCODE_A, "A"}, {SDL_SCANCODE_Q, "Q"}, {SDL_SCANCODE_S, "S"}, {SDL_SCANCODE_W, "W"},
    {SDL_SCANCODE_X, "X"}, {SDL_SCANCODE_Z, "Z"}, {SDL_SCANCODE_RETURN, "Return"},
    {SDL_SCANCODE_ESCAPE, "Escape"}, {SDL_SCANCODE_RIGHT, "Right"}, {SDL_SCANCODE_LEFT, "Left"},
    {SDL_SCANCODE_DOWN, "Down"}, {SDL_SCANCODE_UP, "Up"}, {SDL_SCANCODE_KP_MULTIPLY, "Keypad *"},
    {SDL_SCANCODE_KP_MINUS, "Keypad -"}, {SDL_SCANCODE_KP_ENTER, "Keypad Enter"},
    {SDL_SCANCODE_KP_1, "Keypad 1"}, {SDL_SCANCODE_KP_2, "Keypad 2"}, {SDL_SCANCODE_KP_3, "Keypad 3"},
    {SDL_SCANCODE_KP_4, "Keypad 4"}, {SDL_SCANCODE_KP_5, "Keypad 5"}, {SDL_SCANCODE_KP_6, "Keypad 6"},
    {SDL_SCANCODE_KP_7, "Keypad 7"}, {SDL_SCANCODE_KP_8, "Keypad 8"}, {SDL_SCANCODE_KP_9, "Keypad 9"},
    {SDL_SCANCODE_KP_0, "Keypad 0"}, {SDL_SCANCODE_KP_PERIOD, "Keypad ."},
    {SDL_SCANCODE_LSHIFT, "Left Shift"}, {SDL_SCANCODE_RSHIFT, "Right Shift"},
};

const char *SDL_GetScancodeName(SDL_Scancode code)
{
    for (size_t i = 0; i < SDL_arraysize(scancodes); ++i)
        if (scancodes[i].code == code) return scancodes[i].name;
    return "";
}

SDL_Scancode SDL_GetScancodeFromName(const char *name)
{
    for (size_t i = 0; name && i < SDL_arraysize(scancodes); ++i)
        if (!strcasecmp(name, scancodes[i].name)) return scancodes[i].code;
    return SDL_SCANCODE_UNKNOWN;
}

/* Not SDL: the few SDL3 utility calls G's side uses, on libc and libctru
 * (src/n3ds/sdl_shim.c). The 3DS host draws and plays sound itself. */
#ifndef SHIP_N3DS_SDL_SHIM_H
#define SHIP_N3DS_SDL_SHIM_H

#include <ctype.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define SDLCALL
int asprintf(char **, const char *, ...);
int vasprintf(char **, const char *, va_list);
#define SDL_INIT_INTERFACE(iface) do { memset((iface), 0, sizeof *(iface)); (iface)->version = sizeof *(iface); } while (0)
typedef int64_t Sint64;
typedef uint64_t Uint64;
typedef int32_t Sint32;
typedef uint32_t Uint32;
typedef int16_t Sint16;
typedef uint16_t Uint16;
typedef uint8_t Uint8;
typedef int8_t Sint8;

#include <math.h>
#define SDL_PI_F 3.14159265358979323846f
#define SDL_round round
#define SDL_cosf cosf
#define SDL_sinf sinf
#define SDL_atan2f atan2f
#define SDL_sqrtf sqrtf
#define SDL_fabsf fabsf
#define SDL_clamp(x, a, b) ((x) < (a) ? (a) : (x) > (b) ? (b) : (x))
#define SDL_arraysize(a) (sizeof(a) / sizeof((a)[0]))
#define SDL_min(a, b) ((a) < (b) ? (a) : (b))
#define SDL_max(a, b) ((a) > (b) ? (a) : (b))
#define SDL_malloc malloc
#define SDL_calloc calloc
#define SDL_realloc realloc
#define SDL_free free
#define SDL_memcpy memcpy
#define SDL_memmove memmove
#define SDL_memcmp memcmp
#define SDL_strlen strlen
#define SDL_strnlen strnlen
#define SDL_strcmp strcmp
#define SDL_strncmp strncmp
#define SDL_strcasecmp strcasecmp
#define SDL_strncasecmp strncasecmp
#define SDL_strchr strchr
#define SDL_strrchr strrchr
#define SDL_strdup strdup
#define SDL_strndup strndup
#define SDL_strtoul strtoul
#define SDL_tolower tolower
#define SDL_snprintf snprintf
#define SDL_vsnprintf vsnprintf
#define SDL_asprintf asprintf
#define SDL_qsort qsort
size_t SDL_strlcpy(char *dst, const char *src, size_t size);
size_t SDL_strlcat(char *dst, const char *src, size_t size);
size_t SDL_utf8strlcpy(char *dst, const char *src, size_t size);
char *SDL_iconv_string(const char *to, const char *from, const char *in, size_t bytes);

const char *SDL_GetError(void);
bool SDL_SetError(const char *fmt, ...);
#define SDL_OutOfMemory() SDL_SetError("out of memory")
enum { SDL_LOG_CATEGORY_APPLICATION };
void SDL_LogError(int category, const char *fmt, ...);
void SDL_LogWarn(int category, const char *fmt, ...);

typedef struct { volatile int value; } SDL_AtomicInt;
static inline int SDL_GetAtomicInt(SDL_AtomicInt *a) { return __atomic_load_n(&a->value, __ATOMIC_SEQ_CST); }
static inline int SDL_SetAtomicInt(SDL_AtomicInt *a, int v) { return __atomic_exchange_n(&a->value, v, __ATOMIC_SEQ_CST); }
static inline int SDL_AddAtomicInt(SDL_AtomicInt *a, int v) { return __atomic_fetch_add(&a->value, v, __ATOMIC_SEQ_CST); }

typedef struct SDL_Mutex SDL_Mutex;
SDL_Mutex *SDL_CreateMutex(void);
void SDL_DestroyMutex(SDL_Mutex *);
void SDL_LockMutex(SDL_Mutex *);
void SDL_UnlockMutex(SDL_Mutex *);
typedef uint64_t SDL_ThreadID;
SDL_ThreadID SDL_GetCurrentThreadID(void);
Uint64 SDL_GetPerformanceCounter(void);
Uint64 SDL_GetPerformanceFrequency(void);
Uint64 SDL_GetTicksNS(void);
typedef struct SDL_Thread SDL_Thread;
void SDL_WaitThread(SDL_Thread *, int *);

/* Paths */
typedef enum { SDL_PATHTYPE_NONE, SDL_PATHTYPE_FILE, SDL_PATHTYPE_DIRECTORY, SDL_PATHTYPE_OTHER } SDL_PathType;
typedef struct { SDL_PathType type; Uint64 size; Sint64 create_time, modify_time, access_time; } SDL_PathInfo;
typedef enum { SDL_ENUM_CONTINUE, SDL_ENUM_SUCCESS, SDL_ENUM_FAILURE } SDL_EnumerationResult;
typedef SDL_EnumerationResult (*SDL_EnumerateDirectoryCallback)(void *userdata, const char *dirname, const char *fname);
bool SDL_GetPathInfo(const char *path, SDL_PathInfo *info);
bool SDL_CreateDirectory(const char *path);
bool SDL_RemovePath(const char *path);
bool SDL_RenamePath(const char *from, const char *to);
bool SDL_CopyFile(const char *from, const char *to);
bool SDL_EnumerateDirectory(const char *path, SDL_EnumerateDirectoryCallback cb, void *userdata);
char **SDL_GlobDirectory(const char *path, const char *pattern, int flags, int *count);
const char *SDL_GetBasePath(void);
void *SDL_LoadFile(const char *file, size_t *datasize);
bool SDL_SaveFile(const char *file, const void *data, size_t datasize);

/* IO streams */
typedef enum { SDL_IO_STATUS_READY, SDL_IO_STATUS_ERROR, SDL_IO_STATUS_EOF, SDL_IO_STATUS_NOT_READY,
               SDL_IO_STATUS_READONLY, SDL_IO_STATUS_WRITEONLY } SDL_IOStatus;
typedef enum { SDL_IO_SEEK_SET, SDL_IO_SEEK_CUR, SDL_IO_SEEK_END } SDL_IOWhence;
typedef struct {
    Uint32 version;
    Sint64 (*size)(void *userdata);
    Sint64 (*seek)(void *userdata, Sint64 offset, SDL_IOWhence whence);
    size_t (*read)(void *userdata, void *ptr, size_t size, SDL_IOStatus *status);
    size_t (*write)(void *userdata, const void *ptr, size_t size, SDL_IOStatus *status);
    bool (*flush)(void *userdata, SDL_IOStatus *status);
    bool (*close)(void *userdata);
} SDL_IOStreamInterface;
typedef struct SDL_IOStream SDL_IOStream;
typedef Uint32 SDL_PropertiesID;
#define SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER "SDL.iostream.dynamic.memory"
SDL_IOStream *SDL_IOFromFile(const char *file, const char *mode);
SDL_IOStream *SDL_IOFromDynamicMem(void);
SDL_IOStream *SDL_OpenIO(const SDL_IOStreamInterface *iface, void *userdata);
bool SDL_CloseIO(SDL_IOStream *);
size_t SDL_ReadIO(SDL_IOStream *, void *ptr, size_t size);
size_t SDL_WriteIO(SDL_IOStream *, const void *ptr, size_t size);
Sint64 SDL_SeekIO(SDL_IOStream *, Sint64 offset, SDL_IOWhence whence);
Sint64 SDL_TellIO(SDL_IOStream *);
Sint64 SDL_GetIOSize(SDL_IOStream *);
bool SDL_FlushIO(SDL_IOStream *);
SDL_IOStatus SDL_GetIOStatus(SDL_IOStream *);
size_t SDL_IOprintf(SDL_IOStream *, const char *fmt, ...);
bool SDL_WriteU8(SDL_IOStream *, Uint8);
bool SDL_WriteU16LE(SDL_IOStream *, Uint16);
bool SDL_WriteU32LE(SDL_IOStream *, Uint32);
SDL_PropertiesID SDL_GetIOProperties(SDL_IOStream *);
void *SDL_GetPointerProperty(SDL_PropertiesID, const char *name, void *default_value);

/* Audio conversion (music_decode.c): S16/F32 stereo or mono at any rate to S16 stereo. */
typedef enum { SDL_AUDIO_UNKNOWN = 0, SDL_AUDIO_S16 = 0x8010, SDL_AUDIO_S16LE = 0x8010, SDL_AUDIO_F32 = 0x8120 } SDL_AudioFormat;
typedef struct { SDL_AudioFormat format; int channels; int freq; } SDL_AudioSpec;
typedef struct SDL_AudioStream SDL_AudioStream;
SDL_AudioStream *SDL_CreateAudioStream(const SDL_AudioSpec *src, const SDL_AudioSpec *dst);
void SDL_DestroyAudioStream(SDL_AudioStream *);
bool SDL_PutAudioStreamData(SDL_AudioStream *, const void *buf, int len);
int SDL_GetAudioStreamData(SDL_AudioStream *, void *buf, int len);
bool SDL_FlushAudioStream(SDL_AudioStream *);

/* Gamepad and keyboard names (config.c), SDL's own spellings. */
typedef enum {
    SDL_GAMEPAD_BUTTON_INVALID = -1, SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_WEST,
    SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_GUIDE, SDL_GAMEPAD_BUTTON_START,
    SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
    SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN,
    SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_MISC1,
    SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1, SDL_GAMEPAD_BUTTON_LEFT_PADDLE1, SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2,
    SDL_GAMEPAD_BUTTON_LEFT_PADDLE2, SDL_GAMEPAD_BUTTON_TOUCHPAD, SDL_GAMEPAD_BUTTON_MISC2,
    SDL_GAMEPAD_BUTTON_MISC3, SDL_GAMEPAD_BUTTON_MISC4, SDL_GAMEPAD_BUTTON_MISC5, SDL_GAMEPAD_BUTTON_MISC6,
    SDL_GAMEPAD_BUTTON_COUNT
} SDL_GamepadButton;
typedef enum {
    SDL_GAMEPAD_AXIS_INVALID = -1, SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY, SDL_GAMEPAD_AXIS_RIGHTX,
    SDL_GAMEPAD_AXIS_RIGHTY, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_GAMEPAD_AXIS_COUNT
} SDL_GamepadAxis;
const char *SDL_GetGamepadStringForButton(SDL_GamepadButton);
const char *SDL_GetGamepadStringForAxis(SDL_GamepadAxis);
SDL_GamepadButton SDL_GetGamepadButtonFromString(const char *);
SDL_GamepadAxis SDL_GetGamepadAxisFromString(const char *);

typedef enum {
    SDL_SCANCODE_UNKNOWN = 0,
    SDL_SCANCODE_A = 4, SDL_SCANCODE_N = 17, SDL_SCANCODE_P = 19, SDL_SCANCODE_Q = 20, SDL_SCANCODE_S = 22, SDL_SCANCODE_W = 26, SDL_SCANCODE_X = 27,
    SDL_SCANCODE_Z = 29, SDL_SCANCODE_RETURN = 40, SDL_SCANCODE_ESCAPE = 41, SDL_SCANCODE_BACKSPACE = 42, SDL_SCANCODE_TAB = 43,
    SDL_SCANCODE_SPACE = 44, SDL_SCANCODE_F1 = 58, SDL_SCANCODE_F2, SDL_SCANCODE_F3, SDL_SCANCODE_F4, SDL_SCANCODE_F5,
    SDL_SCANCODE_F6, SDL_SCANCODE_F7, SDL_SCANCODE_F8, SDL_SCANCODE_F9, SDL_SCANCODE_F10, SDL_SCANCODE_F11, SDL_SCANCODE_F12,
    SDL_SCANCODE_PAGEUP = 75, SDL_SCANCODE_DELETE = 76, SDL_SCANCODE_PAGEDOWN = 78,
    SDL_SCANCODE_RIGHT = 79, SDL_SCANCODE_LEFT = 80, SDL_SCANCODE_DOWN = 81, SDL_SCANCODE_UP = 82,
    SDL_SCANCODE_KP_MULTIPLY = 85, SDL_SCANCODE_KP_MINUS = 86, SDL_SCANCODE_KP_ENTER = 88,
    SDL_SCANCODE_KP_1 = 89, SDL_SCANCODE_KP_2, SDL_SCANCODE_KP_3, SDL_SCANCODE_KP_4, SDL_SCANCODE_KP_5,
    SDL_SCANCODE_KP_6, SDL_SCANCODE_KP_7, SDL_SCANCODE_KP_8, SDL_SCANCODE_KP_9, SDL_SCANCODE_KP_0,
    SDL_SCANCODE_KP_PERIOD, SDL_SCANCODE_LSHIFT = 225, SDL_SCANCODE_RSHIFT = 229, SDL_SCANCODE_COUNT = 512
} SDL_Scancode;
const char *SDL_GetScancodeName(SDL_Scancode);
SDL_Scancode SDL_GetScancodeFromName(const char *);

#endif

#define _GNU_SOURCE
#include "activation.h"
#include "storage.h"
#include "wipe/log.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef SHIP_WAYLAND_ACTIVATION
#include "xdg-activation-client.h"
#endif

#ifdef _WIN32
#include <windows.h>
#endif

#ifndef __EMSCRIPTEN__
#include "../disc_import.h"

static char isolated_data[1024];
#ifdef _WIN32
static HANDLE instance_file = INVALID_HANDLE_VALUE;
#endif

static void remove_isolated_data(void)
{
#ifdef _WIN32
    if (instance_file != INVALID_HANDLE_VALUE) CloseHandle(instance_file);
#endif
    if (!disc_discard_tree(isolated_data)) fprintf(stderr, "Could not remove temporary data in %s\n", isolated_data);
}

#ifdef _WIN32
static HANDLE activation_event;
#elif !defined(__ANDROID__) && !defined(__SWITCH__)
static volatile sig_atomic_t activation_requested;
static int instance_fd;
#ifdef SHIP_WAYLAND_ACTIVATION
enum { ACTIVATION_TOKEN_CAPACITY = 1024 };

static void activation_global(void *data, struct wl_registry *registry, uint32_t name, const char *interface,
                              uint32_t version)
{
    (void)version;
    if (!strcmp(interface, xdg_activation_v1_interface.name)) {
        struct xdg_activation_v1 **activation = data;
        *activation = wl_registry_bind(registry, name, &xdg_activation_v1_interface, 1);
    }
}

static void activation_removed(void *data, struct wl_registry *registry, uint32_t name)
{
    (void)data;
    (void)registry;
    (void)name;
}

static bool activate_with_launcher_token(SDL_Window *window)
{
    char token[ACTIVATION_TOKEN_CAPACITY];
    const ssize_t size = pread(instance_fd, token, sizeof token, 0);
    if (size < 2 || !*token || !memchr(token, '\0', (size_t)size)) return false;
    const SDL_PropertiesID props = SDL_GetWindowProperties(window);
    struct wl_display *display = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, NULL);
    struct wl_surface *surface = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, NULL);
    if (!display || !surface) return false;
    struct wl_event_queue *queue = wl_display_create_queue(display);
    if (!queue) return false;
    struct wl_registry *registry = wl_display_get_registry(display);
    struct xdg_activation_v1 *activation = NULL;
    if (registry) {
        static const struct wl_registry_listener listener = {activation_global, activation_removed};
        wl_proxy_set_queue((struct wl_proxy *)registry, queue);
        wl_registry_add_listener(registry, &listener, &activation);
        wl_display_roundtrip_queue(display, queue);
        wl_registry_destroy(registry);
    }
    const bool sent = activation != NULL;
    if (sent) {
        xdg_activation_v1_activate(activation, token, surface);
        xdg_activation_v1_destroy(activation);
    }
    wl_event_queue_destroy(queue);
    return sent;
}
#endif

static void request_activation(int signal)
{
    (void)signal;
    activation_requested = 1;
}
#endif

/* The OS releases ownership on exit, including after a crash. */
static int claim_instance(bool activate)
{
#if !defined(__ANDROID__) && !defined(__SWITCH__)
    char directory[1024], lock_path[sizeof directory + sizeof "instance.lock"];
    config_local_directory(directory, sizeof directory, "");
    if (!SDL_CreateDirectory(directory)) return -1;
    SDL_snprintf(lock_path, sizeof lock_path, "%sinstance.lock", directory);
#ifdef _WIN32
    /* Lock the file, not the spelling of the path. Directory junctions,
     * drive aliases and case differences must also share the focus event. */
    wchar_t wide[sizeof lock_path];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, lock_path, -1, wide, SDL_arraysize(wide))) return -1;
    instance_file = CreateFileW(wide, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                                OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (instance_file == INVALID_HANDLE_VALUE) return -1;
    BY_HANDLE_FILE_INFORMATION info;
    if (!GetFileInformationByHandle(instance_file, &info)) return -1;
    char name[64];
    snprintf(name, sizeof name, "Local\\ship3out-focus-%08lx-%08lx%08lx", info.dwVolumeSerialNumber,
             info.nFileIndexHigh, info.nFileIndexLow);
    activation_event = CreateEventA(NULL, FALSE, FALSE, name);
    if (!activation_event) return -1;
    OVERLAPPED offset = {0};
    if (LockFileEx(instance_file, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &offset)) return 1;
    if (GetLastError() != ERROR_LOCK_VIOLATION) return -1;
    return !activate || SetEvent(activation_event) ? 0 : -1;
#else
    instance_fd = open(lock_path, O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    if (instance_fd < 0) return -1;
    struct sigaction action = {.sa_handler = request_activation, .sa_flags = SA_RESTART};
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGURG, &action, NULL) < 0) return -1;
    for (;;) {
        struct flock lock = {.l_type = F_WRLCK, .l_whence = SEEK_SET};
        if (fcntl(instance_fd, F_SETLK, &lock) == 0) return 1;
        if (errno != EACCES && errno != EAGAIN) return -1;
        if (!activate) return 0;
        if (fcntl(instance_fd, F_GETLK, &lock) < 0) return -1;
        if (lock.l_type == F_UNLCK) continue;
        if (lock.l_pid <= 0) return -1;
#ifdef SHIP_WAYLAND_ACTIVATION
        const char *token = getenv("XDG_ACTIVATION_TOKEN");
        if (!token || strlen(token) >= ACTIVATION_TOKEN_CAPACITY) token = "";
        const size_t size = strlen(token) + 1;
        if (pwrite(instance_fd, token, size, 0) != (ssize_t)size) return -1;
#endif
        if (kill(lock.l_pid, SIGURG) == 0) return 0;
        if (errno != ESRCH) return -1;
    }
#endif
#else
    (void)activate;
    return 1; /* Android uses singleTask; Switch has one foreground app. */
#endif
}

void ship_poll_activation(SDL_Window *window)
{
#ifdef _WIN32
    if (!activation_event || WaitForSingleObject(activation_event, 0) != WAIT_OBJECT_0) return;
#elif !defined(__ANDROID__) && !defined(__SWITCH__)
    if (!activation_requested) return;
    activation_requested = 0;
#else
    return;
#endif
    if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) SDL_RestoreWindow(window);
#ifdef SHIP_WAYLAND_ACTIVATION
    if (activate_with_launcher_token(window)) return;
#endif
    if (!SDL_RaiseWindow(window))
        log_printf(stderr, LOG_WARNING, "could not focus the active window: %s\n", SDL_GetError());
}

int host_claim_instance(const Cli *cli)
{
    if (cli->isolated && !cli->data_dir && !cli->list_adapters) {
        if (!host_temp_directory(isolated_data, sizeof isolated_data)) {
            perror("isolated data directory");
            return 1;
        }
        if (!config_data_directory(isolated_data) || atexit(remove_isolated_data)) {
            remove_isolated_data();
            return 1;
        }
    }
    if (!cli->list_adapters) {
        const bool activate = !cli->import_image && !cli->headless;
        const int instance = claim_instance(activate);
        if (instance <= 0) {
            if (instance < 0)
                log_printf(stderr, LOG_DIFFERENCE, "could not acquire or activate the Ship3out instance\n");
            else if (!activate) {
                log_printf(stderr, LOG_DIFFERENCE, "Data directory already in use; command not run\n");
                return 1;
            }
            return instance < 0;
        }
    }
    return -1;
}
#endif

#if defined(SHIP_RELEASE) && defined(SHIP_PROCESSES)
void host_release_instance(void)
{
    /* Let the replacement claim the window before this process exits. */
    close(instance_fd);
}
#endif

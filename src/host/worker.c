#define _GNU_SOURCE
#include "comparison.h"
#include "thread.h"
#include "worker.h"
#include "wipe/log.h"
#include "wipe/machine_g.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef SHIP_PROCESSES
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
extern char **environ;
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#ifdef __FreeBSD__
#include <sys/sysctl.h>
#endif
#ifdef __ANDROID__
#include "../android/perf_hint.h"
#endif
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <pthread.h>
#endif

#ifdef _WIN32
#include <windows.h>
#endif
#ifdef __SWITCH__
#include <switch/kernel/svc.h>
#include <switch/types.h>
#endif

bool io_full(Machine *m, void *buf, size_t len, bool writing)
{
    if (m->thread) return link_pipe_transfer(m->thread->pipe, false, buf, len, writing);
#ifndef SHIP_PROCESSES
    return false; /* the browser and Windows run G only as a thread */
#else
    uint8_t *p = buf;
    while (len) {
        ssize_t n = writing ? send(m->fd, p, len, MSG_NOSIGNAL) : read(m->fd, p, len);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        p += n;
        len -= (size_t)n;
    }
    return true;
#endif
}

static bool thread_transfer(void *context, void *data, size_t bytes, bool writing)
{
    MachineThread *t = context;
    if (!link_pipe_transfer(t->pipe, true, data, bytes, writing)) return false;
    if (!writing && t->not_before_ns) {
        /* Wait outside the pipe lock. No simulation, audio or recording
         * state can advance until this request's actual clock boundary. */
        const uint64_t due = t->not_before_ns;
        t->not_before_ns = 0;
        uint64_t now;
        while ((now = SDL_GetTicksNS()) < due) SDL_DelayNS(due - now);
        if (t->ports) {
            /* This is the next LinkAsk, never a setup or ghost payload.
             * Keep keyboard buttons and rumble capabilities from the host. */
            LinkAsk *ask = data;
            SDL_UpdateJoysticks();
            for (unsigned p = 0; p < t->ports; ++p) {
                uint16_t brakes;
                const uint16_t buttons = host_player_buttons(&t->gamepads, p, true,
                    t->gamepads.cfg->analog_airbrakes[p], &ask->controllers.axes[p], &brakes);
                ask->pad |= (uint32_t)buttons << (16 * p);
                ask->controllers.airbrakes |= (uint32_t)brakes << (16 * p);
            }
            t->pad = ask->pad;
            t->controllers = ask->controllers;
        }
        if (t->profile_overlap) SDL_SetAtomicInt(&t->started, 1);
    }
    return true;
}

static int machine_thread(void *data)
{
    MachineThread *t = data;
#ifdef __SWITCH__
    /* libnx starts every thread on core 0, the window's: G takes core 1. */
    svcSetThreadCoreMask(CUR_THREAD_HANDLE, 1, 1u << 1);
#endif
    if (t->quiet) log_quiet();
#ifdef __ANDROID__
    ship_hint_join();
#endif
    const MachineLink link = { t, thread_transfer };
    t->status = machine_g_main(6, t->argv, &link);
#ifdef __ANDROID__
    ship_hint_leave();
#endif
    link_pipe_close(t->pipe); /* the window then reads what is left and stops */
    SDL_SetAtomicInt(&t->finished, 1);
#ifdef __EMSCRIPTEN__
    /* G's fibers unwound this thread's entry, so returning would not end it. */
    pthread_exit(NULL);
#endif
    return t->status;
}

/* G's host side; the game runs on a stack G allocates. */
static bool start_thread(Machine *m, char **argv, bool quiet)
{
    MachineThread *t = calloc(1, sizeof *t);
    if (!t || !(t->pipe = link_pipe_create())) {
        free(t);
        log_printf(stderr, LOG_DIFFERENCE, "[G] cannot create the link: %s\n", SDL_GetError());
        return false;
    }
    snprintf(t->exe, sizeof t->exe, "%s", argv[0]);
    snprintf(t->dither, sizeof t->dither, "%s", argv[2]);
    memcpy(t->argv, argv, sizeof t->argv);
    t->argv[0] = t->exe;
    t->argv[2] = t->dither;
    t->quiet = quiet;
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_THREAD_CREATE_ENTRY_FUNCTION_POINTER, (void *)machine_thread);
    SDL_SetStringProperty(props, SDL_PROP_THREAD_CREATE_NAME_STRING, m->name);
    SDL_SetPointerProperty(props, SDL_PROP_THREAD_CREATE_USERDATA_POINTER, t);
    SDL_SetNumberProperty(props, SDL_PROP_THREAD_CREATE_STACKSIZE_NUMBER, 8 << 20);
    t->handle = props ? SDL_CreateThreadWithProperties(props) : NULL;
    SDL_DestroyProperties(props);
    if (t->handle) {
        m->thread = t;
        return true;
    }
    log_printf(stderr, LOG_DIFFERENCE, "[G] cannot start the machine thread: %s\n", SDL_GetError());
    link_pipe_destroy(t->pipe);
    free(t);
    return false;
}

void stop_thread(Machine *m, bool failed)
{
    MachineThread *t = m->thread;
    link_pipe_close(t->pipe);
#ifdef __EMSCRIPTEN__
    /* G may be waiting on the page, which needs the browser's event loop. */
    while (!SDL_GetAtomicInt(&t->finished)) emscripten_sleep(1);
#endif
    SDL_WaitThread(t->handle, NULL);
    if (t->status != 0 || failed)
        fprintf(stderr, "[%c] machine thread exited with status %d; last received frame %u\n",
                tag_of(m), t->status, m->last.frame);
    link_pipe_destroy(t->pipe);
    free(t);
    m->thread = NULL;
}

#ifdef SHIP_PROCESSES
static bool set_cloexec(int fd)
{
    int flags = fcntl(fd, F_GETFD);
    return flags >= 0 && fcntl(fd, F_SETFD, flags | FD_CLOEXEC) == 0;
}

static bool spawn_machine(Machine *m, const char *exe, char **argv, bool quiet)
{
    int sv[2];
    int type = SOCK_STREAM;
#ifdef SOCK_CLOEXEC
    type |= SOCK_CLOEXEC;
#endif
    if (socketpair(AF_UNIX, type, 0, sv) != 0) {
        perror("socketpair");
        return false;
    }
    /* SOCK_CLOEXEC is missing on some platforms; set both ends by hand. */
    if (!set_cloexec(sv[0]) || !set_cloexec(sv[1])) {
        perror("fcntl");
        close(sv[0]);
        close(sv[1]);
        return false;
    }
    /* Kept off LINK_FD itself, where dup2 onto it would leave close-on-exec. */
    int child = fcntl(sv[1], F_DUPFD, 10);
    close(sv[1]);
    if (child < 0 || !set_cloexec(child)) {
        perror("fcntl");
        if (child >= 0) close(child);
        close(sv[0]);
        return false;
    }
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, child, LINK_FD);
    if (quiet) posix_spawn_file_actions_addopen(&fa, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    int err = posix_spawn(&m->pid, exe, &fa, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&fa);
    close(child);
    if (err) {
        log_printf(stderr, LOG_DIFFERENCE, "cannot start %s: %s\n", exe, strerror(err));
        if (err == ENOENT && m->kind == MACHINE_G)
            log_printf(stderr, LOG_DIFFERENCE, "Build the optional G worker with 'make machine-g'.\n");
        close(sv[0]);
        return false;
    }
    m->fd = sv[0];
    return true;
}

void stop_process(Machine *m, bool failed)
{
    close(m->fd);
    int child_status = 0;
    pid_t reaped;
    do reaped = waitpid(m->pid, &child_status, 0);
    while (reaped < 0 && errno == EINTR);
    if (reaped == m->pid) {
        if (WIFSIGNALED(child_status))
            fprintf(stderr, "[%c] child pid %ld died from signal %d (%s)%s; last received frame %u\n",
                    tag_of(m), (long)reaped, WTERMSIG(child_status),
                    strsignal(WTERMSIG(child_status)),
#ifdef WCOREDUMP
                    WCOREDUMP(child_status) ? ", core dumped" : "",
#else
                    "",
#endif
                    m->last.frame);
        else if (WIFEXITED(child_status) && (WEXITSTATUS(child_status) != 0 || failed))
            fprintf(stderr, "[%c] child pid %ld exited with status %d; last received frame %u\n",
                    tag_of(m), (long)reaped, WEXITSTATUS(child_status), m->last.frame);
    } else if (reaped < 0)
        fprintf(stderr, "[%c] cannot reap child pid %ld: %s\n", tag_of(m), (long)m->pid, strerror(errno));
}
#endif

bool start_machine(Machine *m, const char *exe, const Config *cfg, bool quiet, const char *comparison,
                          bool thread)
{
    char path[1024];
    int n = snprintf(path, sizeof path, "%s-%s", exe, m->kind == MACHINE_P ? "e" : m->name);
    if (n < 0 || (size_t)n >= sizeof path) return false;
    exe = path;
    char dither[8];
    snprintf(dither, sizeof dither, "%d", (int)cfg->video[TIMING_C].color);
    char *argv[] = {
        (char *)exe, (char *)cfg->assets, dither, (char *)m->name, (char *)comparison,
        m->kind == MACHINE_G ? (cfg->music ? "on" : "off") : NULL, NULL
    };
#ifndef SHIP_PROCESSES
    (void)thread; /* G runs only as a thread here */
    if (!start_thread(m, argv, quiet)) return false;
#else
    if (!(thread ? start_thread(m, argv, quiet) : spawn_machine(m, exe, argv, quiet))) return false;
#endif
    m->settle = -1;

    /* The kind byte alone first: an older machine sends nothing after it. */
    LinkHello hello;
    const bool game = m->kind == MACHINE_G;
    const bool got = io_full(m, &hello.kind, 1, false);
    if (got && hello.kind == (game ? LINK_GAME_HELLO_UNVERSIONED : LINK_EMULATOR_HELLO_UNVERSIONED)) {
        log_printf(stderr, LOG_DIFFERENCE, "[%c] %s predates link protocol %u: rebuild it with this window\n",
                   tag_of(m), exe, (unsigned)LINK_PROTOCOL);
        return false;
    }
    if (!got || hello.kind != (game ? LINK_GAME_HELLO : LINK_EMULATOR_HELLO) ||
        !io_full(m, &hello.reserved, sizeof hello - 1, false)) {
        log_printf(stderr, LOG_DIFFERENCE, "[%c] %s did not start\n", tag_of(m), game ? "game" : "emulator machine");
        return false;
    }
    if (hello.protocol != LINK_PROTOCOL) {
        log_printf(stderr, LOG_DIFFERENCE, "[%c] %s speaks link protocol %u, this window %u: rebuild both from one tree\n",
                   tag_of(m), exe, (unsigned)hello.protocol, (unsigned)LINK_PROTOCOL);
        return false;
    }
    return true;
}

bool machine_path(char *out, size_t len)
{
#ifndef SHIP_PROCESSES
    return (size_t)snprintf(out, len, "ship3out-machine") < len;
#else
#ifdef __APPLE__
    uint32_t size = (uint32_t)len;
    if (_NSGetExecutablePath(out, &size) != 0) return false;
    char resolved[PATH_MAX];
    if (!realpath(out, resolved)) return false;
    size_t resolved_len = strlen(resolved);
    if (resolved_len >= len) return false;
    memcpy(out, resolved, resolved_len + 1);
#elif defined(__FreeBSD__)
    int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PATHNAME, -1 };
    size_t size = len;
    if (sysctl(mib, 4, out, &size, NULL, 0) != 0 || size == 0 || size > len) return false;
    out[size - 1] = 0;
#else
    ssize_t n = readlink("/proc/self/exe", out, len - 1);
    if (n <= 0) return false;
    out[n] = 0;
#endif
    char *slash = strrchr(out, '/');
    if (!slash) return false;
    size_t room = len - (size_t)(slash + 1 - out);
    return (size_t)snprintf(slash + 1, room, "ship3out-machine") < room;
#endif
}

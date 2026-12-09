/* dev: the window's command FIFO and signals (wipe/dev.h). */
#define _GNU_SOURCE
#include "wipe/dev.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>

static FILE *reply;

bool dev_listen(const char *name)
{
    if (strcmp(name, "browser")) return false;
    reply = stdout;
    return true;
}

EM_JS(bool, dev_command, (char *line, size_t size), {
    const command = Module['devCommand']();
    if (command === undefined) return false;
    stringToUTF8(command, line, size);
    return true;
});

unsigned dev_signals(void) { return 0; }
#elif defined(_WIN32) || defined(__SWITCH__) || defined(__ANDROID__)
static FILE *reply;

bool dev_listen(const char *fifo)
{
    (void)fifo;
    fputs("dev: the command FIFO needs Linux or macOS\n", stderr);
    return false;
}

bool dev_command(char *line, size_t size)
{
    (void)line;
    (void)size;
    return false;
}

unsigned dev_signals(void) { return 0; }
#else
static int fifo_fd = -1;
static FILE *reply;
static char pending[1024];
static size_t pending_n;
static volatile sig_atomic_t usr1, usr2;

static void on_usr1(int sig) { (void)sig; usr1 = 1; }
static void on_usr2(int sig) { (void)sig; usr2 = 1; }

bool dev_listen(const char *fifo)
{
    if (mkfifo(fifo, 0600) && errno != EEXIST) return false;
    /* Read-write, so the FIFO never reads end-of-file between writers. */
    fifo_fd = open(fifo, O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (fifo_fd < 0) return false;
    char path[4096];
    if (snprintf(path, sizeof path, "%s.out", fifo) >= (int)sizeof path || !(reply = fopen(path, "we")))
        return false;
    struct sigaction sa = { 0 };
    sa.sa_flags = SA_RESTART;
    sa.sa_handler = on_usr1;
    sigaction(SIGUSR1, &sa, NULL);
    sa.sa_handler = on_usr2;
    sigaction(SIGUSR2, &sa, NULL);
    return true;
}

bool dev_command(char *line, size_t size)
{
    if (fifo_fd < 0) return false;
    for (;;) {
        char *nl = memchr(pending, '\n', pending_n);
        if (nl) {
            size_t n = (size_t)(nl - pending);
            size_t keep = n < size ? n : size - 1;
            memcpy(line, pending, keep);
            line[keep] = '\0';
            memmove(pending, nl + 1, pending_n - n - 1);
            pending_n -= n + 1;
            return true;
        }
        if (pending_n == sizeof pending) pending_n = 0; /* a line too long to be a command */
        ssize_t got = read(fifo_fd, pending + pending_n, sizeof pending - pending_n);
        if (got <= 0) return false;
        pending_n += (size_t)got;
    }
}

unsigned dev_signals(void)
{
    unsigned bits = (usr1 ? 1u : 0u) | (usr2 ? 2u : 0u);
    usr1 = usr2 = 0;
    return bits;
}
#endif

FILE *dev_reply(void)
{
    return reply;
}

void dev_say(const char *format, ...)
{
    va_list ap;
    va_start(ap, format);
    fputs("dev: ", stdout);
    vprintf(format, ap);
    fflush(stdout);
    va_end(ap);
    if (!reply || reply == stdout) return;
    va_start(ap, format);
    fputs("dev: ", reply);
    vfprintf(reply, format, ap);
    fflush(reply);
    va_end(ap);
}

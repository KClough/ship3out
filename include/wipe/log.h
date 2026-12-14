/* A machine runs one machine, E or G, as a process or a thread of the
 * window's process, and the two print the same lines; every line a machine
 * logs carries its initial, so a log the two wrote together can be read, and
 * filtered, by machine. */
#ifndef WIPE_LOG_H
#define WIPE_LOG_H

#include <stdio.h>

typedef enum { LOG_NEUTRAL, LOG_MATCH, LOG_DIFFERENCE, LOG_WARNING } LogTone;

/* Called once, before anything logs, with the machine's name; it names this
 * thread's lines. */
void log_name(const char *name);

/* This thread's stdout lines are dropped: a machine the window started quiet. */
void log_quiet(void);

/* Install line-aware machine stdout prefixes and terminal-only colors on both
 * output streams. Call before logging, after log_name in a machine process;
 * later calls in the same process change nothing. Redirected streams,
 * NO_COLOR and missing/dumb TERM never receive escapes. */
void log_install(void);

/* Select a tone for a multi-write report section; restore LOG_NEUTRAL after it.
 * Uninstalled streams (including report files) are left untouched. */
void log_tone(FILE *out, LogTone tone);

/* Warnings and differences go to stderr instead of stdout; explicit report
 * files keep all messages. Restore neutral output after each message. */
void log_printf(FILE *out, LogTone tone, const char *format, ...)
    __attribute__((format(printf, 3, 4)));

/* This thread's "[E] " or "[G] ", empty until log_name has run.  A log line
 * prints this first: fprintf(stderr, "%sno such file %s\n", log_mark, path); */
extern _Thread_local const char *log_mark;

#endif

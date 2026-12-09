#ifndef WIPE_PLATFORM_H
#define WIPE_PLATFORM_H
/* Machine processes (M and E as programs of their own, sockets, fork
 * snapshots) need desktop POSIX. Other hosts run M as a window thread,
 * without E. */
#if !defined(__EMSCRIPTEN__) && !defined(_WIN32) && !defined(__SWITCH__) && !defined(__ANDROID__)
#define SHIP_PROCESSES 1
#endif
#endif

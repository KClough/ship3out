#ifndef SHIP_HOST_WORKER_H
#define SHIP_HOST_WORKER_H

#include "machine.h"
#include "wipe/platform.h"

bool io_full(Machine *m, void *buf, size_t len, bool writing);
void stop_thread(Machine *m, bool failed);
#ifdef SHIP_PROCESSES
void stop_process(Machine *m, bool failed);
#endif
bool start_machine(Machine *m, const char *exe, const Config *cfg, bool quiet, const char *comparison, bool thread);
bool machine_path(char *out, size_t len);

#endif

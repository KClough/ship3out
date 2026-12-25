#ifndef SHIP_HOST_STORAGE_H
#define SHIP_HOST_STORAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>

#ifdef _WIN32
/* The C runtime's environment, which G's getenv reads. */
static inline int setenv(const char *name, const char *value, int overwrite)
{
    return !overwrite && getenv(name) ? 0 : _putenv_s(name, value);
}

static inline int unsetenv(const char *name)
{
    return _putenv_s(name, "");
}
#endif

bool host_temp_directory(char *dir, size_t size);
void host_select_mirror_cards(const char *first, const char *second, bool writes);

#endif

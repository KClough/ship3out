#ifndef WIPE_FILE_REPLACE_H
#define WIPE_FILE_REPLACE_H

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#ifdef _WIN32
/* Avoid windows.h here: BIOS code defines its own RECT and event API. */
__declspec(dllimport) int __stdcall MoveFileExA(const char *, const char *, unsigned long);
#endif

/* Both names are on the same filesystem: never unlink the old save first,
 * except on the Switch, where rename cannot replace a file. */
static inline bool ship_file_replace(const char *tmp, const char *path)
{
#ifdef _WIN32
    return MoveFileExA(tmp, path, 0x1u /* MOVEFILE_REPLACE_EXISTING */) != 0;
#elif defined(__SWITCH__)
    return (remove(path) == 0 || errno == ENOENT) && rename(tmp, path) == 0;
#else
    return rename(tmp, path) == 0;
#endif
}

#endif

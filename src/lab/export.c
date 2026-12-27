#define _GNU_SOURCE
#include "export.h"
#include "wipe/config.h"
#include <SDL3/SDL_filesystem.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#endif

static char latest[1090];
static uint32_t latest_words;

bool event_export(const Demo *tape, uint32_t word, const char *note)
{
    if (!demo_race_setup(tape) || !word || word > demo_words(tape)) return false;
    char root[1024], dir[1070], race[sizeof latest], marker[1090];
    config_local_directory(root, sizeof root, "events");
    if (strlen(root) == sizeof root - 1 || !SDL_CreateDirectory(root)) return false;
    snprintf(dir, sizeof dir, "%s/%lld-%u-XXXXXX", root, (long long)time(NULL), word);
#ifdef _WIN32
    if (!_mktemp(dir) || _mkdir(dir)) return false;
#else
    if (!mkdtemp(dir)) return false;
#endif
    snprintf(race, sizeof race, "%s/race.dmo", dir);
    snprintf(marker, sizeof marker, "%s/event.tsv", dir);
    if (demo_record_copy(tape, race)) {
        FILE *out = fopen(marker, "wb");
        if (out) {
            fprintf(out, "%u\t", word);
            for (; note && *note; ++note)
                fputc(strchr("\t\r\n", *note) ? ' ' : *note, out);
            fputc('\n', out);
            const bool ok = !ferror(out);
            if (!fclose(out) && ok) {
                strcpy(latest, race);
                latest_words = demo_words(tape);
                return true;
            }
            unlink(marker);
        }
        unlink(race);
    }
    rmdir(dir);
    return false;
}

bool event_extend(const Demo *tape)
{
    if (!*latest || !demo_race_setup(tape) || demo_words(tape) < latest_words ||
        !demo_record_copy(tape, latest)) return false;
    latest_words = demo_words(tape);
    return true;
}

uint32_t event_marker(const char *path)
{
    if (!path) return 0;
    const char *name = path;
    for (const char *p = path; *p; ++p)
        if (*p == '/' || *p == '\\') name = p + 1;
    char marker[1100];
    if (strcmp(name, "race.dmo") || (size_t)(name - path) > sizeof marker - sizeof "event.tsv") return 0;
    memcpy(marker, path, name - path);
    strcpy(marker + (name - path), "event.tsv");
    FILE *in = fopen(marker, "rb");
    if (!in) return 0;
    uint32_t word = 0;
    int c;
    while ((c = fgetc(in)) >= '0' && c <= '9') {
        unsigned digit = c - '0';
        if (word > (UINT32_MAX - digit) / 10) break;
        word = word * 10 + digit;
    }
    fclose(in);
    return c == '\t' ? word : 0;
}

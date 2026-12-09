/* Retail disc files for checks, searched where ship3out looks for them: the
 * assets directory ship3out.cfg names (ship3out's default when it names
 * none), then the local data directory, then ./assets. Link $(BUILD)/config.o
 * and $(SDL_LIBS). */
#ifndef SHIP_TEST_ASSETS_H
#define SHIP_TEST_ASSETS_H
#include "wipe/config.h"
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* The chosen published assets directory, if any. */
static char test_assets[sizeof ((Config *)0)->assets];

/* make runs checks with SHIP_TEST_CAPTURE set and treats 77 as skipped. */
static inline int test_assets_skip_status(void)
{
    return getenv("SHIP_TEST_CAPTURE") ? 77 : 0;
}

static inline bool test_asset_exists(const char *directory, const char *relative)
{
    char path[sizeof test_assets + 256];
    snprintf(path, sizeof path, "%s/%s", directory, relative);
    if (access(path, R_OK) == 0) return true;
    if (errno != ENOENT && errno != ENOTDIR) {
        perror(path);
        exit(EXIT_FAILURE);
    }
    return false;
}

/* Selects the first published import or explicitly configured flat tree
 * holding every required path. Keeps the first usable root for partial checks. */
static inline bool test_assets_locate(const char *const *required)
{
    Config config;
    config_defaults(&config);
    char default_assets[sizeof config.assets];
    snprintf(default_assets, sizeof default_assets, "%s", config.assets);
    config.assets[0] = '\0';
    if (!config_load(&config, config_load_path())) exit(EXIT_FAILURE);
    char local[sizeof config.assets];
    config_local_directory(local, sizeof local, "assets");
    const char *const candidates[] = {config.assets, default_assets, local, "assets"};
    test_assets[0] = '\0';
    for (unsigned c = 0; c < sizeof candidates / sizeof *candidates; ++c) {
        if (!*candidates[c]) continue;
        bool repeated = false;
        for (unsigned p = 0; p < c; ++p) repeated |= !strcmp(candidates[p], candidates[c]);
        if (repeated) continue;
        char resolved[sizeof test_assets];
        if (!config_resolve_assets(candidates[c], resolved, sizeof resolved)) {
            if (c != 0 || !test_asset_exists(candidates[c], "manifest.txt")) continue;
            snprintf(resolved, sizeof resolved, "%s", candidates[c]);
        }
        if (!*test_assets) snprintf(test_assets, sizeof test_assets, "%s", resolved);
        bool complete = true;
        for (const char *const *file = required; *file && complete; ++file)
            complete = test_asset_exists(resolved, *file);
        if (complete) {
            snprintf(test_assets, sizeof test_assets, "%s", resolved);
            return true;
        }
    }
    return false;
}

/* Warn about missing retail files or a missing import and skip the check. */
static inline void test_assets_require(const char *check, const char *const *required)
{
    if (test_assets_locate(required)) return;
    fflush(stdout);
    fprintf(stderr, "warning: skipped %s; import the retail disc (set assets in ship3out.cfg or import into ./assets)\n", check);
    if (*test_assets)
        for (const char *const *file = required; *file; ++file)
            if (!test_asset_exists(test_assets, *file)) fprintf(stderr, "warning:   %s/%s\n", test_assets, *file);
    exit(test_assets_skip_status());
}

/* `relative` inside test_assets. */
static inline void test_asset_path(char *out, size_t size, const char *relative)
{
    snprintf(out, size, "%s/%s", test_assets, relative);
}

/* Opens a file test_assets_require already found. */
static inline FILE *test_asset_open(const char *relative)
{
    char path[sizeof test_assets + 256];
    test_asset_path(path, sizeof path, relative);
    FILE *file = fopen(path, "rb");
    if (!file) {
        perror(path);
        exit(EXIT_FAILURE);
    }
    return file;
}
#endif

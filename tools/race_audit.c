/* Compare SHIP3OUT_RACE_AUDIT streams from independent E and native runs.
 * Preserve the live registry's policies and sample keys. These are machine
 * link records (native byte order), not a portable demo or a save state. */
#include "wipe/semantic.h"
#include <stdio.h>

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: race-audit E.samples G.samples\n");
        return 2;
    }
    FILE *input[2];
    for (int i = 0; i < 2; ++i) {
        input[i] = fopen(argv[1 + i], "rb");
        if (!input[i]) { perror(argv[1 + i]); return 2; }
    }
    const SemMachine kinds[] = {SEM_MACHINE_E, SEM_MACHINE_G};
    const char *const names[] = {"E", "G"};
    Semantic *s = semantic_new(SEM_PROFILE_E_G, kinds, names, "independent replay samples");
    if (!s) return 2;
    static uint8_t bytes[LINK_MAX_SEMANTIC];
    while (input[0] || input[1]) {
        for (int i = 0; i < 2; ++i) {
            FILE *file = input[i];
            if (!file) continue;
            uint32_t n;
            size_t got = fread(&n, 1, sizeof n, file);
            if (!got && feof(file)) {
                fclose(file);
                input[i] = NULL;
                continue;
            }
            if (got != sizeof n || !n || n > sizeof bytes || fread(bytes, 1, n, file) != n) {
                fprintf(stderr, "%s: invalid sample block\n", argv[1 + i]);
                return 2;
            }
            semantic_feed(s, i, bytes, n, stdout);
        }
    }
    semantic_finish(s, stdout);
    semantic_report(s, stdout, false);
    bool match = semantic_passed(s);
    semantic_free(s);
    return match ? 0 : 1;
}

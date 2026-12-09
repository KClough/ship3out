#include "wipe/log.h"

int main(int argc, char **argv)
{
    if (argc > 1 && argv[1][0]) log_name(argv[1]);
    log_install();
    log_install();
    fputs("neutral mentions differs ", stdout);
    fflush(stdout);
    fputs("continued\n\n", stdout);
    log_printf(stdout, LOG_DIFFERENCE, "mismatch\n");
    log_tone(stdout, LOG_MATCH);
    fputs("match ", stdout);
    fflush(stdout);
    fputs("continued\n", stdout);
    log_tone(stdout, LOG_NEUTRAL);
    log_printf(stdout, LOG_WARNING, "coverage\n");
    fputs("after\n", stdout);
    log_printf(stderr, LOG_DIFFERENCE, "stderr mismatch\n");
    fputs("stderr neutral\n", stderr);
    if (argc > 2) {
        FILE *report = fopen(argv[2], "w");
        if (!report) return 1;
        log_printf(report, LOG_DIFFERENCE, "file mismatch\n");
        if (fclose(report)) return 1;
    }
    fputs("partial", stdout);
    return 0;
}

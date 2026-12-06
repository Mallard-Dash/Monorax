/* stats.c: counters for `monorax --stats`.
 *
 * mx_new, mx_free, reserve and text growth count what the program does
 * with its collections and texts in mx_stats (a few additions, cheap
 * enough to stay on in every program). Nothing is written unless the
 * environment variable MONORAX_STATS_FILE names a file: then the counters
 * go into it when the program ends (return from main, or a runtime error),
 * one "name number" per line, for bin/monorax to show. */

#include "runtime.h"

MxStats mx_stats;

/* The file to write, taken from the environment at the start and removed
 * from it, so programs this one starts don't overwrite it. */
static char report_path[4096];

__attribute__((constructor))
static void stats_start(void) {
    const char *path = getenv("MONORAX_STATS_FILE");
    if (path != NULL && path[0] != '\0' && strlen(path) < sizeof report_path) {
        strcpy(report_path, path);
        unsetenv("MONORAX_STATS_FILE");
    }
}

__attribute__((destructor))
static void stats_write(void) {
    if (report_path[0] == '\0') {
        return;
    }
    FILE *report = fopen(report_path, "w");
    if (report == NULL) {
        return;
    }
    fprintf(report, "arrays %lld\n", mx_stats.made[MX_ARRAY]);
    fprintf(report, "trails %lld\n", mx_stats.made[MX_TRAIL]);
    fprintf(report, "atlases %lld\n", mx_stats.made[MX_ATLAS]);
    fprintf(report, "texts %lld\n", mx_stats.made[MX_TEXT]);
    fprintf(report, "shapes %lld\n", mx_stats.made[MX_SHAPE]);
    fprintf(report, "freed %lld\n", mx_stats.freed);
    fprintf(report, "peak_alive %lld\n", mx_stats.peak_alive);
    fprintf(report, "grown %lld\n", mx_stats.grown);
    fclose(report);
}

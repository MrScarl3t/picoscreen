/*
 * Purpose: Reports RSS, HWM, PSS, anon, private-dirty, and CPU tier totals.
 * Ownership: Reads /proc/self and getrusage only; owns no persistent state.
 * Threading: Called once from the single-threaded runtime at shutdown.
 * Lifetime: Fixed local buffers; no heap.
 * Related: app/ps_app.c, scripts/bench-tiers.sh, docs/BENCHMARKS.md.
 */
#include "app/ps_app_bench.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>

#include "core/ps_budget.h"

static uint64_t read_kib(const char *path, const char *key) {
    char text[4096];
    const char *line;
    size_t got;
    FILE *file = fopen(path, "r");
    if (file == NULL) {
        return 0;
    }
    got = fread(text, 1, sizeof(text) - 1, file);
    fclose(file);
    text[got] = '\0';
    line = text;
    while (line != NULL && *line != '\0') {
        size_t key_length = strlen(key);
        if (strncmp(line, key, key_length) == 0) {
            const char *value = strchr(line, ':');
            if (value != NULL) {
                return strtoull(value + 1, NULL, 10);
            }
        }
        line = strchr(line, '\n');
        if (line != NULL) {
            line++;
        }
    }
    return 0;
}

void ps_app_bench_report(int32_t seconds, int32_t width, int32_t height, uint64_t flushes,
                         int64_t elapsed_ms) {
    const ps_tier_budget *tier = ps_tier_current();
    struct rusage usage;
    uint64_t cpu_ms = 0;
    uint64_t rss = read_kib("/proc/self/status", "VmRSS:");
    uint64_t hwm = read_kib("/proc/self/status", "VmHWM:");
    uint64_t pss = read_kib("/proc/self/smaps_rollup", "Pss:");
    uint64_t dirty = read_kib("/proc/self/smaps_rollup", "Private_Dirty:");
    uint64_t anon = read_kib("/proc/self/smaps_rollup", "Anonymous:");
    if (getrusage(RUSAGE_SELF, &usage) == 0) {
        cpu_ms = (uint64_t)usage.ru_utime.tv_sec * 1000u +
                 (uint64_t)usage.ru_utime.tv_usec / 1000u +
                 (uint64_t)usage.ru_stime.tv_sec * 1000u + (uint64_t)usage.ru_stime.tv_usec / 1000u;
    }
    printf("bench tier=%s size=%dx%d seconds=%d frames=%" PRIu64 " rss_kib=%" PRIu64
           " hwm_kib=%" PRIu64 " pss_kib=%" PRIu64 " private_dirty_kib=%" PRIu64
           " anon_kib=%" PRIu64 " cpu_ms=%" PRIu64 " cpu_pct_x10=%" PRIu64 "\n",
           tier != NULL ? tier->name : "unknown", width, height, seconds, flushes, rss, hwm, pss,
           dirty, anon, cpu_ms, elapsed_ms > 0 ? cpu_ms * 1000u / (uint64_t)elapsed_ms : 0);
    fflush(stdout);
}

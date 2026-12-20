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

/* Keep unavailable procfs metrics distinct from measured zero in the bench record. */
static void read_kib(const char *path, const char *key, char value[32]) {
    char line[256];
    FILE *file = fopen(path, "r");
    size_t key_length = strlen(key);
    memcpy(value, "NA", sizeof("NA"));
    if (file == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), file) != NULL) {
        if (strncmp(line, key, key_length) == 0) {
            const char *digits = line + key_length;
            digits += strspn(digits, " \t");
            size_t n = strspn(digits, "0123456789");
            const char *unit = digits + n;
            unit += strspn(unit, " \t");
            if (n > 0 && n <= 20 && strncmp(unit, "kB", 2) == 0 &&
                unit[2 + strspn(unit + 2, " \t\r\n")] == '\0') {
                memcpy(value, digits, n);
                value[n] = '\0';
            }
            break;
        }
    }
    fclose(file);
}

void ps_app_bench_report(int32_t seconds, int32_t width, int32_t height, uint64_t flushes,
                         int64_t elapsed_ms) {
    const ps_tier_budget *tier = ps_tier_current();
    struct rusage usage;
    uint64_t cpu_ms = 0;
    char rss[32];
    read_kib("/proc/self/status", "VmRSS:", rss);
    char hwm[32];
    read_kib("/proc/self/status", "VmHWM:", hwm);
    char pss[32];
    read_kib("/proc/self/smaps_rollup", "Pss:", pss);
    char dirty[32];
    read_kib("/proc/self/smaps_rollup", "Private_Dirty:", dirty);
    char anon[32];
    read_kib("/proc/self/smaps_rollup", "Anonymous:", anon);
    if (getrusage(RUSAGE_SELF, &usage) == 0) {
        cpu_ms = (uint64_t)usage.ru_utime.tv_sec * 1000u +
                 (uint64_t)usage.ru_utime.tv_usec / 1000u +
                 (uint64_t)usage.ru_stime.tv_sec * 1000u + (uint64_t)usage.ru_stime.tv_usec / 1000u;
    }
    printf("bench tier=%s size=%dx%d seconds=%d frames=%" PRIu64 " rss_kib=%s"
           " hwm_kib=%s"
           " pss_kib=%s"
           " private_dirty_kib=%s budget_kib=%" PRIu32 " anon_kib=%s"
           " cpu_ms=%" PRIu64 " cpu_pct_x10=%" PRIu64 "\n",
           tier != NULL ? tier->name : "unknown", width, height, seconds, flushes, rss, hwm, pss,
           dirty, tier != NULL ? tier->target_rss_kib : 0u, anon, cpu_ms,
           elapsed_ms > 0 ? cpu_ms * 1000u / (uint64_t)elapsed_ms : 0);
    fflush(stdout);
}

/*
 * Purpose: Samples its own /proc memory and CPU counters for tier benchmarks.
 * Ownership: Reads /proc/self only; prints one machine-readable line.
 * Threading: Single-threaded, called once at shutdown.
 * Lifetime: No allocation; local fixed buffers.
 * Related: app/ps_app.c, scripts/bench-tiers.sh.
 */
#ifndef PS_APP_BENCH_H
#define PS_APP_BENCH_H

#include <stdint.h>

void ps_app_bench_report(int32_t seconds, int32_t width, int32_t height, uint64_t flushes,
                         int64_t elapsed_ms);

#endif /* PS_APP_BENCH_H */

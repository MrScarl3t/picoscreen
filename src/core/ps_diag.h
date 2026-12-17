/*
 * Purpose: Samples bounded runtime telemetry (RSS/PSS/anon/dirty, WS, FPS).
 * Ownership: Caller owns ps_diag; sampling mutates only that value.
 * Threading: Single runtime thread; reads /proc/self files synchronously.
 * Lifetime: No heap retained; output is fixed-size fields.
 * Related: core/ps_build_config.h, app/ps_app_loop.c, ui/screens/ps_system.c.
 */
#ifndef PS_DIAG_H
#define PS_DIAG_H

#include <stdbool.h>
#include <stdint.h>

typedef struct ps_diag_inputs {
    uint64_t flush_count;
    uint64_t elapsed_ms;
    uint32_t ws_reconnects;
    uint32_t ws_rtt_ms;
    uint32_t ws_messages;
} ps_diag_inputs;

typedef struct ps_diag {
    uint64_t rss_kib;
    uint64_t hwm_kib;
    uint64_t pss_kib;
    uint64_t anon_kib;
    uint64_t private_dirty_kib;
    uint64_t flush_count;
    uint64_t elapsed_ms;
    uint32_t ws_reconnects;
    uint32_t ws_rtt_ms;
    uint32_t ws_messages;
    uint32_t fps_x10;
    uint32_t cpu_pct_x10;
    uint32_t uptime_s;
    bool proc_ok;
} ps_diag;

void ps_diag_init(ps_diag *diag);
/* Reads /proc/self/status and smaps_rollup; false when both are unavailable. */
bool ps_diag_read_proc(ps_diag *diag);
/* Copies counters and derives FPS/uplink values without allocating. */
void ps_diag_sample(ps_diag *diag, const ps_diag_inputs *inputs);

#endif /* PS_DIAG_H */

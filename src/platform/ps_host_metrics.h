/*
 * Purpose: Asynchronous CPU, memory, storage and uptime measurements for Host Health.
 * Ownership: One process-wide worker owns pending data; caller owns copied samples.
 * Threading: Single app thread starts and polls; worker publishes with release/acquire.
 * Lifetime: Detached workers retain no caller pointers; static state lives until exit.
 * Related: ps_host_metrics.c, app/ps_app_loop_ui.c, ui/screens/ps_system_pages.c
 */
#ifndef PS_HOST_METRICS_H
#define PS_HOST_METRICS_H

#include <stdbool.h>
#include <stdint.h>

enum {
    PS_HOST_METRIC_CPU = 1u << 0,
    PS_HOST_METRIC_RAM = 1u << 1,
    PS_HOST_METRIC_STORAGE = 1u << 2,
    PS_HOST_METRIC_UPTIME = 1u << 3,
};

typedef struct ps_host_metrics {
    uint32_t valid;
    uint32_t cpu_pct;
    uint32_t ram_used_mib;
    uint32_t ram_total_mib;
    uint32_t storage_free_gib;
    uint32_t storage_total_gib;
    uint32_t uptime_s;
} ps_host_metrics;

/* Start one async read if idle; returns immediately, even when a read is pending. */
void ps_host_metrics_start(void);
/* Copies a completed sample without opening files or waiting on the worker. */
bool ps_host_metrics_poll(ps_host_metrics *out);

#endif

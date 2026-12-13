/*
 * Purpose: Implements /proc sampling and FPS derivation for the Dev panel.
 * Ownership: Mutates only the caller's ps_diag value.
 * Threading: Single runtime thread; /proc reads are short-lived FILE handles.
 * Lifetime: No heap retained; buffers are stack local.
 * Related: core/ps_diag.h, app/ps_app_tier.c.
 */
#include "core/ps_diag.h"

#include <stdio.h>
#include <string.h>

static bool read_key_kib(const char *path, const char *key, uint64_t *out) {
    FILE *file = fopen(path, "r");
    char line[160];
    bool found = false;
    if (file == NULL) {
        return false;
    }
    while (fgets(line, sizeof(line), file) != NULL) {
        size_t length = strlen(key);
        if (strncmp(line, key, length) == 0) {
            unsigned long long value = 0;
            if (sscanf(line + length, "%llu", &value) == 1) {
                *out = (uint64_t)value;
                found = true;
            }
            break;
        }
    }
    fclose(file);
    return found;
}

void ps_diag_init(ps_diag *diag) {
    if (diag != NULL) {
        memset(diag, 0, sizeof(*diag));
    }
}

bool ps_diag_read_proc(ps_diag *diag) {
    bool rss;
    if (diag == NULL) {
        return false;
    }
    rss = read_key_kib("/proc/self/status", "VmRSS:", &diag->rss_kib);
    (void)read_key_kib("/proc/self/status", "VmHWM:", &diag->hwm_kib);
    (void)read_key_kib("/proc/self/smaps_rollup", "Pss:", &diag->pss_kib);
    diag->proc_ok = rss || diag->pss_kib > 0;
    return diag->proc_ok;
}

void ps_diag_sample(ps_diag *diag, const ps_diag_inputs *inputs) {
    uint64_t seconds;
    if (diag == NULL || inputs == NULL) {
        return;
    }
    diag->flush_count = inputs->flush_count;
    diag->elapsed_ms = inputs->elapsed_ms;
    diag->ws_reconnects = inputs->ws_reconnects;
    diag->ws_rtt_ms = inputs->ws_rtt_ms;
    diag->ws_messages = inputs->ws_messages;
    diag->fps_x10 = 0;
    if (inputs->elapsed_ms > 0) {
        diag->fps_x10 = (uint32_t)((inputs->flush_count * 10000u) / inputs->elapsed_ms);
    }
    seconds = inputs->elapsed_ms / 1000u;
    diag->uptime_s = seconds > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)seconds;
    (void)ps_diag_read_proc(diag);
}

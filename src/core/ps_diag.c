/*
 * Purpose: Implements /proc sampling and FPS derivation for the Dev panel.
 * Ownership: Mutates only the caller's ps_diag value.
 * Threading: Single runtime thread; /proc reads are short-lived FILE handles.
 * Lifetime: No heap retained; buffers are stack local.
 * Related: core/ps_diag.h, app/ps_app_tier.c.
 */
#include "core/ps_diag.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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

static bool read_cpu_ms(uint64_t *out) {
    FILE *file;
    char line[512];
    char *cursor;
    char *close;
    int field;
    bool have_utime = false;
    bool have_stime = false;
    uint64_t utime = 0;
    uint64_t stime = 0;
    long hz;
    uint64_t ticks;
    if (out == NULL) {
        return false;
    }
    file = fopen("/proc/self/stat", "r");
    if (file == NULL) {
        return false;
    }
    if (fgets(line, sizeof(line), file) == NULL) {
        fclose(file);
        return false;
    }
    fclose(file);
    close = strrchr(line, ')');
    if (close == NULL || close[1] == '\0') {
        return false;
    }
    cursor = close + 1;
    /* Fields after comm start at field 3 (state); utime/stime are 14/15. */
    for (field = 3; field <= 15; field++) {
        char *end = NULL;
        while (*cursor == ' ' || *cursor == '\t') {
            cursor++;
        }
        if (*cursor == '\0' || *cursor == '\n') {
            break;
        }
        if (field == 14 || field == 15) {
            unsigned long long value;
            errno = 0;
            value = strtoull(cursor, &end, 10);
            if (end == cursor || errno != 0) {
                return false;
            }
            if (field == 14) {
                utime = (uint64_t)value;
                have_utime = true;
            } else {
                stime = (uint64_t)value;
                have_stime = true;
            }
            cursor = end;
        } else {
            while (*cursor != '\0' && *cursor != ' ' && *cursor != '\t' && *cursor != '\n') {
                cursor++;
            }
        }
    }
    if (!have_utime || !have_stime) {
        return false;
    }
    if (utime > UINT64_MAX - stime) {
        return false;
    }
    ticks = utime + stime;
    hz = sysconf(_SC_CLK_TCK);
    if (hz <= 0) {
        return false;
    }
    if (ticks > UINT64_MAX / 1000u) {
        return false;
    }
    *out = (ticks * 1000u) / (uint64_t)hz;
    return true;
}

static uint32_t cpu_pct_x10(uint64_t cpu_ms, uint64_t elapsed_ms) {
    uint64_t pct;
    if (elapsed_ms == 0 || cpu_ms == 0) {
        return 0;
    }
    if (cpu_ms >= elapsed_ms) {
        return 10000u;
    }
    if (cpu_ms > UINT64_MAX / 1000u) {
        return 10000u;
    }
    pct = (cpu_ms * 1000u) / elapsed_ms;
    return pct > 10000u ? 10000u : (uint32_t)pct;
}

void ps_diag_sample(ps_diag *diag, const ps_diag_inputs *inputs) {
    uint64_t seconds;
    uint64_t cpu_ms = 0;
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
    diag->cpu_pct_x10 = 0;
    if (read_cpu_ms(&cpu_ms)) {
        diag->cpu_pct_x10 = cpu_pct_x10(cpu_ms, inputs->elapsed_ms);
    }
    (void)ps_diag_read_proc(diag);
}

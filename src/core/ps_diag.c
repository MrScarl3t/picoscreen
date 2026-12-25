/*
 * Purpose: Implements /proc sampling and FPS derivation for the Dev panel.
 * Ownership: Mutates only the caller's ps_diag value.
 * Threading: Single runtime thread; /proc reads are short-lived FILE handles.
 * Lifetime: No heap retained; buffers are stack local.
 * Related: core/ps_diag.h, app/ps_app_tier.c.
 */
#include "core/ps_diag.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define PS_DIAG_LINE_MAX 128u

static void parse_kib_line(const char *line, size_t length, const char *const *keys,
                           size_t key_count, uint64_t *values, bool accumulate,
                           unsigned *found_mask) {
    size_t key_index;
    for (key_index = 0; key_index < key_count; key_index++) {
        const char *key = keys[key_index];
        size_t key_length = strlen(key);
        size_t cursor;
        uint64_t value = 0;
        bool have_digit = false;
        if (length < key_length || memcmp(line, key, key_length) != 0) {
            continue;
        }
        cursor = key_length;
        while (cursor < length && (line[cursor] == ' ' || line[cursor] == '\t')) {
            cursor++;
        }
        while (cursor < length && line[cursor] >= '0' && line[cursor] <= '9') {
            uint64_t digit = (uint64_t)(line[cursor] - '0');
            if (value > (UINT64_MAX - digit) / 10u) {
                value = UINT64_MAX;
            } else {
                value = value * 10u + digit;
            }
            have_digit = true;
            cursor++;
        }
        if (!have_digit) {
            return;
        }
        if (accumulate) {
            if (value > UINT64_MAX - values[key_index]) {
                values[key_index] = UINT64_MAX;
            } else {
                values[key_index] += value;
            }
        } else {
            values[key_index] = value;
        }
        *found_mask |= (1u << key_index);
        return;
    }
}

static unsigned scan_kib_file(const char *path, const char *const *keys, size_t key_count,
                              uint64_t *values, bool accumulate, bool *opened) {
    char chunk[256];
    char line[PS_DIAG_LINE_MAX];
    size_t line_length = 0;
    unsigned found = 0;
    int fd;
    if (opened != NULL) {
        *opened = false;
    }
    if (path == NULL || keys == NULL || values == NULL || key_count == 0 || key_count > 8) {
        return 0;
    }
    fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return 0;
    }
    if (opened != NULL) {
        *opened = true;
    }
    for (;;) {
        ssize_t received = read(fd, chunk, sizeof(chunk));
        ssize_t index;
        if (received < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (received == 0) {
            break;
        }
        for (index = 0; index < received; index++) {
            char character = chunk[index];
            if (character == '\n') {
                parse_kib_line(line, line_length, keys, key_count, values, accumulate, &found);
                line_length = 0;
            } else if (line_length < sizeof(line)) {
                line[line_length++] = character;
            }
        }
    }
    if (line_length > 0) {
        parse_kib_line(line, line_length, keys, key_count, values, accumulate, &found);
    }
    close(fd);
    return found;
}

void ps_diag_init(ps_diag *diag) {
    if (diag != NULL) {
        memset(diag, 0, sizeof(*diag));
    }
}

bool ps_diag_read_proc(ps_diag *diag) {
    static const char *const STATUS_KEYS[] = {"VmRSS:", "VmHWM:"};
    static const char *const ROLLUP_KEYS[] = {"Pss:", "Anonymous:", "Private_Dirty:"};
    static const char *const SMAPS_KEYS[] = {"Rss:", "Pss:", "Anonymous:", "Private_Dirty:"};
    uint64_t status_values[2] = {0, 0};
    uint64_t rollup_values[3] = {0, 0, 0};
    uint64_t smaps_values[4] = {0, 0, 0, 0};
    unsigned status_found;
    unsigned rollup_found;
    bool rollup_opened = false;
    bool have_rss;
    bool have_pss = false;
    if (diag == NULL) {
        return false;
    }
    diag->rss_kib = 0;
    diag->hwm_kib = 0;
    diag->pss_kib = 0;
    diag->anon_kib = 0;
    diag->private_dirty_kib = 0;
    diag->proc_ok = false;
    /* status supplies RSS/HWM; smaps_rollup supplies PSS/anon/private dirty. */
    status_found = scan_kib_file("/proc/self/status", STATUS_KEYS, 2, status_values, false, NULL);
    have_rss = (status_found & 1u) != 0;
    if (have_rss) {
        diag->rss_kib = status_values[0];
    }
    if ((status_found & 2u) != 0) {
        diag->hwm_kib = status_values[1];
    }
    rollup_found = scan_kib_file("/proc/self/smaps_rollup", ROLLUP_KEYS, 3, rollup_values, false,
                                 &rollup_opened);
    if (rollup_opened) {
        if ((rollup_found & 1u) != 0) {
            diag->pss_kib = rollup_values[0];
            have_pss = true;
        }
        if ((rollup_found & 2u) != 0) {
            diag->anon_kib = rollup_values[1];
        }
        if ((rollup_found & 4u) != 0) {
            diag->private_dirty_kib = rollup_values[2];
        }
    } else {
        unsigned smaps_found =
            scan_kib_file("/proc/self/smaps", SMAPS_KEYS, 4, smaps_values, true, NULL);
        if ((smaps_found & 1u) != 0 && !have_rss) {
            diag->rss_kib = smaps_values[0];
            have_rss = true;
        }
        if ((smaps_found & 2u) != 0) {
            diag->pss_kib = smaps_values[1];
            have_pss = true;
        }
        if ((smaps_found & 4u) != 0) {
            diag->anon_kib = smaps_values[2];
        }
        if ((smaps_found & 8u) != 0) {
            diag->private_dirty_kib = smaps_values[3];
        }
    }
    diag->proc_ok = have_rss || have_pss;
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

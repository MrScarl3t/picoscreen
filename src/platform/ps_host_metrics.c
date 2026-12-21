/*
 * Purpose: Collects read-only local host telemetry off the app/UI thread.
 * Ownership: Owns one worker, pending sample and CPU counters in static storage.
 * Threading: Single app owner; detached worker publishes via atomic completion.
 * Lifetime: Workers retain only static data, with no callbacks or borrowed pointers.
 * Related: ps_host_metrics.h, app/ps_app_loop_ui.c
 */
#include "platform/ps_host_metrics.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/statvfs.h>

static bool s_active;
static atomic_bool s_done;
static ps_host_metrics s_sample;
static unsigned long long s_last_busy, s_last_total;

static void collect_cpu(ps_host_metrics *out) {
    FILE *file = fopen("/proc/stat", "re");
    if (!file)
        return;
    unsigned long long user, nice, sys, idle, wait, irq, softirq, steal;
    if (fscanf(file, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &user, &nice, &sys, &idle,
               &wait, &irq, &softirq, &steal) == 8) {
        unsigned long long busy = user + nice + sys + irq + softirq + steal;
        unsigned long long total = busy + idle + wait;
        if (s_last_total && total > s_last_total && busy >= s_last_busy &&
            busy - s_last_busy <= total - s_last_total) {
            out->cpu_pct = (uint32_t)((busy - s_last_busy) * 100 / (total - s_last_total));
            out->valid |= PS_HOST_METRIC_CPU;
        }
        s_last_busy = busy;
        s_last_total = total;
    }
    fclose(file);
}

static void collect_ram(ps_host_metrics *out) {
    FILE *file = fopen("/proc/meminfo", "re");
    if (!file)
        return;
    char line[128];
    unsigned total = 0, available = 0;
    bool available_valid = false;
    while (fgets(line, sizeof(line), file)) {
        if (sscanf(line, "MemTotal: %u", &total) == 1)
            continue;
        if (sscanf(line, "MemAvailable: %u", &available) == 1) {
            available_valid = true;
            break;
        }
    }
    if (available_valid && total && total >= available) {
        out->ram_total_mib = total / 1024;
        out->ram_used_mib = (total - available) / 1024;
        out->valid |= PS_HOST_METRIC_RAM;
    }
    fclose(file);
}

static void collect_storage(ps_host_metrics *out) {
    struct statvfs fs;
    if (statvfs("/", &fs) == 0) {
        out->storage_free_gib = (uint32_t)((uint64_t)fs.f_bavail * fs.f_frsize / 1073741824u);
        out->storage_total_gib = (uint32_t)((uint64_t)fs.f_blocks * fs.f_frsize / 1073741824u);
        out->valid |= PS_HOST_METRIC_STORAGE;
    }
}

static void collect_uptime(ps_host_metrics *out) {
    FILE *file = fopen("/proc/uptime", "re");
    if (!file)
        return;
    unsigned uptime;
    if (fscanf(file, "%u", &uptime) == 1) {
        out->uptime_s = uptime;
        out->valid |= PS_HOST_METRIC_UPTIME;
    }
    fclose(file);
}

static void *collect(void *unused) {
    (void)unused;
    memset(&s_sample, 0, sizeof(s_sample));
    collect_cpu(&s_sample);
    collect_ram(&s_sample);
    collect_storage(&s_sample);
    collect_uptime(&s_sample);
    atomic_store_explicit(&s_done, true, memory_order_release);
    return NULL;
}

void ps_host_metrics_start(void) {
    if (s_active)
        return;
    pthread_attr_t attr;
    if (pthread_attr_init(&attr) != 0)
        return;
    int error = pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (!error)
        error = pthread_attr_setstacksize(&attr, 128u * 1024u);
    atomic_store_explicit(&s_done, false, memory_order_relaxed);
    pthread_t thread;
    if (!error)
        error = pthread_create(&thread, &attr, collect, NULL);
    pthread_attr_destroy(&attr);
    s_active = error == 0;
}

bool ps_host_metrics_poll(ps_host_metrics *out) {
    if (!out || !s_active || !atomic_load_explicit(&s_done, memory_order_acquire))
        return false;
    *out = s_sample;
    s_active = false;
    return true;
}

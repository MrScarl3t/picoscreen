/*
 * Purpose: Runs a single bounded Wi-Fi job away from the polling UI thread.
 * Ownership: Main thread owns the job slot and joins its worker; result copied on poll.
 * Threading: Worker only calls platform functions; completion publishes with release/acquire.
 * Lifetime: No retained caller pointers; credentials erased when operation completes.
 * Related: platform/ps_net_wifi.h, ui/screens/ps_system_network.c.
 */
#include "platform/ps_net_wifi.h"

#include <pthread.h>
#include <stdatomic.h>
#include <string.h>

#define PS_WIFI_WORKER_STACK (128u * 1024u)

static pthread_t s_thread;
static bool s_active;
static atomic_bool s_done;
static ps_wifi_job_result s_result;
static char s_ssid[65], s_passphrase[65];

static void clear_secret(void) {
    volatile char *bytes = s_passphrase;
    for (size_t i = 0; i < sizeof(s_passphrase); i++)
        bytes[i] = 0;
}

static void *run_job(void *unused) {
    (void)unused;
    switch (s_result.kind) {
    case PS_WIFI_JOB_REFRESH:
        s_result.ok = true;
        break;
    case PS_WIFI_JOB_SCAN:
        s_result.ap_count = ps_wifi_scan(s_result.aps, PS_WIFI_JOB_AP_MAX);
        s_result.ok = s_result.ap_count >= 0;
        break;
    case PS_WIFI_JOB_CONNECT:
        s_result.ok =
            ps_wifi_connect(s_ssid, s_passphrase, s_result.notice, sizeof(s_result.notice));
        break;
    case PS_WIFI_JOB_DISCONNECT:
        s_result.ok = ps_wifi_disconnect(s_result.notice, sizeof(s_result.notice));
        break;
    }
    clear_secret();
    ps_wifi_status_refresh();
    atomic_store_explicit(&s_done, true, memory_order_release);
    return NULL;
}

bool ps_wifi_job_start(ps_wifi_job_kind kind, const char *ssid, const char *passphrase) {
    if (s_active || kind < PS_WIFI_JOB_REFRESH || kind > PS_WIFI_JOB_DISCONNECT)
        return false;
    if (kind == PS_WIFI_JOB_CONNECT &&
        (ssid == NULL || !ssid[0] || strlen(ssid) >= sizeof(s_ssid) ||
         (passphrase && strlen(passphrase) >= sizeof(s_passphrase))))
        return false;
    memset(&s_result, 0, sizeof(s_result));
    s_result.kind = kind;
    s_ssid[0] = 0;
    clear_secret();
    if (kind == PS_WIFI_JOB_CONNECT) {
        memcpy(s_ssid, ssid, strlen(ssid) + 1);
        if (passphrase)
            memcpy(s_passphrase, passphrase, strlen(passphrase) + 1);
    }
    atomic_store_explicit(&s_done, false, memory_order_relaxed);
    pthread_attr_t attr;
    if (pthread_attr_init(&attr) != 0) {
        clear_secret();
        return false;
    }
    int error = pthread_attr_setstacksize(&attr, PS_WIFI_WORKER_STACK);
    if (error == 0)
        error = pthread_create(&s_thread, &attr, run_job, NULL);
    pthread_attr_destroy(&attr);
    s_active = error == 0;
    if (!s_active)
        clear_secret();
    return s_active;
}

bool ps_wifi_job_poll(ps_wifi_job_result *out) {
    if (out == NULL || !s_active || !atomic_load_explicit(&s_done, memory_order_acquire))
        return false;
    pthread_join(s_thread, NULL);
    s_active = false;
    *out = s_result;
    return true;
}

bool ps_wifi_job_busy(void) {
    return s_active;
}

void ps_wifi_job_close(void) {
    if (s_active) {
        pthread_join(s_thread, NULL);
        s_active = false;
    }
    clear_secret();
    memset(&s_result, 0, sizeof(s_result));
}

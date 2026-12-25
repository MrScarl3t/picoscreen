#include "test_net_wifi_internal.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "platform/ps_net_wifi.h"
#include "platform/ps_net_wifi_int.h"
#include "ps_test_util.h"

static const char *s_mock_wpa;

int __real_access(const char *path, int mode);

int __wrap_access(const char *path, int mode) {
    const char *name = strrchr(path, '/');
    if (name && strcmp(name, "/wpa_cli") == 0 && (!s_mock_wpa || strcmp(path, s_mock_wpa) != 0)) {
        errno = ENOENT;
        return -1;
    }
    return __real_access(path, mode);
}

static void save_env(const char *name, char *saved, size_t cap, bool *had) {
    const char *value = getenv(name);
    *had = value != NULL;
    if (value != NULL) {
        snprintf(saved, cap, "%s", value);
    }
}

static void restore_env(const char *name, const char *saved, bool had) {
    if (had) {
        (void)setenv(name, saved, 1);
    } else {
        (void)unsetenv(name);
    }
}

void test_connect_and_unavailable_cache(void) {
    char saved_path[4096];
    char saved_iface[256];
    bool had_path;
    bool had_iface;
    char notice[120];
    char pass64z[65];
    char pass64hex[65];
    char pass63[64];
    char pass65[66];
    ps_wifi_state first;
    ps_wifi_state second;
    save_env("PATH", saved_path, sizeof(saved_path), &had_path);
    save_env("PS_NET_IFACE", saved_iface, sizeof(saved_iface), &had_iface);
    PS_CHECK(setenv("PATH", "/nonexistent-picoscreen-wifi-test", 1) == 0);
    PS_CHECK(setenv("PS_NET_IFACE", "psnone0", 1) == 0);
    memset(&first, 0, sizeof(first));
    ps_wifi_status_read(&first);
    PS_CHECK(first.status == PS_WIFI_UNAVAILABLE);
    PS_CHECK(strstr(first.notice, "Status not refreshed") != NULL);
    PS_CHECK(strcmp(first.iface, "psnone0") == 0);
    ps_wifi_status_read(&second);
    PS_CHECK(memcmp(&first, &second, sizeof(first)) == 0);
    ps_wifi_status_read(&second);
    PS_CHECK(memcmp(&first, &second, sizeof(first)) == 0);
    notice[0] = '\0';
    PS_CHECK(!ps_wifi_connect("", "", notice, sizeof(notice)));
    PS_CHECK(strstr(notice, "Invalid network name") != NULL);
    {
        char ssid32[33];
        char ssid33[34];
        memset(ssid32, 's', 32);
        ssid32[32] = '\0';
        memset(ssid33, 's', 33);
        ssid33[33] = '\0';
        notice[0] = '\0';
        PS_CHECK(!ps_wifi_connect(ssid33, "", notice, sizeof(notice)));
        PS_CHECK(strstr(notice, "Invalid network name") != NULL);
        notice[0] = '\0';
        PS_CHECK(!ps_wifi_connect(ssid32, "", notice, sizeof(notice)));
        PS_CHECK(notice[0] != '\0' && strstr(notice, "Invalid network name") == NULL);
    }
    PS_CHECK(!ps_wifi_connect("Lab WiFi", "1234567", notice, sizeof(notice)));
    PS_CHECK(strstr(notice, "Passphrase") != NULL);
    PS_CHECK(!ps_wifi_connect("Lab WiFi", "12345678", NULL, 0));
    memset(pass64z, 'z', 64);
    pass64z[64] = '\0';
    PS_CHECK(!ps_wifi_connect("Lab WiFi", pass64z, notice, sizeof(notice)));
    PS_CHECK(strstr(notice, "Passphrase") != NULL);
    memset(pass65, 'a', 65);
    pass65[65] = '\0';
    PS_CHECK(!ps_wifi_connect("Lab WiFi", pass65, notice, sizeof(notice)));
    PS_CHECK(strstr(notice, "Passphrase") != NULL);
    memset(pass64hex, 'a', 64);
    pass64hex[64] = '\0';
    memset(pass63, 'b', 63);
    pass63[63] = '\0';
    notice[0] = '\0';
    PS_CHECK(!ps_wifi_connect("Lab WiFi", "12345678", notice, sizeof(notice)));
    PS_CHECK(notice[0] != '\0' && strstr(notice, "Passphrase") == NULL);
    notice[0] = '\0';
    PS_CHECK(!ps_wifi_connect("Lab WiFi", pass64hex, notice, sizeof(notice)));
    PS_CHECK(notice[0] != '\0' && strstr(notice, "Passphrase") == NULL);
    notice[0] = '\0';
    PS_CHECK(!ps_wifi_connect("Lab WiFi", pass63, notice, sizeof(notice)));
    PS_CHECK(notice[0] != '\0' && strstr(notice, "Passphrase") == NULL);
    notice[0] = '\0';
    PS_CHECK(!ps_wifi_connect("Lab WiFi", "", notice, sizeof(notice)));
    PS_CHECK(strstr(notice, "wpa_cli not found") != NULL);
    notice[0] = '\0';
    PS_CHECK(!ps_wifi_disconnect(notice, sizeof(notice)));
    PS_CHECK(strstr(notice, "wpa_cli not found") != NULL);
    ps_wifi_status_refresh();
    ps_wifi_status_read(&first);
    PS_CHECK(first.status == PS_WIFI_UNAVAILABLE);
    PS_CHECK(first.notice[0] != '\0');
    ps_wifi_status_read(&second);
    PS_CHECK(memcmp(&first, &second, sizeof(first)) == 0);
    ps_wifi_job_result job;
    PS_CHECK(ps_wifi_job_start(PS_WIFI_JOB_CONNECT, "Lab WiFi", "short"));
    PS_CHECK(ps_wifi_job_busy());
    PS_CHECK(!ps_wifi_job_start(PS_WIFI_JOB_REFRESH, NULL, NULL));
    int64_t deadline = ps_wifi_now_ms() + 5000;
    bool complete = false;
    while (ps_wifi_now_ms() < deadline && !(complete = ps_wifi_job_poll(&job)))
        ps_wifi_sleep_ms(10);
    PS_CHECK(complete);
    if (complete) {
        PS_CHECK(job.kind == PS_WIFI_JOB_CONNECT);
        PS_CHECK(!job.ok && strstr(job.notice, "Passphrase") != NULL);
        PS_CHECK(!ps_wifi_job_busy());
    }
    ps_wifi_job_close();
    PS_CHECK(ps_wifi_job_start(PS_WIFI_JOB_REFRESH, NULL, NULL));
    ps_wifi_job_close();
    PS_CHECK(!ps_wifi_job_busy());
    {
        char iface_test[8];
        iface_test[0] = 'X';
        ps_wifi_iface(NULL, 8);
        ps_wifi_iface(iface_test, 0);
        PS_CHECK(iface_test[0] == 'X');
        PS_CHECK(setenv("PS_NET_IFACE", "", 1) == 0);
        ps_wifi_iface(iface_test, 1);
        PS_CHECK(iface_test[0] == '\0');
        ps_wifi_iface(iface_test, 6);
        PS_CHECK(strcmp(iface_test, "wlan0") == 0);
        PS_CHECK(setenv("PS_NET_IFACE", "psnone0", 1) == 0);
    }
    restore_env("PS_NET_IFACE", saved_iface, had_iface);
    restore_env("PATH", saved_path, had_path);
}

void test_command_environment(void) {
    char *argv[] = {"env", NULL};
    char output[256];
    PS_CHECK(setenv("PICOSCREEN_TEST_WIFI_ENV", "unused", 1) == 0);
    PS_CHECK(ps_wifi_run_cmd("/usr/bin/env", argv, output, sizeof(output), 1500) == 0);
    PS_CHECK(strcmp(output, "PATH=/usr/bin:/bin:/usr/sbin:/sbin\nLC_ALL=C\n") == 0);
    PS_CHECK(unsetenv("PICOSCREEN_TEST_WIFI_ENV") == 0);
}

void test_connect_psk_arguments(void) {
    static const char raw[] = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
    char directory[] = "/tmp/picoscreen-wpa-test-XXXXXX";
    if (!mkdtemp(directory)) {
        PS_CHECK(false);
        return;
    }
    char mock[sizeof(directory) + sizeof("/wpa_cli")];
    snprintf(mock, sizeof(mock), "%s/wpa_cli", directory);
    int fd = open(mock, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0700);
    PS_CHECK(fd >= 0);
    if (fd < 0) {
        PS_CHECK(rmdir(directory) == 0);
        return;
    }
    int written = dprintf(fd,
                          "#!/bin/sh\n"
                          "case \"$3\" in\n"
                          "status) printf 'wpa_state=COMPLETED\\nid=7\\n';;\n"
                          "add_network) printf '7\\n';;\n"
                          "set_network)\n"
                          "  if [ \"$5\" = psk ] && [ \"$6\" != '%s' ] && "
                          "[ \"$6\" != '\"example-password\"' ]; then exit 1; fi\n"
                          "  printf 'OK\\n';;\n"
                          "*) printf 'OK\\n';;\n"
                          "esac\n",
                          raw);
    PS_CHECK(written > 0);
    PS_CHECK(close(fd) == 0);
    char saved_path[4096];
    bool had_path;
    save_env("PATH", saved_path, sizeof(saved_path), &had_path);
    PS_CHECK(setenv("PATH", directory, 1) == 0);
    s_mock_wpa = mock;
    char notice[120];
    PS_CHECK(ps_wifi_connect("Mock WiFi", raw, notice, sizeof(notice)));
    PS_CHECK(ps_wifi_connect("Mock WiFi", "example-password", notice, sizeof(notice)));
    {
        int scan_fd = open(mock, O_WRONLY | O_TRUNC);
        PS_CHECK(scan_fd >= 0);
        if (scan_fd >= 0) {
            const char *script =
                "#!/bin/sh\n"
                "case \"$3\" in\n"
                "status) printf 'wpa_state=COMPLETED\\nid=7\\nssid=Not running\\n';;\n"
                "scan) printf 'OK\\n';;\n"
                "scan_results) printf 'bssid / frequency / signal level / "
                "flags / ssid\\nAA:00\\t2412\\t-50\\t[WPA2-PSK][ESS]\\tFAIL club\\n"
                "AB:00\\t2437\\t-60\\t[WPA2-PSK][ESS]\\tFailed to connect\\n';;\n"
                "*) printf 'OK\\n';;\n"
                "esac\n";
            int written = dprintf(scan_fd, "%s", script);
            PS_CHECK(written > 0);
            PS_CHECK(close(scan_fd) == 0);
            ps_wifi_ap aps[4];
            int count = ps_wifi_scan(aps, 4);
            PS_CHECK(count == 2);
            if (count == 2) {
                bool fail_club = false;
                bool failed_connect = false;
                for (int i = 0; i < count; i++) {
                    if (strcmp(aps[i].ssid, "FAIL club") == 0)
                        fail_club = true;
                    if (strcmp(aps[i].ssid, "Failed to connect") == 0)
                        failed_connect = true;
                }
                PS_CHECK(fail_club && failed_connect);
            }
        }
    }
    s_mock_wpa = NULL;
    restore_env("PATH", saved_path, had_path);
    PS_CHECK(unlink(mock) == 0);
    PS_CHECK(rmdir(directory) == 0);
}

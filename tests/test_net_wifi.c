#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "platform/ps_net_wifi.h"
#include "platform/ps_net_wifi_int.h"
#include "ps_test_util.h"

#define FIXTURE_CAP 2048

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

static bool fixture_text(const char *name, char *buffer, size_t cap) {
    size_t length = 0;
    return ps_fixture_read(name, buffer, cap, &length);
}

static void test_status_and_routes(void) {
    char text[FIXTURE_CAP];
    char out[48];
    ps_wifi_state st;
    bool got = false;
    PS_CHECK(fixture_text("wifi_status_completed.txt", text, sizeof(text)));
    memset(&st, 0, sizeof(st));
    ps_wifi_parse_status_text(text, &st, &got);
    PS_CHECK(got);
    PS_CHECK(st.connected);
    PS_CHECK(strcmp(st.ssid, "Cafe Lab") == 0);
    PS_CHECK(strcmp(st.ip, "10.0.0.42") == 0);
    PS_CHECK(fixture_text("wifi_status_disconnected.txt", text, sizeof(text)));
    memset(&st, 0, sizeof(st));
    got = false;
    ps_wifi_parse_status_text(text, &st, &got);
    PS_CHECK(got);
    PS_CHECK(!st.connected);
    memset(&st, 0, sizeof(st));
    got = false;
    ps_wifi_parse_status_text("ssid=Only\n", &st, &got);
    PS_CHECK(!got);
    PS_CHECK(strcmp(st.ssid, "Only") == 0);
    PS_CHECK(fixture_text("wifi_ip_addr.txt", text, sizeof(text)));
    out[0] = '\0';
    ps_wifi_parse_ipv4_inet(text, out, sizeof(out));
    PS_CHECK(strcmp(out, "10.0.0.42") == 0);
    PS_CHECK(fixture_text("wifi_ip_route.txt", text, sizeof(text)));
    out[0] = '\0';
    ps_wifi_parse_gateway(text, "wlan0", out, sizeof(out));
    PS_CHECK(strcmp(out, "10.0.0.1") == 0);
    out[0] = '\0';
    ps_wifi_parse_gateway(text, "eth0", out, sizeof(out));
    PS_CHECK(strcmp(out, "10.0.0.254") == 0);
    out[0] = '\0';
    ps_wifi_parse_gateway(text, "wwan0", out, sizeof(out));
    PS_CHECK(strcmp(out, "10.0.0.254") == 0);
    ps_wifi_parse_gateway("default via 10.1.0.1 dev wlan00\n"
                          "default via 10.0.0.1 dev wlan0 metric 200\n",
                          "wlan0", out, sizeof(out));
    PS_CHECK(strcmp(out, "10.0.0.1") == 0);
    PS_CHECK(fixture_text("wifi_proc_route.txt", text, sizeof(text)));
    out[0] = '\0';
    ps_wifi_parse_proc_gateway(text, "wlan0", out, sizeof(out));
    PS_CHECK(strcmp(out, "10.0.0.1") == 0);
    out[0] = '\0';
    ps_wifi_parse_proc_gateway(text, "eth0", out, sizeof(out));
    PS_CHECK(strcmp(out, "10.0.0.254") == 0);
    out[0] = '\0';
    ps_wifi_parse_proc_gateway(text, "missing0", out, sizeof(out));
    PS_CHECK(strcmp(out, "10.0.0.254") == 0);
    out[0] = '\0';
    ps_wifi_parse_proc_gateway("wlan0\t00000000\t0100000A\t0000\t0\t0\t0\t00000000\t0\t0\t0\n",
                               "wlan0", out, sizeof(out));
    PS_CHECK(out[0] == '\0');
}

static void test_scan_results(void) {
    char text[FIXTURE_CAP];
    ps_wifi_ap aps[8];
    int count;
    PS_CHECK(fixture_text("wifi_scan_results.txt", text, sizeof(text)));
    memset(aps, 0, sizeof(aps));
    count = ps_wifi_parse_scan_results(text, aps, 8, "Lab WiFi");
    PS_CHECK(count == 4);
    PS_CHECK(strcmp(aps[0].ssid, "Lab WiFi") == 0);
    PS_CHECK(aps[0].signal_dbm == -40 && aps[0].signal_pct == 60);
    PS_CHECK(strcmp(aps[0].security, "WPA2/WPA3") == 0);
    PS_CHECK(aps[0].connected);
    PS_CHECK(strcmp(aps[1].ssid, "Guest") == 0);
    PS_CHECK(aps[1].signal_dbm == -55 && aps[1].signal_pct == 45);
    PS_CHECK(strcmp(aps[1].security, "WPA3") == 0);
    PS_CHECK(!aps[1].connected);
    PS_CHECK(strcmp(aps[2].ssid, "Studio") == 0);
    PS_CHECK(aps[2].signal_dbm == -65 && aps[2].signal_pct == 35);
    PS_CHECK(strcmp(aps[2].security, "WPA2") == 0);
    PS_CHECK(strcmp(aps[3].ssid, "Garage") == 0);
    PS_CHECK(aps[3].signal_pct == 20);
    PS_CHECK(strcmp(aps[3].security, "WPA") == 0);
    for (int i = 1; i < count; i++) {
        PS_CHECK(aps[i - 1].signal_pct >= aps[i].signal_pct);
    }
    memset(aps, 0, sizeof(aps));
    aps[2].signal_pct = 123;
    count = ps_wifi_parse_scan_results(text, aps, 2, "Lab WiFi");
    PS_CHECK(count == 2);
    PS_CHECK(strcmp(aps[0].ssid, "Lab WiFi") == 0);
    PS_CHECK(strcmp(aps[1].ssid, "Guest") == 0);
    PS_CHECK(aps[2].signal_pct == 123);
    PS_CHECK(ps_wifi_parse_scan_results(text, aps, 0, NULL) == 0);
    PS_CHECK(ps_wifi_parse_scan_results(NULL, aps, sizeof(aps) / sizeof(aps[0]), NULL) == 0);
    PS_CHECK(ps_wifi_parse_scan_results("", aps, sizeof(aps) / sizeof(aps[0]), NULL) == 0);
    {
        char long_ssid[80];
        char mixed[768];
        memset(long_ssid, 'A', sizeof(long_ssid) - 1);
        long_ssid[sizeof(long_ssid) - 1] = '\0';
        snprintf(mixed, sizeof(mixed),
                 "bssid / frequency / signal level / flags / ssid\n"
                 "malformed line\n"
                 "AA:00\t2412\t-50\t[ESS]\t\n"
                 "AA:01\t2412\t-50\t[ESS]\tBad\\x20SSID\n"
                 "AA:02\t2412\t-50\t[ESS]\t%s\n"
                 "AA:03\t2412\t-50\t[WPA2-PSK][ESS]\tGood\n",
                 long_ssid);
        memset(aps, 0, sizeof(aps));
        count = ps_wifi_parse_scan_results(mixed, aps, 8, NULL);
        PS_CHECK(count == 1);
        PS_CHECK(strcmp(aps[0].ssid, "Good") == 0);
        PS_CHECK(strcmp(aps[0].security, "WPA2") == 0);
    }
}

static void test_text_and_network_id(void) {
    char long_text[66];
    int id = -1;
    PS_CHECK(!ps_wifi_valid_text(NULL, 64));
    PS_CHECK(!ps_wifi_valid_text("", 64));
    PS_CHECK(!ps_wifi_valid_text("bad\n", 64));
    PS_CHECK(!ps_wifi_valid_text("bad\x01", 64));
    PS_CHECK(!ps_wifi_valid_text("bad\x7f", 64));
    PS_CHECK(!ps_wifi_valid_text("bad\"quote", 64));
    PS_CHECK(!ps_wifi_valid_text("bad\\slash", 64));
    PS_CHECK(ps_wifi_valid_text("Lab WiFi", 64));
    PS_CHECK(ps_wifi_valid_text("Caf\xc3\xa9", 64));
    memset(long_text, 'a', 65);
    long_text[65] = '\0';
    PS_CHECK(!ps_wifi_valid_text(long_text, 64));
    long_text[64] = '\0';
    PS_CHECK(ps_wifi_valid_text(long_text, 64));
    PS_CHECK(ps_wifi_parse_network_id("0\n", &id) && id == 0);
    PS_CHECK(ps_wifi_parse_network_id("12", &id) && id == 12);
    PS_CHECK(!ps_wifi_parse_network_id("FAIL\n", &id));
    PS_CHECK(!ps_wifi_parse_network_id("-1\n", &id));
    PS_CHECK(!ps_wifi_parse_network_id("12x\n", &id));
    PS_CHECK(!ps_wifi_parse_network_id("1000000\n", &id));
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

static void test_connect_and_unavailable_cache(void) {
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
    restore_env("PS_NET_IFACE", saved_iface, had_iface);
    restore_env("PATH", saved_path, had_path);
}

static void test_command_environment(void) {
    char *argv[] = {"env", NULL};
    char output[256];
    PS_CHECK(setenv("PICOSCREEN_TEST_WIFI_ENV", "unused", 1) == 0);
    PS_CHECK(ps_wifi_run_cmd("/usr/bin/env", argv, output, sizeof(output), 1500) == 0);
    PS_CHECK(strcmp(output, "PATH=/usr/bin:/bin:/usr/sbin:/sbin\nLC_ALL=C\n") == 0);
    PS_CHECK(unsetenv("PICOSCREEN_TEST_WIFI_ENV") == 0);
}

static void test_connect_psk_arguments(void) {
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
    s_mock_wpa = NULL;
    restore_env("PATH", saved_path, had_path);
    PS_CHECK(unlink(mock) == 0);
    PS_CHECK(rmdir(directory) == 0);
}

int main(void) {
    test_status_and_routes();
    test_scan_results();
    test_text_and_network_id();
    test_connect_and_unavailable_cache();
    test_command_environment();
    test_connect_psk_arguments();
    return ps_test_report("net_wifi");
}

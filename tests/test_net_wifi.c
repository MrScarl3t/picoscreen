#include "test_net_wifi_internal.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "platform/ps_net_wifi.h"
#include "platform/ps_net_wifi_int.h"
#include "ps_test_util.h"

#define FIXTURE_CAP 2048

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
    PS_CHECK(strcmp(st.ip, "192.0.2.42") == 0);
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
    PS_CHECK(strcmp(out, "192.0.2.42") == 0);
    PS_CHECK(fixture_text("wifi_ip_route.txt", text, sizeof(text)));
    out[0] = '\0';
    ps_wifi_parse_gateway(text, "wlan0", out, sizeof(out));
    PS_CHECK(strcmp(out, "192.0.2.1") == 0);
    out[0] = '\0';
    ps_wifi_parse_gateway(text, "eth0", out, sizeof(out));
    PS_CHECK(strcmp(out, "192.0.2.254") == 0);
    out[0] = '\0';
    ps_wifi_parse_gateway(text, "wwan0", out, sizeof(out));
    PS_CHECK(strcmp(out, "192.0.2.254") == 0);
    ps_wifi_parse_gateway("default via 198.51.100.1 dev wlan00\n"
                          "default via 192.0.2.1 dev wlan0 metric 200\n",
                          "wlan0", out, sizeof(out));
    PS_CHECK(strcmp(out, "192.0.2.1") == 0);
    ps_wifi_parse_gateway("default via 192.0.2.1 dev eth0\n"
                          "default via 192.0.2.2 nexthop dev wlan00 nexthop dev wlan0\n",
                          "wlan0", out, sizeof(out));
    PS_CHECK(strcmp(out, "192.0.2.2") == 0);
    PS_CHECK(fixture_text("wifi_proc_route.txt", text, sizeof(text)));
    out[0] = '\0';
    ps_wifi_parse_proc_gateway(text, "wlan0", out, sizeof(out));
    PS_CHECK(strcmp(out, "192.0.2.1") == 0);
    out[0] = '\0';
    ps_wifi_parse_proc_gateway(text, "eth0", out, sizeof(out));
    PS_CHECK(strcmp(out, "192.0.2.254") == 0);
    out[0] = '\0';
    ps_wifi_parse_proc_gateway(text, "missing0", out, sizeof(out));
    PS_CHECK(strcmp(out, "192.0.2.254") == 0);
    out[0] = '\0';
    ps_wifi_parse_proc_gateway("wlan0\t00000000\t010200C0\t0000\t0\t0\t0\t00000000\t0\t0\t0\n",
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
    {
        static const char crowded[] = "bssid / frequency / signal level / flags / ssid\n"
                                      "AA:00\t2412\t-90\t[WPA2-PSK][ESS]\tLab WiFi\n"
                                      "AA:01\t2412\t-40\t[WPA2-PSK][ESS]\tStrong A\n"
                                      "AA:02\t2412\t-30\t[WPA2-PSK][ESS]\tStrong B\n";
        ps_wifi_ap small[2];
        memset(small, 0, sizeof(small));
        count = ps_wifi_parse_scan_results(crowded, small, 2, "Lab WiFi");
        PS_CHECK(count == 2);
        PS_CHECK(strcmp(small[0].ssid, "Strong B") == 0);
        PS_CHECK(strcmp(small[1].ssid, "Lab WiFi") == 0 && small[1].connected);
    }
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
    {
        char ssid[34];
        memset(ssid, 's', 32);
        ssid[32] = '\0';
        PS_CHECK(ps_wifi_valid_text(ssid, 32));
        ssid[32] = 's';
        ssid[33] = '\0';
        PS_CHECK(!ps_wifi_valid_text(ssid, 32));
    }
    PS_CHECK(ps_wifi_parse_network_id("0\n", &id) && id == 0);
    PS_CHECK(ps_wifi_parse_network_id("12", &id) && id == 12);
    PS_CHECK(!ps_wifi_parse_network_id("FAIL\n", &id));
    PS_CHECK(!ps_wifi_parse_network_id("-1\n", &id));
    PS_CHECK(!ps_wifi_parse_network_id("12x\n", &id));
    PS_CHECK(!ps_wifi_parse_network_id("1000000\n", &id));
}

static void fixture_lan_value(const char *root, const char *iface, const char *name,
                              const char *value) {
    char path[128];
    snprintf(path, sizeof(path), "%s/%s/%s", root, iface, name);
    FILE *file = fopen(path, "w");
    PS_CHECK(file != NULL);
    if (file) {
        PS_CHECK(fputs(value, file) >= 0);
        PS_CHECK(fputc(10, file) == 10);
        fclose(file);
    }
}

static void fixture_lan_link(const char *root, const char *iface, bool connected) {
    fixture_lan_value(root, iface, "operstate", connected ? "up" : "down");
    fixture_lan_value(root, iface, "carrier", connected ? "1" : "0");
}

static void fixture_lan_create(const char *root, const char *iface, const char *device,
                               bool connected) {
    char path[128];
    snprintf(path, sizeof(path), "%s/%s", root, iface);
    PS_CHECK(mkdir(path, 0700) == 0);
    snprintf(path, sizeof(path), "%s/%s/device", root, iface);
    PS_CHECK(symlink(device, path) == 0);
    fixture_lan_link(root, iface, connected);
}

static void fixture_lan_remove(const char *root, const char *iface) {
    char path[128];
    const char *const files[] = {"device", "carrier", "operstate"};
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
        snprintf(path, sizeof(path), "%s/%s/%s", root, iface, files[i]);
        PS_CHECK(unlink(path) == 0);
    }
    snprintf(path, sizeof(path), "%s/%s", root, iface);
    PS_CHECK(rmdir(path) == 0);
}

static void test_lan_selection(void) {
    char root[] = "/tmp/picoscreen-lan-XXXXXX";
    if (!mkdtemp(root)) {
        PS_CHECK(false);
        return;
    }
    fixture_lan_create(root, "eth0", "../../pci/ethernet", true);
    fixture_lan_create(root, "usb0", "../../pci/usb1/1-1", false);
    fixture_lan_create(root, "wlan0", "../../pci/usb2/2-1", true);
    char path[128];
    snprintf(path, sizeof(path), "%s/wlan0/wireless", root);
    PS_CHECK(mkdir(path, 0700) == 0);

    struct sockaddr_in ipv4 = {.sin_family = AF_INET};
    PS_CHECK(inet_pton(AF_INET, "192.0.2.42", &ipv4.sin_addr) == 1);
    struct ifaddrs address = {.ifa_name = "eth0", .ifa_addr = (struct sockaddr *)&ipv4};
    ps_wifi_state state = {0};
    /* A configured Ethernet name must not suppress the native adapter. */
    ps_wifi_copy_str(state.iface, sizeof(state.iface), "eth0");
    ps_wifi_collect_lan(root, &address, &state);
    PS_CHECK(state.lan_connected);
    PS_CHECK(strcmp(state.lan_iface, "eth0") == 0);
    PS_CHECK(strcmp(state.lan_adapter, "Native LAN") == 0);
    PS_CHECK(strcmp(state.lan_ip, "192.0.2.42") == 0);

    fixture_lan_link(root, "eth0", false);
    fixture_lan_link(root, "usb0", true);
    ps_wifi_collect_lan(root, &address, &state);
    PS_CHECK(state.lan_connected);
    PS_CHECK(strcmp(state.lan_iface, "usb0") == 0);
    PS_CHECK(strcmp(state.lan_adapter, "USB LAN") == 0);
    PS_CHECK(state.lan_ip[0] == 0);
    address.ifa_name = "usb0";
    ps_wifi_collect_lan(root, &address, &state);
    PS_CHECK(strcmp(state.lan_ip, "192.0.2.42") == 0);

    fixture_lan_link(root, "usb0", false);
    ps_wifi_collect_lan(root, &address, &state);
    PS_CHECK(!state.lan_connected);
    PS_CHECK(strcmp(state.lan_iface, "wlan0") != 0);

    PS_CHECK(rmdir(path) == 0);
    fixture_lan_remove(root, "wlan0");
    fixture_lan_remove(root, "usb0");
    fixture_lan_remove(root, "eth0");
    PS_CHECK(rmdir(root) == 0);
}

int main(void) {
    PS_CHECK(strcmp(ps_wifi_lan_adapter("../../pci/device"), "Native LAN") == 0);
    PS_CHECK(strcmp(ps_wifi_lan_adapter("../../pci/usb1/1-1"), "USB LAN") == 0);
    test_lan_selection();
    test_status_and_routes();
    test_scan_results();
    test_text_and_network_id();
    test_connect_and_unavailable_cache();
    test_command_environment();
    test_connect_psk_arguments();
    return ps_test_report("net_wifi");
}

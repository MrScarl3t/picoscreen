/* Purpose: Internal shared prototypes/limits for the split ps_net_wifi modules.
 * Ownership: Callers own output buffers; module-static parser/cmd helpers hold no heap.
 * Threading: Single UI/app thread only; no locking; command calls fork/exec bounded.
 * Lifetime: Buffers are stack-owned by callers; tool paths are returned by value.
 * Related: ps_net_wifi.c, ps_net_wifi_cmd.c, ps_net_wifi_parse.c, ps_net_wifi.h
 */
#ifndef PS_NET_WIFI_INT_H
#define PS_NET_WIFI_INT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "platform/ps_net_wifi.h"

#define WIFI_TOOL_PATH_MAX 128
#define WIFI_OUT_MAX 3072
#define WIFI_CMD_TIMEOUT_MS 1500
#define WIFI_SCAN_BUDGET_MS 2400

void ps_wifi_copy_str(char *dst, size_t cap, const char *src);
void ps_wifi_copy_line(char *dst, size_t cap, const char *src, size_t len);
void ps_wifi_set_notice(char *notice, size_t cap, const char *text);
int64_t ps_wifi_now_ms(void);
void ps_wifi_sleep_ms(int ms);
void ps_wifi_iface(char *out, size_t cap);
bool ps_wifi_build_wpa_tool(char *out, size_t cap);
bool ps_wifi_build_ip_tool(char *out, size_t cap);
int ps_wifi_run_cmd(const char *tool, char *const argv[], char *out, size_t out_cap,
                    int timeout_ms);
int ps_wifi_wpa_run(const char *tool, const char *iface, const char *const *args, size_t nargs,
                    char *out, size_t cap, int timeout_ms);
bool ps_wifi_wpa_ok_call(const char *tool, const char *iface, const char *const *args, size_t nargs,
                         char *out, size_t cap);

void ps_wifi_parse_status_text(const char *text, ps_wifi_state *st, bool *got_state);
void ps_wifi_parse_ipv4_inet(const char *text, char *out, size_t cap);
void ps_wifi_parse_gateway(const char *text, const char *iface, char *out, size_t cap);
void ps_wifi_parse_proc_gateway(const char *text, const char *iface, char *out, size_t cap);
void ps_wifi_read_proc_gateway(const char *iface, char *out, size_t cap);
struct ifaddrs;
/* Reads LAN candidates from the supplied sysfs root, using caller-provided IPv4 records. */
void ps_wifi_collect_lan(const char *root, const struct ifaddrs *addresses, ps_wifi_state *out);
const char *ps_wifi_lan_adapter(const char *device_path);
int ps_wifi_parse_scan_results(const char *text, ps_wifi_ap *out, size_t max, const char *current);
bool ps_wifi_valid_text(const char *s, size_t max_len);
bool ps_wifi_parse_network_id(const char *text, int *out_id);

#endif /* PS_NET_WIFI_INT_H */

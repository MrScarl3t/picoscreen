/* Purpose: Cached Wi-Fi status plus explicit scan/connect/disconnect operations.
 * Ownership: Caller owns state/AP buffers and notices; module owns static cache storage.
 * Threading: Single UI/app thread only; status_read never forks; refresh/actions block bounded.
 * Lifetime: Cache lives for process lifetime; no heap; command buffers are stack-local.
 * Related: ps_net_wifi.c, ps_net_wifi_cmd.c, ps_net_wifi_parse.c, ps_system_network.c
 */
#ifndef PS_NET_WIFI_H
#define PS_NET_WIFI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum ps_wifi_status { PS_WIFI_UNAVAILABLE = 0, PS_WIFI_READY, PS_WIFI_BUSY } ps_wifi_status;

typedef struct ps_wifi_ap {
    char ssid[65];
    int8_t signal_dbm;
    uint8_t signal_pct;
    char security[48];
    bool connected;
} ps_wifi_ap;

typedef struct ps_wifi_state {
    ps_wifi_status status;
    bool connected;
    char ssid[65];
    char ip[48];
    char gateway[48];
    char iface[24];
    char notice[120];
} ps_wifi_state;

/* Copies cached status without forking/blocking; returns unavailable until refreshed. */
void ps_wifi_status_read(ps_wifi_state *out);
/* Explicitly refreshes cached status via bounded wpa_cli/ip calls (never >~3 s). */
void ps_wifi_status_refresh(void);
/* Scans nearby APs (strongest per SSID); returns count >= 0 or -1 on failure. */
int ps_wifi_scan(ps_wifi_ap *out, size_t max);
/* Adds and selects a WPA-PSK or open network; notice never includes the passphrase. */
bool ps_wifi_connect(const char *ssid, const char *passphrase, char *notice, size_t cap);
/* Requests wpa_supplicant to disconnect the active network. */
bool ps_wifi_disconnect(char *notice, size_t cap);

#endif /* PS_NET_WIFI_H */

/* Purpose: Compatibility wrapper forwarding legacy Wi-Fi platform declarations.
 * Ownership: Caller owns state/AP buffers and notices; module owns static cache storage.
 * Threading: UI owns async jobs; status cache synchronized; synchronous calls block bounded.
 * Lifetime: Cache lives for process lifetime; no heap; command buffers are stack-local.
 * Related: app/ps_app_wifi.h, ps_net_wifi.c, ps_net_wifi_cmd.c, ps_system_network.c
 */
#ifndef PS_NET_WIFI_H
#define PS_NET_WIFI_H

#include "app/ps_app_wifi.h"

#endif /* PS_NET_WIFI_H */

/*
 * Purpose: Declares the System Wi-Fi IP/DNS configuration card and keyboard edit modal.
 * Ownership: Appends LVGL content to caller's parent; config state is module-static.
 * Threading: Single UI thread only; save requests go through ps_ui_request_action.
 * Lifetime: Widgets are LVGL-owned; fixed static buffers, no heap.
 * Related: ui/screens/ps_system_network_config.c, ps_system_network.c, ps_system_pages_int.h,
 * net/ps_addr.h
 */
#ifndef PS_SYSTEM_NETWORK_CONFIG_H
#define PS_SYSTEM_NETWORK_CONFIG_H

#include "lvgl.h"

void ps_system_network_config_reload(void);
void ps_system_network_config_set_refresh(void (*refresh)(void));
void ps_system_network_build_config(lv_obj_t *parent, const char *iface, const char *ip,
                                    const char *gateway);

#endif /* PS_SYSTEM_NETWORK_CONFIG_H */

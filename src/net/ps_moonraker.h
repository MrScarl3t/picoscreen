/*
 * Purpose: Provides read-only Moonraker capability and snapshot operations.
 * Ownership: The caller owns the context and all fixed result structs.
 * Threading: One context is driven by one thread; no shared mutable globals.
 * Lifetime: Tokens and URLs are copied into bounded context storage.
 * Related: net/ps_http.h, net/ps_json.h, core/ps_types.h.
 */
#ifndef PS_MOONRAKER_H
#define PS_MOONRAKER_H

#include <stddef.h>

#include "core/ps_err.h"
#include "core/ps_types.h"
#include "net/ps_http.h"
#include "net/ps_url.h"

typedef struct ps_moonraker {
    ps_url url;
    char token[PS_HTTP_MAX_TOKEN];
    ps_http_timeouts timeouts;
    ps_server_info server;
    ps_printer_id printer;
    ps_capabilities capabilities;
    ps_snapshot snapshot;
} ps_moonraker;

void ps_moonraker_init(ps_moonraker *moonraker);
ps_err_t ps_moonraker_configure(ps_moonraker *moonraker, const char *url, const char *token,
                                const ps_http_timeouts *timeouts);
ps_err_t ps_moonraker_fetch_server_info(ps_moonraker *moonraker);
ps_err_t ps_moonraker_fetch_printer_info(ps_moonraker *moonraker);
ps_err_t ps_moonraker_fetch_objects(ps_moonraker *moonraker);
ps_err_t ps_moonraker_fetch_mcu(ps_moonraker *moonraker);
ps_err_t ps_moonraker_fetch_snapshot(ps_moonraker *moonraker);
ps_err_t ps_moonraker_fetch(ps_moonraker *moonraker);

ps_err_t ps_parse_server_info(char *json, size_t length, ps_server_info *server);
ps_err_t ps_parse_printer_info(char *json, size_t length, ps_server_info *server,
                               ps_printer_id *printer);
ps_err_t ps_parse_objects_list(char *json, size_t length, ps_capabilities *capabilities);
ps_err_t ps_parse_mcu_info(char *json, size_t length, ps_server_info *server);
ps_err_t ps_parse_query(char *json, size_t length, ps_snapshot *snapshot);
void ps_server_info_refresh(ps_server_info *server);
void ps_capabilities_apply_server(ps_capabilities *capabilities, const ps_server_info *server);

#endif

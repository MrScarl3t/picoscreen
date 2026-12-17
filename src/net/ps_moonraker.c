#include "net/ps_moonraker.h"

#include <stdio.h>
#include <string.h>

#include "core/ps_snapshot.h"
#include "core/ps_time.h"

#define PS_QUERY_BASE                                                                      \
    "/printer/objects/query?print_stats&heater_bed&extruder&display_status&virtual_sdcard" \
    "&gcode_move&toolhead"

static const char *chamber_object(const ps_capabilities *capabilities) {
    static const char *const NAMES[] = {"chamber", "heater_chamber", "temperature_sensor chamber"};
    static const char *const PREFIXES[] = {"temperature_sensor ", "heater_generic "};
    size_t name;
    size_t prefix;
    size_t object;
    for (name = 0; name < sizeof(NAMES) / sizeof(NAMES[0]); name++) {
        for (object = 0; object < capabilities->object_count; object++) {
            if (strcmp(capabilities->objects[object], NAMES[name]) == 0) {
                return NAMES[name];
            }
        }
    }
    for (prefix = 0; prefix < sizeof(PREFIXES) / sizeof(PREFIXES[0]); prefix++) {
        size_t prefix_length = strlen(PREFIXES[prefix]);
        for (object = 0; object < capabilities->object_count; object++) {
            const char *candidate = capabilities->objects[object];
            if (strncmp(candidate, PREFIXES[prefix], prefix_length) == 0 &&
                strstr(candidate + prefix_length, "chamber") != NULL) {
                return candidate;
            }
        }
    }
    return NULL;
}

static bool has_object(const ps_capabilities *capabilities, const char *name) {
    size_t object;
    for (object = 0; object < capabilities->object_count; object++) {
        if (strcmp(capabilities->objects[object], name) == 0) {
            return true;
        }
    }
    return false;
}

static bool append_query_object(char *path, size_t capacity, const char *object) {
    static const char HEX[] = "0123456789ABCDEF";
    size_t used = strlen(path);
    size_t start = used;
    const unsigned char *text = (const unsigned char *)object;
    if (used + 1 >= capacity) {
        return false;
    }
    path[used++] = '&';
    while (*text != '\0') {
        unsigned char character = *text++;
        if ((character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
            (character >= '0' && character <= '9') || character == '_' || character == '-') {
            if (used + 1 >= capacity) {
                path[start] = '\0';
                return false;
            }
            path[used++] = (char)character;
        } else {
            if (used + 3 >= capacity) {
                path[start] = '\0';
                return false;
            }
            path[used++] = '%';
            path[used++] = HEX[character >> 4];
            path[used++] = HEX[character & 0x0Fu];
        }
    }
    path[used] = '\0';
    return true;
}

void ps_moonraker_init(ps_moonraker *moonraker) {
    if (moonraker == NULL) {
        return;
    }
    memset(moonraker, 0, sizeof(*moonraker));
    ps_http_timeouts_default(&moonraker->timeouts);
}

ps_err_t ps_moonraker_configure(ps_moonraker *moonraker, const char *url, const char *token,
                                const ps_http_timeouts *timeouts) {
    ps_err_t error;
    size_t token_length;
    if (moonraker == NULL || url == NULL) {
        return PS_ERR_INVALID;
    }
    error = ps_url_parse(url, &moonraker->url);
    if (error != PS_OK) {
        return error;
    }
    moonraker->token[0] = '\0';
    if (token != NULL && token[0] != '\0') {
        token_length = strlen(token);
        if (token_length >= sizeof(moonraker->token) || strchr(token, '\r') != NULL ||
            strchr(token, '\n') != NULL) {
            return PS_ERR_INVALID;
        }
        memcpy(moonraker->token, token, token_length + 1);
    }
    if (timeouts != NULL) {
        moonraker->timeouts = *timeouts;
    } else {
        ps_http_timeouts_default(&moonraker->timeouts);
    }
    return PS_OK;
}

static ps_err_t fetch_body(ps_moonraker *moonraker, const char *path, ps_http_response *response) {
    return ps_http_get(&moonraker->url, path, moonraker->token, &moonraker->timeouts, response);
}

ps_err_t ps_moonraker_fetch_server_info(ps_moonraker *moonraker) {
    ps_http_response response;
    ps_err_t error;
    if (moonraker == NULL) {
        return PS_ERR_INVALID;
    }
    error = fetch_body(moonraker, "/server/info", &response);
    if (error != PS_OK) {
        return error;
    }
    return ps_parse_server_info(response.body, response.body_length, &moonraker->server);
}

ps_err_t ps_moonraker_fetch_printer_info(ps_moonraker *moonraker) {
    ps_http_response response;
    ps_err_t error;
    if (moonraker == NULL) {
        return PS_ERR_INVALID;
    }
    error = fetch_body(moonraker, "/printer/info", &response);
    if (error != PS_OK) {
        return error;
    }
    error = ps_parse_printer_info(response.body, response.body_length, &moonraker->server,
                                  &moonraker->printer);
    if (error != PS_OK) {
        return error;
    }
    snprintf(moonraker->printer.host, sizeof(moonraker->printer.host), "%s", moonraker->url.host);
    moonraker->printer.port = moonraker->url.port;
    if (moonraker->printer.name[0] == '\0') {
        snprintf(moonraker->printer.name, sizeof(moonraker->printer.name), "%s",
                 moonraker->url.host);
    }
    return PS_OK;
}

ps_err_t ps_moonraker_fetch_objects(ps_moonraker *moonraker) {
    ps_http_response response;
    ps_err_t error;
    if (moonraker == NULL) {
        return PS_ERR_INVALID;
    }
    error = fetch_body(moonraker, "/printer/objects/list", &response);
    if (error != PS_OK) {
        return error;
    }
    error = ps_parse_objects_list(response.body, response.body_length, &moonraker->capabilities);
    if (error == PS_OK) {
        ps_capabilities_apply_server(&moonraker->capabilities, &moonraker->server);
    }
    return error;
}

ps_err_t ps_moonraker_fetch_mcu(ps_moonraker *moonraker) {
    ps_http_response response;
    ps_err_t error;
    if (moonraker == NULL) {
        return PS_ERR_INVALID;
    }
    error = fetch_body(moonraker, "/printer/objects/query?mcu", &response);
    if (error != PS_OK) {
        return error;
    }
    return ps_parse_mcu_info(response.body, response.body_length, &moonraker->server);
}

ps_err_t ps_moonraker_fetch_snapshot(ps_moonraker *moonraker) {
    ps_http_response response;
    ps_err_t error;
    int64_t now;
    char path[PS_HTTP_MAX_PATH];
    const char *chamber;
    if (moonraker == NULL) {
        return PS_ERR_INVALID;
    }
    snprintf(path, sizeof(path), "%s", PS_QUERY_BASE);
    chamber = chamber_object(&moonraker->capabilities);
    if (chamber != NULL) {
        (void)append_query_object(path, sizeof(path), chamber);
    }
    if (has_object(&moonraker->capabilities, "bed_mesh")) {
        (void)append_query_object(path, sizeof(path), "bed_mesh");
    }
    error = fetch_body(moonraker, path, &response);
    if (error != PS_OK) {
        return error;
    }
    error = ps_parse_query(response.body, response.body_length, &moonraker->snapshot);
    if (error != PS_OK) {
        return error;
    }
    moonraker->snapshot.printer = moonraker->printer;
    now = ps_now_ms();
    if (now < 0) {
        return PS_ERR_IO;
    }
    ps_snapshot_touch(&moonraker->snapshot, now);
    return PS_OK;
}

ps_err_t ps_moonraker_fetch(ps_moonraker *moonraker) {
    ps_err_t error;
    if (moonraker == NULL) {
        return PS_ERR_INVALID;
    }
    error = ps_moonraker_fetch_server_info(moonraker);
    if (error != PS_OK) {
        return error;
    }
    error = ps_moonraker_fetch_printer_info(moonraker);
    if (error != PS_OK) {
        return error;
    }
    error = ps_moonraker_fetch_objects(moonraker);
    if (error != PS_OK) {
        return error;
    }
    (void)ps_moonraker_fetch_mcu(moonraker);
    return ps_moonraker_fetch_snapshot(moonraker);
}

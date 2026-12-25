/*
 * Purpose: Provides a deterministic loopback RFC 6455 server for offline tests.
 * Ownership: Tests own the mock and must stop it; the mock owns its thread/sockets.
 * Threading: One server thread; test asserts after joining or via volatile counters.
 * Lifetime: Config strings must outlive the mock; no allocation.
 * Related: tests/test_ws.c, net/ps_ws.h.
 */
#ifndef PS_WS_MOCK_H
#define PS_WS_MOCK_H

#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ps_err.h"

typedef struct ps_ws_mock_config {
    const char *server_info;
    const char *printer_info;
    const char *objects_list;
    const char *initial_status;
    const char *partial_status;
    bool send_ping;
    bool withhold_pong;
    bool send_malformed;
    bool send_oversized;
    bool send_invalid_json;
    bool send_fragmented;
    bool disconnect_after_subscribe;
    bool accept_commands;
    bool disconnect_on_command;
} ps_ws_mock_config;

typedef struct ps_ws_mock {
    int listen_fd;
    uint16_t port;
    pthread_t thread;
    ps_ws_mock_config config;
    bool started;
    atomic_bool stop;
    atomic_int connections;
    atomic_int pings;
    atomic_int pongs;
    atomic_int commands;
    char last_command[256];
} ps_ws_mock;

ps_err_t ps_ws_mock_start(ps_ws_mock *mock, const ps_ws_mock_config *config);
void ps_ws_mock_url(const ps_ws_mock *mock, char *buffer, size_t capacity);
void ps_ws_mock_stop(ps_ws_mock *mock);

#endif /* PS_WS_MOCK_H */

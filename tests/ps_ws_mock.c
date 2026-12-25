/*
 * Purpose: Scripted loopback WebSocket server used by test_ws integration cases.
 * Ownership: The mock owns its listening socket, client socket, and one thread.
 * Threading: Runs one accept loop; counters are volatile for test observation.
 * Lifetime: No allocation; configuration strings must outlive ps_ws_mock_stop.
 * Related: tests/ps_ws_mock.h, net/ps_ws.h.
 */
#include "ps_ws_mock.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "net/ps_ws.h"
#include "ps_ws_mock_io.h"

static bool handle_handshake(int client) {
    char request[4096];
    size_t used = 0;
    char *key;
    char *end;
    char accept[PS_WS_ACCEPT_MAX];
    char response[512];
    int written;
    while (used < sizeof(request) - 1) {
        ssize_t received = recv(client, request + used, sizeof(request) - 1 - used, 0);
        if (received <= 0) {
            return false;
        }
        used += (size_t)received;
        request[used] = '\0';
        if (strstr(request, "\r\n\r\n") != NULL) {
            break;
        }
    }
    key = strstr(request, "Sec-WebSocket-Key:");
    if (key == NULL) {
        return false;
    }
    key += strlen("Sec-WebSocket-Key:");
    while (*key == ' ' || *key == '\t') {
        key++;
    }
    end = strstr(key, "\r\n");
    if (end == NULL) {
        return false;
    }
    *end = '\0';
    if (ps_ws_accept_key(key, accept, sizeof(accept)) != PS_OK) {
        return false;
    }
    written = snprintf(response, sizeof(response),
                       "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n"
                       "Connection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n",
                       accept);
    return written > 0 && (size_t)written < sizeof(response) &&
           ps_ws_mock_send_all(client, response, (size_t)written);
}

static bool read_frame(int client, uint8_t *opcode, uint8_t *data, size_t capacity,
                       size_t *length) {
    uint8_t header[2];
    uint8_t extension[8];
    uint8_t mask[4];
    uint64_t payload;
    size_t index;
    if (!ps_ws_mock_recv_exact(client, header, 2)) {
        return false;
    }
    *opcode = header[0] & 0x0Fu;
    if ((header[1] & 0x80u) == 0) {
        return false;
    }
    payload = header[1] & 0x7Fu;
    if (payload == 126u) {
        if (!ps_ws_mock_recv_exact(client, extension, 2)) {
            return false;
        }
        payload = ((uint64_t)extension[0] << 8) | extension[1];
    } else if (payload == 127u) {
        if (!ps_ws_mock_recv_exact(client, extension, 8)) {
            return false;
        }
        payload = 0;
        for (index = 0; index < 8; index++) {
            payload = (payload << 8) | extension[index];
        }
    }
    if (payload > capacity || !ps_ws_mock_recv_exact(client, mask, 4)) {
        return false;
    }
    if (payload > 0 && !ps_ws_mock_recv_exact(client, data, (size_t)payload)) {
        return false;
    }
    for (index = 0; index < (size_t)payload; index++) {
        data[index] ^= mask[index & 3u];
    }
    *length = (size_t)payload;
    return true;
}

static unsigned json_id(const char *text) {
    const char *id = strstr(text, "\"id\":");
    return id == NULL ? 0 : (unsigned)strtoul(id + 5, NULL, 10);
}

static void serve_client(ps_ws_mock *mock, int client) {
    uint8_t payload[PS_WS_MAX_MESSAGE];
    bool subscribed = false;
    if (!handle_handshake(client)) {
        close(client);
        return;
    }
    atomic_fetch_add(&mock->connections, 1);
    if (mock->config.send_malformed) {
        uint8_t bad[4] = {0x81u, 0x82u, 0x00u, 0x00u};
        (void)ps_ws_mock_send_all(client, bad, sizeof(bad));
        close(client);
        return;
    }
    if (mock->config.send_oversized) {
        uint8_t bad[10] = {0x81u, 127u, 0, 0, 0, 0, 0, 1, 0, 1};
        (void)ps_ws_mock_send_all(client, bad, sizeof(bad));
        close(client);
        return;
    }
    for (;;) {
        uint8_t opcode;
        size_t length;
        if (!read_frame(client, &opcode, payload, sizeof(payload) - 1, &length)) {
            break;
        }
        payload[length] = '\0';
        if (opcode == 0x8u) {
            break;
        }
        if (opcode == 0x9u) {
            atomic_fetch_add(&mock->pings, 1);
            if (!mock->config.withhold_pong) {
                (void)ps_ws_mock_send_frame(client, 0xAu, payload, length);
            }
            continue;
        }
        if (opcode == 0xAu) {
            atomic_fetch_add(&mock->pongs, 1);
            continue;
        }
        if (opcode != 0x1u) {
            continue;
        }
        {
            const char *text = (const char *)payload;
            unsigned id = json_id(text);
            if (strstr(text, "\"method\":\"server.info\"") != NULL) {
                (void)ps_ws_mock_send_result(client, id, mock->config.server_info);
            } else if (strstr(text, "\"method\":\"printer.info\"") != NULL) {
                (void)ps_ws_mock_send_result(client, id, mock->config.printer_info);
            } else if (strstr(text, "\"method\":\"printer.objects.list\"") != NULL) {
                (void)ps_ws_mock_send_result(client, id, mock->config.objects_list);
            } else if (strstr(text, "\"method\":\"printer.objects.subscribe\"") != NULL) {
                (void)ps_ws_mock_send_subscribe(client, id, mock->config.initial_status);
                subscribed = true;
                if (mock->config.send_invalid_json) {
                    (void)ps_ws_mock_send_text(client, "{not valid json");
                }
                if (mock->config.send_ping) {
                    (void)ps_ws_mock_send_frame(client, 0x9u, (const uint8_t *)"hi", 2);
                }
                if (mock->config.partial_status != NULL) {
                    if (mock->config.send_fragmented) {
                        (void)ps_ws_mock_send_partial(client, mock->config.partial_status, true);
                    } else {
                        (void)ps_ws_mock_send_partial(client, mock->config.partial_status, false);
                    }
                }
                if (mock->config.disconnect_after_subscribe &&
                    atomic_load(&mock->connections) == 1) {
                    {
                        struct timespec delay;
                        delay.tv_sec = 0;
                        delay.tv_nsec = 20000000L;
                        nanosleep(&delay, NULL);
                    }
                    close(client);
                    return;
                }
            } else if (mock->config.accept_commands) {
                size_t length = strlen(text);
                size_t copy = length < sizeof(mock->last_command) - 1
                                  ? length
                                  : sizeof(mock->last_command) - 1;
                atomic_fetch_add(&mock->commands, 1);
                memcpy(mock->last_command, text, copy);
                mock->last_command[copy] = '\0';
                if (mock->config.disconnect_on_command && atomic_load(&mock->commands) == 1) {
                    close(client);
                    return;
                }
                (void)ps_ws_mock_send_result(client, id, "{\"result\":\"ok\"}");
            }
        }
    }
    (void)subscribed;
    close(client);
}

static void *serve(void *context) {
    ps_ws_mock *mock = (ps_ws_mock *)context;
    while (!atomic_load(&mock->stop)) {
        struct pollfd item;
        int ready;
        int client;
        item.fd = mock->listen_fd;
        item.events = POLLIN;
        item.revents = 0;
        ready = poll(&item, 1, 50);
        if (ready <= 0) {
            continue;
        }
        client = accept(mock->listen_fd, NULL, NULL);
        if (client < 0) {
            continue;
        }
        {
            struct timeval timeout;
            timeout.tv_sec = 1;
            timeout.tv_usec = 0;
            setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        }
        serve_client(mock, client);
    }
    return NULL;
}

ps_err_t ps_ws_mock_start(ps_ws_mock *mock, const ps_ws_mock_config *config) {
    struct sockaddr_in address;
    socklen_t length = sizeof(address);
    if (mock == NULL || config == NULL) {
        return PS_ERR_INVALID;
    }
    memset(mock, 0, sizeof(*mock));
    mock->config = *config;
    mock->listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (mock->listen_fd < 0) {
        return PS_ERR_IO;
    }
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;
    if (bind(mock->listen_fd, (struct sockaddr *)&address, sizeof(address)) != 0 ||
        listen(mock->listen_fd, 4) != 0 ||
        getsockname(mock->listen_fd, (struct sockaddr *)&address, &length) != 0) {
        close(mock->listen_fd);
        return PS_ERR_IO;
    }
    mock->port = ntohs(address.sin_port);
    if (pthread_create(&mock->thread, NULL, serve, mock) != 0) {
        close(mock->listen_fd);
        return PS_ERR_IO;
    }
    mock->started = true;
    return PS_OK;
}

void ps_ws_mock_url(const ps_ws_mock *mock, char *buffer, size_t capacity) {
    if (mock != NULL && buffer != NULL && capacity > 0) {
        snprintf(buffer, capacity, "http://127.0.0.1:%u", (unsigned)mock->port);
    }
}

void ps_ws_mock_stop(ps_ws_mock *mock) {
    if (mock != NULL && mock->started) {
        atomic_store(&mock->stop, true);
        shutdown(mock->listen_fd, SHUT_RDWR);
        pthread_join(mock->thread, NULL);
        close(mock->listen_fd);
        mock->started = false;
    }
}

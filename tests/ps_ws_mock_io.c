/*
 * Purpose: Implements blocking frame I/O for the loopback WebSocket mock.
 * Ownership: Pure socket helpers; descriptors belong to the caller.
 * Threading: Blocking; only the mock server thread may call them.
 * Lifetime: No allocation; buffers are caller-owned.
 * Related: tests/ps_ws_mock_io.h, tests/ps_ws_mock.c.
 */
#include "ps_ws_mock_io.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>

#include "net/ps_ws.h"

bool ps_ws_mock_send_all(int fd, const void *data, size_t length) {
    const char *bytes = (const char *)data;
    while (length > 0) {
        ssize_t sent = send(fd, bytes, length, MSG_NOSIGNAL);
        if (sent > 0) {
            bytes += (size_t)sent;
            length -= (size_t)sent;
            continue;
        }
        if (sent < 0 && errno == EINTR) {
            continue;
        }
        return false;
    }
    return true;
}

bool ps_ws_mock_recv_exact(int fd, uint8_t *data, size_t length) {
    size_t used = 0;
    while (used < length) {
        ssize_t received = recv(fd, data + used, length - used, 0);
        if (received > 0) {
            used += (size_t)received;
            continue;
        }
        if (received < 0 && errno == EINTR) {
            continue;
        }
        return false;
    }
    return true;
}

bool ps_ws_mock_send_frame_fin(int fd, uint8_t opcode, bool fin, const uint8_t *data,
                               size_t length) {
    uint8_t header[10];
    size_t header_length = 2;
    header[0] = (uint8_t)((fin ? 0x80u : 0u) | opcode);
    if (length < 126u) {
        header[1] = (uint8_t)length;
    } else if (length <= 0xFFFFu) {
        header[1] = 126u;
        header[2] = (uint8_t)(length >> 8);
        header[3] = (uint8_t)(length & 0xFFu);
        header_length = 4;
    } else {
        size_t index;
        header[1] = 127u;
        for (index = 0; index < 8; index++) {
            header[2 + index] = (uint8_t)((uint64_t)length >> (8 * (7 - index)));
        }
        header_length = 10;
    }
    return ps_ws_mock_send_all(fd, header, header_length) &&
           (length == 0 || ps_ws_mock_send_all(fd, data, length));
}

bool ps_ws_mock_send_frame(int fd, uint8_t opcode, const uint8_t *data, size_t length) {
    return ps_ws_mock_send_frame_fin(fd, opcode, true, data, length);
}

bool ps_ws_mock_send_text(int fd, const char *text) {
    return ps_ws_mock_send_frame(fd, 0x1u, (const uint8_t *)text, strlen(text));
}

bool ps_ws_mock_send_result(int fd, unsigned id, const char *fixture) {
    const char *result = fixture == NULL ? NULL : strstr(fixture, "\"result\":");
    char message[PS_WS_MAX_SEND];
    int written;
    if (result == NULL) {
        return false;
    }
    result += strlen("\"result\":");
    written = snprintf(message, sizeof(message), "{\"jsonrpc\":\"2.0\",\"id\":%u,\"result\":%s", id,
                       result);
    return written > 0 && (size_t)written < sizeof(message) && ps_ws_mock_send_text(fd, message);
}

bool ps_ws_mock_send_subscribe(int fd, unsigned id, const char *status) {
    char message[PS_WS_MAX_SEND];
    int written =
        snprintf(message, sizeof(message),
                 "{\"jsonrpc\":\"2.0\",\"id\":%u,\"result\":{\"status\":%s}}", id, status);
    return written > 0 && (size_t)written < sizeof(message) && ps_ws_mock_send_text(fd, message);
}

bool ps_ws_mock_send_partial(int fd, const char *status, bool fragmented) {
    char message[PS_WS_MAX_SEND];
    int written = snprintf(message, sizeof(message),
                           "{\"jsonrpc\":\"2.0\",\"method\":\"notify_status_update\","
                           "\"params\":[%s,1234.5]}",
                           status);
    size_t total;
    const size_t split = 24;
    if (written <= 0 || (size_t)written >= sizeof(message)) {
        return false;
    }
    total = (size_t)written;
    if (!fragmented) {
        return ps_ws_mock_send_text(fd, message);
    }
    return ps_ws_mock_send_frame_fin(fd, 0x1u, false, (const uint8_t *)message, split) &&
           ps_ws_mock_send_frame_fin(fd, 0x0u, true, (const uint8_t *)message + split,
                                     total - split);
}

/*
 * Purpose: Declares blocking frame I/O helpers for the loopback WebSocket mock.
 * Ownership: Pure socket helpers; no state beyond the caller's descriptor.
 * Threading: Blocking; only the mock server thread may call them.
 * Lifetime: No allocation; buffers are caller-owned.
 * Related: tests/ps_ws_mock.c, net/ps_ws.h.
 */
#ifndef PS_WS_MOCK_IO_H
#define PS_WS_MOCK_IO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool ps_ws_mock_send_all(int fd, const void *data, size_t length);
bool ps_ws_mock_recv_exact(int fd, uint8_t *data, size_t length);
bool ps_ws_mock_send_frame(int fd, uint8_t opcode, const uint8_t *data, size_t length);
bool ps_ws_mock_send_frame_fin(int fd, uint8_t opcode, bool fin, const uint8_t *data,
                               size_t length);
bool ps_ws_mock_send_text(int fd, const char *text);
bool ps_ws_mock_send_result(int fd, unsigned id, const char *fixture);
bool ps_ws_mock_send_subscribe(int fd, unsigned id, const char *status);
bool ps_ws_mock_send_partial(int fd, const char *status, bool fragmented);

#endif /* PS_WS_MOCK_IO_H */

/*
 * Purpose: Supplies tiny assertion, fixture, and loopback mock-server helpers.
 * Ownership: Tests own all buffers and must stop every mock server they start.
 * Threading: A mock server owns one pthread; tests use it from one client thread.
 * Lifetime: Responses must outlive ps_mock_stop; fixture data is copied out.
 * Related: tests/test_*.c, net/ps_http.h.
 */
#ifndef PS_TEST_UTIL_H
#define PS_TEST_UTIL_H

#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ps_err.h"

typedef struct ps_mock_server {
    int listen_fd;
    uint16_t port;
    pthread_t thread;
    const char *response;
    size_t response_length;
    uint32_t delay_ms;
    size_t chunk_size;
    bool started;
} ps_mock_server;

void ps_test_fail(const char *file, int line, const char *expression);
int ps_test_report(const char *name);

#define PS_CHECK(expression)                               \
    do {                                                   \
        if (!(expression)) {                               \
            ps_test_fail(__FILE__, __LINE__, #expression); \
        }                                                  \
    } while (0)

bool ps_fixture_read(const char *name, char *buffer, size_t capacity, size_t *length);
ps_err_t ps_mock_start(ps_mock_server *server, const char *response, size_t response_length,
                       uint32_t delay_ms, size_t chunk_size);
void ps_mock_url(const ps_mock_server *server, char *buffer, size_t capacity);
void ps_mock_stop(ps_mock_server *server);

#endif

/*
 * Purpose: Loopback tests for the non-blocking ps_http_async GET state machine.
 * Ownership: Each test owns its mock server, job, and response buffers.
 * Threading: Test thread drives the state machine; mock owns one local thread.
 * Lifetime: Mock and job values are stack-local and stopped before return.
 * Related: net/ps_http_async.h, tests/ps_test_util.h.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "core/ps_time.h"
#include "net/ps_http_async.h"
#include "net/ps_tls.h"
#include "net/ps_url.h"
#include "ps_test_util.h"
#include "test_http_async_internal.h"

ps_err_t test_http_run_job(ps_http_async *job, ps_http_response *response, uint32_t max_ms) {
    int64_t start = ps_now_ms();
    while (ps_http_async_active(job) && ps_now_ms() - start < (int64_t)max_ms) {
        struct pollfd item;
        short events = ps_http_async_events(job);
        int ready;
        if (events == 0) {
            break;
        }
        item.fd = job->fd;
        item.events = events;
        item.revents = 0;
        ready = poll(&item, 1, 10);
        if (ready < 0) {
            if (errno == EINTR) {
                continue;
            }
            ps_http_async_abort(job);
            return PS_ERR_IO;
        }
        if (ps_http_async_step(job, response)) {
            break;
        }
    }
    if (ps_http_async_active(job)) {
        ps_http_async_abort(job);
        return PS_ERR_TIMEOUT;
    }
    return ps_http_async_error(job);
}

ps_err_t test_http_execute(const char *raw, size_t raw_length, uint32_t delay_ms, size_t chunk_size,
                           const ps_http_timeouts *timeouts, ps_http_response *response) {
    ps_mock_server server;
    char base[64];
    ps_url url;
    ps_http_async job = {.fd = -1};
    ps_err_t error;
    if (ps_mock_start(&server, raw, raw_length, delay_ms, chunk_size) != PS_OK) {
        return PS_ERR_IO;
    }
    ps_mock_url(&server, base, sizeof(base));
    error = ps_url_parse(base, &url);
    if (error == PS_OK) {
        error = ps_http_async_begin(&job, &url, "/server/info", "token", timeouts);
    }
    if (error == PS_OK) {
        error = test_http_run_job(&job, response, 1000);
    }
    ps_mock_stop(&server);
    return error;
}

/*
 * Purpose: Loopback tests for the non-blocking ps_http_async GET state machine.
 * Ownership: Each test owns its mock server, job, and response buffers.
 * Threading: Test thread drives the state machine; mock owns one local thread.
 * Lifetime: Mock and job values are stack-local and stopped before return.
 * Related: net/ps_http_async.h, tests/ps_test_util.h.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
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

static void test_tls_unavailable(void) {
    ps_url url;
    ps_http_async job = {.fd = -1};
    if (ps_tls_available()) {
        return;
    }
    memset(&url, 0, sizeof(url));
    snprintf(url.host, sizeof(url.host), "127.0.0.1");
    url.port = 1;
    url.tls = true;
    PS_CHECK(ps_http_async_begin(&job, &url, "/x", NULL, NULL) == PS_ERR_UNSUPPORTED);
}

static void test_begin_step_ok(void) {
    static const char *RESPONSE = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                                  "Content-Length: 2\r\n\r\n{}";
    ps_mock_server server;
    char base[64];
    ps_url url;
    ps_http_async job = {.fd = -1};
    ps_http_response response;
    ps_http_timeouts timeouts = {500, 500, 500, 1000};
    PS_CHECK(ps_mock_start(&server, RESPONSE, strlen(RESPONSE), 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_url_parse(base, &url) == PS_OK);
    PS_CHECK(ps_http_async_begin(&job, &url, "/server/info", "secret", &timeouts) == PS_OK);
    PS_CHECK(ps_http_async_active(&job));
    PS_CHECK(ps_http_async_events(&job) == POLLOUT);
    PS_CHECK(ps_http_async_deadline(&job) > ps_now_ms());
    PS_CHECK(ps_http_async_error(&job) == PS_OK);
    PS_CHECK(test_http_run_job(&job, &response, 1000) == PS_OK);
    PS_CHECK(!ps_http_async_active(&job));
    PS_CHECK(ps_http_async_error(&job) == PS_OK);
    PS_CHECK(ps_http_async_events(&job) == 0);
    PS_CHECK(ps_http_async_deadline(&job) == 0);
    PS_CHECK(response.status == 200);
    PS_CHECK(response.body_length == 2);
    PS_CHECK(strcmp(response.body, "{}") == 0);
    PS_CHECK(strcmp(response.content_type, "application/json") == 0);
    ps_mock_stop(&server);
}

static void test_chunked_shared_response(void) {
    static const char first[] =
        "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nContent-Type: text/plain\r\n\r\n"
        "3\r\none\r\n3;ext=val";
    static const char last[] = "ue\r\ntwo\r\n0\r\nX-Trailer: yes\r\n\r\n";
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, pair) != 0) {
        PS_CHECK(false);
        return;
    }
    ps_http_async job = {
        .fd = pair[0],
        .state = PS_HTTP_ASYNC_RECEIVING,
        .deadline_ms = ps_now_ms() + 1000,
    };
    ps_http_response response;
    PS_CHECK(write(pair[1], first, sizeof(first) - 1) == (ssize_t)(sizeof(first) - 1));
    PS_CHECK(!ps_http_async_step(&job, &response));
    memset(&response, 0x5a, sizeof(response));
    PS_CHECK(write(pair[1], last, sizeof(last) - 1) == (ssize_t)(sizeof(last) - 1));
    PS_CHECK(ps_http_async_step(&job, &response));
    PS_CHECK(ps_http_async_error(&job) == PS_OK);
    PS_CHECK(response.status == 200);
    PS_CHECK(strcmp(response.content_type, "text/plain") == 0);
    PS_CHECK(response.body_length == 6);
    PS_CHECK(strcmp(response.body, "onetwo") == 0);
    ps_http_async_abort(&job);
    close(pair[1]);
}

static void test_reset_and_reuse(void) {
    static const char *RESPONSE_ONE = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\n{}";
    static const char *RESPONSE_TWO = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok";
    ps_http_async job = {.fd = -1};
    ps_http_response response;
    ps_http_timeouts timeouts = {500, 500, 500, 1000};
    ps_mock_server server;
    ps_url url;
    char base[64];
    memset(&job, 0x5A, sizeof(job));
    job.request[0] = 'Q';
    job.raw[0] = 'R';
    ps_http_async_reset(&job);
    PS_CHECK(job.fd == -1);
    PS_CHECK(job.state == PS_HTTP_ASYNC_IDLE);
    PS_CHECK(job.error == PS_OK);
    PS_CHECK(job.deadline_ms == 0);
    PS_CHECK(job.request_length == 0);
    PS_CHECK(job.request_sent == 0);
    PS_CHECK(job.raw_length == 0);
    PS_CHECK(job.header_length == 0);
    PS_CHECK(!job.header_ready);
    PS_CHECK(!job.chunked);
    PS_CHECK(job.tls.fd == -1);
    PS_CHECK(!job.tls.active);
    PS_CHECK(job.request[0] == '\0');
    PS_CHECK(job.raw[0] == 'R');
    PS_CHECK(ps_mock_start(&server, RESPONSE_ONE, strlen(RESPONSE_ONE), 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_url_parse(base, &url) == PS_OK);
    memset(&response, 0x5A, sizeof(response));
    strcpy(response.content_type, "stale/type");
    PS_CHECK(ps_http_async_begin(&job, &url, "/one", NULL, &timeouts) == PS_OK);
    PS_CHECK(test_http_run_job(&job, &response, 1000) == PS_OK);
    PS_CHECK(response.status == 200);
    PS_CHECK(response.content_type[0] == '\0');
    PS_CHECK(response.body_length == 2);
    PS_CHECK(strcmp(response.body, "{}") == 0);
    ps_mock_stop(&server);
    PS_CHECK(ps_mock_start(&server, RESPONSE_TWO, strlen(RESPONSE_TWO), 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_url_parse(base, &url) == PS_OK);
    PS_CHECK(ps_http_async_begin(&job, &url, "/two", NULL, &timeouts) == PS_OK);
    PS_CHECK(test_http_run_job(&job, &response, 1000) == PS_OK);
    PS_CHECK(response.status == 200);
    PS_CHECK(response.content_type[0] == '\0');
    PS_CHECK(response.body_length == 2);
    PS_CHECK(strcmp(response.body, "ok") == 0);
    ps_mock_stop(&server);
}

static void test_chunked_incremental(void) {
    static const char *RESPONSE = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"
                                  "4\r\nWiki\r\n5\r\npedia\r\n0\r\n\r\n";
    ps_http_response response;
    PS_CHECK(test_http_execute(RESPONSE, strlen(RESPONSE), 0, 3, NULL, &response) == PS_OK);
    PS_CHECK(response.body_length == 9);
    PS_CHECK(strcmp(response.body, "Wikipedia") == 0);
}

static void test_eof_framing(void) {
    static const char EOF_BODY[] = "HTTP/1.1 200 OK\r\n\r\nabcdef";
    static const char TRUNCATED[] = "HTTP/1.1 200 OK\r\nContent-Length: 8\r\n\r\nabc";
    static const char TRUNCATED_CHUNK[] =
        "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nabc";
    static const char TRAILERS[] = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"
                                   "3\r\nabc\r\n0\r\nX-Test: done\r\n\r\n";
    ps_http_response response;
    PS_CHECK(test_http_execute(EOF_BODY, sizeof(EOF_BODY) - 1, 0, 3, NULL, &response) == PS_OK);
    PS_CHECK(response.body_length == 6 && strcmp(response.body, "abcdef") == 0);
    PS_CHECK(test_http_execute(TRUNCATED, sizeof(TRUNCATED) - 1, 0, 3, NULL, &response) ==
             PS_ERR_IO);
    PS_CHECK(test_http_execute(TRUNCATED_CHUNK, sizeof(TRUNCATED_CHUNK) - 1, 0, 3, NULL,
                               &response) == PS_ERR_IO);
    PS_CHECK(test_http_execute(TRAILERS, sizeof(TRAILERS) - 1, 0, 3, NULL, &response) == PS_OK);
    PS_CHECK(response.body_length == 3 && strcmp(response.body, "abc") == 0);
}

static void test_shared_response(void) {
    static const char headers[] = "HTTP/1.1 206 Partial Content\r\nContent-Type: text/plain\r\n"
                                  "Content-Length: 4\r\n\r\nab";
    static const char second[] = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                                 "Content-Length: 2\r\n\r\n{}";
    ps_http_async first;
    ps_http_response response;
    int pair[2];

    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, pair) != 0) {
        PS_CHECK(false);
        return;
    }
    ps_http_async_reset(&first);
    first.fd = pair[0];
    first.state = PS_HTTP_ASYNC_RECEIVING;
    first.deadline_ms = ps_now_ms() + 2000;
    PS_CHECK(write(pair[1], headers, sizeof(headers) - 1) == (ssize_t)(sizeof(headers) - 1));
    PS_CHECK(!ps_http_async_step(&first, &response));
    PS_CHECK(first.header_ready);

    PS_CHECK(test_http_execute(second, sizeof(second) - 1, 0, 0, NULL, &response) == PS_OK);
    PS_CHECK(response.status == 200 && strcmp(response.body, "{}") == 0);
    PS_CHECK(write(pair[1], "cd", 2) == 2);
    PS_CHECK(ps_http_async_step(&first, &response));
    PS_CHECK(ps_http_async_error(&first) == PS_OK);
    PS_CHECK(response.status == 206 && response.has_content_length && response.content_length == 4);
    PS_CHECK(strcmp(response.content_type, "text/plain") == 0);
    PS_CHECK(response.body_length == 4 && strcmp(response.body, "abcd") == 0);
    ps_http_async_abort(&first);
    close(pair[1]);
}

static void test_abort_closes_job(void) {
    struct sockaddr_in address;
    socklen_t address_length = sizeof(address);
    int listener;
    ps_url url;
    ps_http_async job = {.fd = -1};
    char base[64];
    listener = socket(AF_INET, SOCK_STREAM, 0);
    PS_CHECK(listener >= 0);
    if (listener < 0) {
        return;
    }
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    PS_CHECK(bind(listener, (struct sockaddr *)&address, sizeof(address)) == 0);
    PS_CHECK(listen(listener, 1) == 0);
    PS_CHECK(getsockname(listener, (struct sockaddr *)&address, &address_length) == 0);
    snprintf(base, sizeof(base), "http://127.0.0.1:%u", (unsigned)ntohs(address.sin_port));
    PS_CHECK(ps_url_parse(base, &url) == PS_OK);
    PS_CHECK(ps_http_async_begin(&job, &url, "/x", NULL, NULL) == PS_OK);
    PS_CHECK(ps_http_async_active(&job));
    PS_CHECK(job.fd >= 0);
    ps_http_async_abort(&job);
    PS_CHECK(!ps_http_async_active(&job));
    PS_CHECK(job.fd == -1);
    PS_CHECK(ps_http_async_error(&job) == PS_OK);
    PS_CHECK(ps_http_async_events(&job) == 0);
    PS_CHECK(ps_http_async_deadline(&job) == 0);
    close(listener);
}

static void test_deadline_timeout(void) {
    static const char *RESPONSE = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\n{}";
    ps_http_timeouts timeouts = {500, 500, 500, 30};
    ps_http_response response;
    PS_CHECK(test_http_execute(RESPONSE, strlen(RESPONSE), 80, 0, &timeouts, &response) ==
             PS_ERR_TIMEOUT);
}

static void test_connection_failure(void) {
    struct sockaddr_in address;
    socklen_t address_length = sizeof(address);
    char base[64];
    ps_url url;
    ps_http_async job = {.fd = -1};
    ps_http_response response;
    ps_http_timeouts timeouts = {200, 200, 200, 500};
    ps_err_t error;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    PS_CHECK(fd >= 0);
    if (fd < 0) {
        return;
    }
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    PS_CHECK(bind(fd, (struct sockaddr *)&address, sizeof(address)) == 0);
    PS_CHECK(getsockname(fd, (struct sockaddr *)&address, &address_length) == 0);
    close(fd);
    snprintf(base, sizeof(base), "http://127.0.0.1:%u", (unsigned)ntohs(address.sin_port));
    PS_CHECK(ps_url_parse(base, &url) == PS_OK);
    error = ps_http_async_begin(&job, &url, "/x", NULL, &timeouts);
    if (error == PS_OK) {
        error = test_http_run_job(&job, &response, 500);
    }
    PS_CHECK(error == PS_ERR_IO);
    PS_CHECK(!ps_http_async_active(&job));
}

static bool make_receiving_job(ps_http_async *job, int pair[2]) {
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, pair) != 0) {
        return false;
    }
    ps_http_async_reset(job);
    job->fd = pair[0];
    job->state = PS_HTTP_ASYNC_RECEIVING;
    job->deadline_ms = ps_now_ms() + 1000;
    return true;
}

static ps_err_t ignore_prefix(const ps_http_response *response, const char *buffer, size_t length,
                              void *ctx) {
    (void)response;
    (void)buffer;
    (void)length;
    (void)ctx;
    return PS_OK;
}

static void test_step_wrapper_validation(void) {
    ps_http_async job;
    ps_http_response response;
    char buffer[PS_HTTP_MAX_HEADER + 64];
    const char *body = (const char *)1;
    int pair[2] = {-1, -1};
    PS_CHECK(make_receiving_job(&job, pair));
    PS_CHECK(ps_http_async_step_buffered(&job, &response, buffer, sizeof(buffer), NULL));
    PS_CHECK(ps_http_async_error(&job) == PS_ERR_INVALID);
    PS_CHECK(!ps_http_async_active(&job));
    close(pair[1]);

    PS_CHECK(make_receiving_job(&job, pair));
    body = (const char *)1;
    PS_CHECK(ps_http_async_step_buffered(&job, NULL, buffer, sizeof(buffer), &body));
    PS_CHECK(body == NULL);
    PS_CHECK(ps_http_async_error(&job) == PS_ERR_INVALID);
    PS_CHECK(!ps_http_async_active(&job));
    close(pair[1]);

    PS_CHECK(make_receiving_job(&job, pair));
    PS_CHECK(ps_http_async_step_buffered(&job, &response, NULL, sizeof(buffer), &body));
    PS_CHECK(body == NULL);
    PS_CHECK(ps_http_async_error(&job) == PS_ERR_INVALID);
    close(pair[1]);

    PS_CHECK(make_receiving_job(&job, pair));
    PS_CHECK(ps_http_async_step_buffered(&job, &response, buffer, PS_HTTP_MAX_HEADER + 2u, &body));
    PS_CHECK(ps_http_async_error(&job) == PS_ERR_INVALID);
    close(pair[1]);

    PS_CHECK(make_receiving_job(&job, pair));
    PS_CHECK(ps_http_async_step_prefix(&job, NULL, buffer, sizeof(buffer), ignore_prefix, NULL));
    PS_CHECK(ps_http_async_error(&job) == PS_ERR_INVALID);
    close(pair[1]);

    PS_CHECK(make_receiving_job(&job, pair));
    PS_CHECK(ps_http_async_step_prefix(&job, &response, buffer, sizeof(buffer), NULL, NULL));
    PS_CHECK(ps_http_async_error(&job) == PS_ERR_INVALID);
    close(pair[1]);
}

static void test_zeroed_abort_preserves_stdin(void) {
    int before = fcntl(STDIN_FILENO, F_GETFD);
    ps_http_async job;
    memset(&job, 0, sizeof(job));
    ps_http_async_abort(&job);
    PS_CHECK(fcntl(STDIN_FILENO, F_GETFD) == before);
    PS_CHECK(job.fd == -1);
    PS_CHECK(job.state == PS_HTTP_ASYNC_IDLE);
}

int main(void) {
    test_tls_unavailable();
    test_begin_step_ok();
    test_reset_and_reuse();
    test_chunked_shared_response();
    test_chunked_incremental();
    test_eof_framing();
    test_shared_response();
    test_begin_validation();
    test_abort_closes_job();
    test_deadline_timeout();
    test_connection_failure();
    test_oversized_and_status_errors();
    test_post_request_format();
    test_header_safety();
    test_step_wrapper_validation();
    test_zeroed_abort_preserves_stdin();
    return ps_test_report("http_async");
}

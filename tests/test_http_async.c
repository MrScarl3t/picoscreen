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

static ps_err_t run_job(ps_http_async *job, ps_http_response *response, uint32_t max_ms) {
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

static ps_err_t execute_http(const char *raw, size_t raw_length, uint32_t delay_ms,
                             size_t chunk_size, const ps_http_timeouts *timeouts,
                             ps_http_response *response) {
    ps_mock_server server;
    char base[64];
    ps_url url;
    ps_http_async job;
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
        error = run_job(&job, response, 1000);
    }
    ps_mock_stop(&server);
    return error;
}

static void test_tls_unavailable(void) {
    ps_url url;
    ps_http_async job;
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
    ps_http_async job;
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
    PS_CHECK(run_job(&job, &response, 1000) == PS_OK);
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

static void test_reset_and_reuse(void) {
    static const char *RESPONSE_ONE = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\n{}";
    static const char *RESPONSE_TWO = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok";
    ps_http_async job;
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
    PS_CHECK(job.request[0] == 'Q');
    PS_CHECK(job.raw[0] == 'R');
    PS_CHECK(ps_mock_start(&server, RESPONSE_ONE, strlen(RESPONSE_ONE), 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_url_parse(base, &url) == PS_OK);
    memset(&response, 0x5A, sizeof(response));
    strcpy(response.content_type, "stale/type");
    PS_CHECK(ps_http_async_begin(&job, &url, "/one", NULL, &timeouts) == PS_OK);
    PS_CHECK(run_job(&job, &response, 1000) == PS_OK);
    PS_CHECK(response.status == 200);
    PS_CHECK(response.content_type[0] == '\0');
    PS_CHECK(response.body_length == 2);
    PS_CHECK(strcmp(response.body, "{}") == 0);
    ps_mock_stop(&server);
    PS_CHECK(ps_mock_start(&server, RESPONSE_TWO, strlen(RESPONSE_TWO), 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_url_parse(base, &url) == PS_OK);
    PS_CHECK(ps_http_async_begin(&job, &url, "/two", NULL, &timeouts) == PS_OK);
    PS_CHECK(run_job(&job, &response, 1000) == PS_OK);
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
    PS_CHECK(execute_http(RESPONSE, strlen(RESPONSE), 0, 3, NULL, &response) == PS_OK);
    PS_CHECK(response.body_length == 9);
    PS_CHECK(strcmp(response.body, "Wikipedia") == 0);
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

    PS_CHECK(execute_http(second, sizeof(second) - 1, 0, 0, NULL, &response) == PS_OK);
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

static void test_begin_validation(void) {
    ps_url url;
    ps_http_async job;
    char long_token[PS_HTTP_MAX_TOKEN + 1];
    PS_CHECK(ps_url_parse("http://127.0.0.1:1", &url) == PS_OK);
    PS_CHECK(ps_http_async_begin(NULL, &url, "/x", NULL, NULL) == PS_ERR_INVALID);
    PS_CHECK(ps_http_async_begin(&job, NULL, "/x", NULL, NULL) == PS_ERR_INVALID);
    PS_CHECK(ps_http_async_begin(&job, &url, NULL, NULL, NULL) == PS_ERR_INVALID);
    PS_CHECK(ps_http_async_begin(&job, &url, "relative", NULL, NULL) == PS_ERR_INVALID);
    PS_CHECK(ps_http_async_begin(&job, &url, "/bad\r\nX: y", NULL, NULL) == PS_ERR_INVALID);
    PS_CHECK(ps_http_async_begin(&job, &url, "/ok", "bad\r\nX: y", NULL) == PS_ERR_INVALID);
    memset(long_token, 'a', sizeof(long_token));
    long_token[PS_HTTP_MAX_TOKEN] = '\0';
    PS_CHECK(ps_http_async_begin(&job, &url, "/ok", long_token, NULL) == PS_ERR_INVALID);
}

static void test_abort_closes_job(void) {
    struct sockaddr_in address;
    socklen_t address_length = sizeof(address);
    int listener;
    ps_url url;
    ps_http_async job;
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
    PS_CHECK(execute_http(RESPONSE, strlen(RESPONSE), 80, 0, &timeouts, &response) ==
             PS_ERR_TIMEOUT);
}

static void test_connection_failure(void) {
    struct sockaddr_in address;
    socklen_t address_length = sizeof(address);
    char base[64];
    ps_url url;
    ps_http_async job;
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
        error = run_job(&job, &response, 500);
    }
    PS_CHECK(error == PS_ERR_IO);
    PS_CHECK(!ps_http_async_active(&job));
}

static void test_oversized_and_status_errors(void) {
    static const char *OVERSIZED = "HTTP/1.1 200 OK\r\nContent-Length: 32769\r\n\r\n";
    static const char *NOT_FOUND = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n";
    static const char *UNAUTHORIZED = "HTTP/1.1 401 Unauthorized\r\nContent-Length: 0\r\n\r\n";
    ps_http_response response;
    PS_CHECK(execute_http(OVERSIZED, strlen(OVERSIZED), 0, 0, NULL, &response) == PS_ERR_TOO_LARGE);
    PS_CHECK(execute_http(NOT_FOUND, strlen(NOT_FOUND), 0, 0, NULL, &response) == PS_ERR_HTTP);
    PS_CHECK(execute_http(UNAUTHORIZED, strlen(UNAUTHORIZED), 0, 0, NULL, &response) ==
             PS_ERR_AUTH);
}

typedef struct capture_server {
    int listen_fd;
    char request[1024];
    size_t used;
} capture_server;

static void capture_serve(capture_server *server) {
    static const char *RESPONSE = "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                                  "Content-Length: 2\r\n\r\n[]";
    int client = accept(server->listen_fd, NULL, NULL);
    size_t header_end = 0;
    size_t content_length = 0;
    if (client < 0) {
        close(server->listen_fd);
        return;
    }
    while (server->used + 1 < sizeof(server->request)) {
        ssize_t received = recv(client, server->request + server->used,
                                sizeof(server->request) - 1 - server->used, 0);
        if (received <= 0)
            break;
        server->used += (size_t)received;
        server->request[server->used] = '\0';
        if (header_end == 0) {
            const char *end = strstr(server->request, "\r\n\r\n");
            if (end != NULL) {
                const char *len = strstr(server->request, "Content-Length:");
                header_end = (size_t)(end - server->request) + 4;
                if (len != NULL && len < end)
                    content_length = (size_t)atoi(len + 15);
            }
        }
        if (header_end != 0 && server->used >= header_end + content_length)
            break;
    }
    send(client, RESPONSE, strlen(RESPONSE), MSG_NOSIGNAL);
    close(client);
    close(server->listen_fd);
}

static void *capture_thread(void *data) {
    capture_serve((capture_server *)data);
    return NULL;
}

static void test_post_request_format(void) {
    static const char *BODY = "{\"request_method\":\"GET\",\"path\":\"/v1/spool\"}";
    static const char *PREFIX = "POST /server/spoolman/proxy HTTP/1.1\r\n";
    struct sockaddr_in address;
    socklen_t address_length = sizeof(address);
    char base[64];
    capture_server server;
    pthread_t thread;
    ps_url url;
    ps_http_async job;
    ps_http_response response;
    memset(&server, 0, sizeof(server));
    server.listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    PS_CHECK(server.listen_fd >= 0);
    if (server.listen_fd < 0)
        return;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    PS_CHECK(bind(server.listen_fd, (struct sockaddr *)&address, sizeof(address)) == 0);
    PS_CHECK(listen(server.listen_fd, 1) == 0);
    PS_CHECK(getsockname(server.listen_fd, (struct sockaddr *)&address, &address_length) == 0);
    snprintf(base, sizeof(base), "http://127.0.0.1:%u", (unsigned)ntohs(address.sin_port));
    PS_CHECK(ps_url_parse(base, &url) == PS_OK);
    PS_CHECK(pthread_create(&thread, NULL, capture_thread, &server) == 0);
    PS_CHECK(ps_http_async_begin_post(&job, &url, "/server/spoolman/proxy", "application/json",
                                      BODY, strlen(BODY), "tok", NULL) == PS_OK);
    PS_CHECK(run_job(&job, &response, 1000) == PS_OK);
    pthread_join(thread, NULL);
    PS_CHECK(strncmp(server.request, PREFIX, strlen(PREFIX)) == 0);
    PS_CHECK(strstr(server.request, "Content-Type: application/json\r\n") != NULL);
    PS_CHECK(strstr(server.request, "Authorization: Bearer tok\r\n") != NULL);
    PS_CHECK(strstr(server.request, BODY) != NULL);
    PS_CHECK(strcmp(response.body, "[]") == 0);
    PS_CHECK(ps_http_async_begin_post(&job, &url, "/x", "application/json", "{}", 3, NULL, NULL) ==
             PS_ERR_INVALID);
}

static void test_header_safety(void) {
    static const char *BAD_STATUS = "HTTP/1.1 XYZ Bad\r\n\r\n";
    static const char *BAD_LENGTH = "HTTP/1.1 200 OK\r\nContent-Length: nope\r\n\r\n";
    char long_line[512];
    int used = snprintf(long_line, sizeof(long_line), "HTTP/1.1 200 OK\r\nX-Long: ");
    ps_http_response response;
    memset(long_line + used, 'a', 300);
    used += 300;
    used += snprintf(long_line + used, sizeof(long_line) - (size_t)used,
                     "\r\nContent-Length: 0\r\n\r\n");
    PS_CHECK(execute_http("HTTP/1.1 200", 12, 0, 0, NULL, &response) == PS_ERR_PROTOCOL);
    PS_CHECK(execute_http(BAD_STATUS, strlen(BAD_STATUS), 0, 0, NULL, &response) ==
             PS_ERR_PROTOCOL);
    PS_CHECK(execute_http(BAD_LENGTH, strlen(BAD_LENGTH), 0, 0, NULL, &response) ==
             PS_ERR_PROTOCOL);
    PS_CHECK(execute_http(long_line, (size_t)used, 0, 0, NULL, &response) == PS_ERR_PROTOCOL);
}

int main(void) {
    test_tls_unavailable();
    test_begin_step_ok();
    test_reset_and_reuse();
    test_chunked_incremental();
    test_shared_response();
    test_begin_validation();
    test_abort_closes_job();
    test_deadline_timeout();
    test_connection_failure();
    test_oversized_and_status_errors();
    test_post_request_format();
    test_header_safety();
    return ps_test_report("http_async");
}

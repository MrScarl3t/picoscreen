#include <stdio.h>
#include <string.h>

#include "net/ps_addr.h"
#include "net/ps_http.h"
#include "net/ps_http_internal.h"
#include "net/ps_tls.h"
#include "net/ps_url.h"
#include "ps_build_config.h"
#include "ps_test_util.h"

static void test_url(void) {
    ps_url url;
    PS_CHECK(ps_url_parse("http://127.0.0.1:7125", &url) == PS_OK);
    PS_CHECK(strcmp(url.host, "127.0.0.1") == 0);
    PS_CHECK(url.port == 7125);
    PS_CHECK(!url.tls);
    PS_CHECK(ps_url_parse("http://localhost", &url) == PS_OK);
    PS_CHECK(url.port == 80);
    PS_CHECK(!url.tls);
#if PS_TIER_ALLOWS_TLS
    PS_CHECK(ps_url_parse("https://127.0.0.1:7125", &url) == PS_OK);
    PS_CHECK(strcmp(url.host, "127.0.0.1") == 0);
    PS_CHECK(url.port == 7125);
    PS_CHECK(url.tls);
    PS_CHECK(ps_url_parse("https://localhost", &url) == PS_OK);
    PS_CHECK(url.port == 443);
    PS_CHECK(url.tls);
#else
    PS_CHECK(ps_url_parse("https://127.0.0.1:7125", &url) == PS_ERR_UNSUPPORTED);
#endif
    PS_CHECK(ps_url_parse("http://example.invalid:7125", &url) == PS_ERR_UNSUPPORTED);
    PS_CHECK(ps_url_parse("http://127.0.0.1:0", &url) == PS_ERR_INVALID);
    PS_CHECK(ps_url_parse("http://127.0.0.1:70000", &url) == PS_ERR_INVALID);
    {
        ps_err_t path_error = ps_url_parse("http://127.0.0.1:7125/moonraker", &url);
        if (path_error != PS_ERR_UNSUPPORTED) {
            fprintf(stderr, "path parse returned %d\n", (int)path_error);
        }
        PS_CHECK(path_error == PS_ERR_UNSUPPORTED);
    }
}

static void test_addr(void) {
    PS_CHECK(ps_addr_literal_valid("192.0.2.2", true));
    PS_CHECK(ps_addr_literal_valid("192.0.2.2", false));
    PS_CHECK(ps_addr_literal_valid("192.0.2.2/24", true));
    PS_CHECK(!ps_addr_literal_valid("192.0.2.2/24", false));
    PS_CHECK(!ps_addr_literal_valid("192.0.2.2/33", true));
    PS_CHECK(!ps_addr_literal_valid("192.0.2.2/", true));
    PS_CHECK(!ps_addr_literal_valid("/24", true));
    PS_CHECK(!ps_addr_literal_valid("300.0.2.53", true));
    PS_CHECK(ps_addr_literal_valid("2001:db8::1", true));
    PS_CHECK(ps_addr_literal_valid("2001:db8::1", false));
    PS_CHECK(ps_addr_literal_valid("2001:db8::1/64", true));
    PS_CHECK(!ps_addr_literal_valid("2001:db8::1/64", false));
    PS_CHECK(!ps_addr_literal_valid("2001:db8::1/129", true));
    PS_CHECK(!ps_addr_literal_valid("2001:db8::zz", true));
    PS_CHECK(!ps_addr_literal_valid(NULL, true));
}

static void test_tls_unavailable(void) {
    if (ps_tls_available()) {
        return;
    }
    {
        ps_url url;
        ps_http_response response;
        memset(&url, 0, sizeof(url));
        snprintf(url.host, sizeof(url.host), "127.0.0.1");
        url.port = 1;
        url.tls = true;
        PS_CHECK(ps_http_get(&url, "/server/info", NULL, NULL, &response) == PS_ERR_UNSUPPORTED);
    }
#if !PS_TIER_ALLOWS_TLS
    {
        ps_url url;
        PS_CHECK(ps_url_parse("https://127.0.0.1:7125", &url) == PS_ERR_UNSUPPORTED);
    }
#endif
}

static void test_success(void) {
    const char *body = "{\"ok\":true}";
    char response[512];
    int length;
    ps_mock_server server;
    ps_url url;
    ps_http_response received;
    char base[64];
    length = snprintf(response, sizeof(response),
                      "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: "
                      "%zu\r\n\r\n%s",
                      strlen(body), body);
    PS_CHECK(length > 0 && (size_t)length < sizeof(response));
    PS_CHECK(ps_mock_start(&server, response, (size_t)length, 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_url_parse(base, &url) == PS_OK);
    PS_CHECK(ps_http_get(&url, "/server/info", NULL, NULL, &received) == PS_OK);
    PS_CHECK(received.status == 200);
    PS_CHECK(received.body_length == strlen(body));
    PS_CHECK(strcmp(received.body, body) == 0);
    PS_CHECK(strcmp(received.content_type, "application/json") == 0);
    PS_CHECK(received.has_content_length);
    ps_mock_stop(&server);
}

static void test_chunked_and_fragmentation(void) {
    const char *response = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"
                           "4;source=test\r\n{\"ok\r\n7\r\n\":true}\r\n0\r\nX-Trace: done\r\n\r\n";
    ps_mock_server server;
    ps_url url;
    ps_http_response received;
    char base[64];
    PS_CHECK(ps_mock_start(&server, response, strlen(response), 0, 5) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_url_parse(base, &url) == PS_OK);
    PS_CHECK(ps_http_get(&url, "/server/info", NULL, NULL, &received) == PS_OK);
    PS_CHECK(strcmp(received.body, "{\"ok\":true}") == 0);
    PS_CHECK(received.body_length == 11);
    ps_mock_stop(&server);
}

static void test_response_reset_and_reuse(void) {
    const char *body = "new";
    char raw[256];
    int length;
    ps_mock_server server;
    ps_url url;
    ps_http_response response;
    char base[64];
    memset(&response, 0x5A, sizeof(response));
    response.status = 418;
    response.has_content_length = true;
    response.content_length = 9;
    response.body_length = 3;
    strcpy(response.content_type, "text/plain");
    strcpy(response.body, "old-body");
    ps_http_response_reset(&response);
    PS_CHECK(response.status == 0);
    PS_CHECK(!response.has_content_length);
    PS_CHECK(response.content_length == 0);
    PS_CHECK(response.body_length == 0);
    PS_CHECK(response.content_type[0] == '\0');
    PS_CHECK(response.body[0] == '\0');
    length = snprintf(raw, sizeof(raw), "HTTP/1.1 200 OK\r\nContent-Length: %zu\r\n\r\n%s",
                      strlen(body), body);
    PS_CHECK(length > 0 && (size_t)length < sizeof(raw));
    PS_CHECK(ps_mock_start(&server, raw, (size_t)length, 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_url_parse(base, &url) == PS_OK);
    strcpy(response.content_type, "stale/type");
    strcpy(response.body, "stale-body");
    PS_CHECK(ps_http_get(&url, "/server/info", NULL, NULL, &response) == PS_OK);
    PS_CHECK(response.status == 200);
    PS_CHECK(response.content_type[0] == '\0');
    PS_CHECK(response.body_length == strlen(body));
    PS_CHECK(strcmp(response.body, body) == 0);
    ps_mock_stop(&server);
}

static void test_unterminated_chunked(void) {
    const char *response = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"
                           "4\r\n{\"ok\r\n";
    ps_mock_server server;
    ps_url url;
    ps_http_response received;
    char base[64];
    PS_CHECK(ps_mock_start(&server, response, strlen(response), 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_url_parse(base, &url) == PS_OK);
    PS_CHECK(ps_http_get(&url, "/server/info", NULL, NULL, &received) == PS_ERR_PROTOCOL);
    ps_mock_stop(&server);
}

static void test_zero_chunk_without_trailer(void) {
    const char *response = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"
                           "4\r\n{\"ok\r\n0\r\n";
    ps_mock_server server;
    ps_url url;
    ps_http_response received;
    char base[64];
    PS_CHECK(ps_mock_start(&server, response, strlen(response), 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_url_parse(base, &url) == PS_OK);
    PS_CHECK(ps_http_get(&url, "/server/info", NULL, NULL, &received) == PS_ERR_PROTOCOL);
    ps_mock_stop(&server);
}

static void test_bad_status_line(void) {
    const char *response = "NOT-HTTP 200 OK\r\nContent-Length: 2\r\n\r\n{}";
    ps_mock_server server;
    ps_url url;
    ps_http_response received;
    char base[64];
    PS_CHECK(ps_mock_start(&server, response, strlen(response), 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_url_parse(base, &url) == PS_OK);
    PS_CHECK(ps_http_get(&url, "/server/info", NULL, NULL, &received) == PS_ERR_PROTOCOL);
    ps_mock_stop(&server);
}

static void test_timeout(void) {
    const char *response = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\n{}";
    ps_mock_server server;
    ps_url url;
    ps_http_response received;
    ps_http_timeouts timeouts;
    char base[64];
    PS_CHECK(ps_mock_start(&server, response, strlen(response), 300, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_url_parse(base, &url) == PS_OK);
    ps_http_timeouts_default(&timeouts);
    timeouts.read_ms = 80;
    timeouts.total_ms = 400;
    PS_CHECK(ps_http_get(&url, "/server/info", NULL, &timeouts, &received) == PS_ERR_TIMEOUT);
    ps_mock_stop(&server);
}

static void test_oversized(void) {
    const char *response = "HTTP/1.1 200 OK\r\nContent-Length: 40000\r\n\r\n";
    ps_mock_server server;
    ps_url url;
    ps_http_response received;
    char base[64];
    PS_CHECK(ps_mock_start(&server, response, strlen(response), 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_url_parse(base, &url) == PS_OK);
    PS_CHECK(ps_http_get(&url, "/server/info", NULL, NULL, &received) == PS_ERR_TOO_LARGE);
    ps_mock_stop(&server);
}

static void test_disconnect(void) {
    const char *response = "HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\nabc";
    ps_mock_server server;
    ps_url url;
    ps_http_response received;
    char base[64];
    PS_CHECK(ps_mock_start(&server, response, strlen(response), 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_url_parse(base, &url) == PS_OK);
    PS_CHECK(ps_http_get(&url, "/server/info", NULL, NULL, &received) == PS_ERR_IO);
    ps_mock_stop(&server);
}

static void test_malformed_http(void) {
    const char *response = "NOT-HTTP\r\n\r\n";
    ps_mock_server server;
    ps_url url;
    ps_http_response received;
    char base[64];
    PS_CHECK(ps_mock_start(&server, response, strlen(response), 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_url_parse(base, &url) == PS_OK);
    PS_CHECK(ps_http_get(&url, "/server/info", NULL, NULL, &received) == PS_ERR_PROTOCOL);
    ps_mock_stop(&server);
}

static void test_truncated_headers(void) {
    static const char truncated[] = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n";
    static const char status_only[] = "HTTP/1.1 200 OK\r\n";
    static const char complete[] = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\n";
    static const char status_complete[] = "HTTP/1.1 200 OK\r\n\r\n";
    ps_http_response response;
    bool chunked = false;
    ps_http_response_reset(&response);
    PS_CHECK(ps_http_parse_headers(truncated, sizeof(truncated) - 1, &response, &chunked, 1024) ==
             PS_ERR_PROTOCOL);
    ps_http_response_reset(&response);
    PS_CHECK(ps_http_parse_headers(status_only, sizeof(status_only) - 1, &response, &chunked,
                                   1024) == PS_ERR_PROTOCOL);
    ps_http_response_reset(&response);
    PS_CHECK(ps_http_parse_headers(complete, sizeof(complete) - 1, &response, &chunked, 1024) ==
             PS_OK);
    PS_CHECK(response.status == 200 && response.content_length == 2);
    ps_http_response_reset(&response);
    PS_CHECK(ps_http_parse_headers(status_complete, sizeof(status_complete) - 1, &response,
                                   &chunked, 1024) == PS_OK);
    PS_CHECK(response.status == 200);
}

int main(void) {
    test_url();
    test_addr();
    test_truncated_headers();
    test_tls_unavailable();
    test_success();
    test_response_reset_and_reuse();
    test_chunked_and_fragmentation();
    test_unterminated_chunked();
    test_zero_chunk_without_trailer();
    test_bad_status_line();
    test_timeout();
    test_oversized();
    test_disconnect();
    test_malformed_http();
    return ps_test_report("http");
}

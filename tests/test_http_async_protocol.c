/* HTTP request formatting and response validation fixtures. */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "net/ps_http_async.h"
#include "net/ps_url.h"
#include "ps_test_util.h"
#include "test_http_async_internal.h"

void test_oversized_and_status_errors(void) {
    static const char *OVERSIZED = "HTTP/1.1 200 OK\r\nContent-Length: 32769\r\n\r\n";
    static const char *NOT_FOUND = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n";
    static const char *UNAUTHORIZED = "HTTP/1.1 401 Unauthorized\r\nContent-Length: 0\r\n\r\n";
    ps_http_response response;
    PS_CHECK(test_http_execute(OVERSIZED, strlen(OVERSIZED), 0, 0, NULL, &response) ==
             PS_ERR_TOO_LARGE);
    PS_CHECK(test_http_execute(NOT_FOUND, strlen(NOT_FOUND), 0, 0, NULL, &response) == PS_ERR_HTTP);
    PS_CHECK(test_http_execute(UNAUTHORIZED, strlen(UNAUTHORIZED), 0, 0, NULL, &response) ==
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

void test_post_request_format(void) {
    char body[650];
    static const char *PREFIX = "POST /server/spoolman/proxy HTTP/1.1\r\n";
    struct sockaddr_in address;
    socklen_t address_length = sizeof(address);
    char base[64];
    capture_server server;
    pthread_t thread;
    ps_url url;
    ps_http_async job = {.fd = -1};
    ps_http_response response;
    memset(body, 'a', sizeof(body));
    body[0] = '"';
    body[sizeof(body) - 1] = '"';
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
                                      body, sizeof(body), "tok", NULL) == PS_OK);
    PS_CHECK(ps_http_async_begin(&job, &url, "/other", NULL, NULL) == PS_ERR_BUSY);
    PS_CHECK(test_http_run_job(&job, &response, 1000) == PS_OK);
    pthread_join(thread, NULL);
    PS_CHECK(strncmp(server.request, PREFIX, strlen(PREFIX)) == 0);
    PS_CHECK(strstr(server.request, "Content-Type: application/json\r\n") != NULL);
    PS_CHECK(strstr(server.request, "Authorization: Bearer tok\r\n") != NULL);
    const char *payload = strstr(server.request, "\r\n\r\n");
    PS_CHECK(payload != NULL && memcmp(payload + 4, body, sizeof(body)) == 0);
    PS_CHECK(strcmp(response.body, "[]") == 0);
    PS_CHECK(ps_http_async_begin_post(&job, &url, "/x", "application/json", "{}", 3, NULL, NULL) ==
             PS_ERR_INVALID);
}

void test_header_safety(void) {
    static const char *BAD_STATUS = "HTTP/1.1 XYZ Bad\r\n\r\n";
    static const char *BAD_LENGTH = "HTTP/1.1 200 OK\r\nContent-Length: nope\r\n\r\n";
    char long_line[512];
    int used = snprintf(long_line, sizeof(long_line), "HTTP/1.1 200 OK\r\nX-Long: ");
    ps_http_response response;
    memset(long_line + used, 'a', 300);
    used += 300;
    used += snprintf(long_line + used, sizeof(long_line) - (size_t)used,
                     "\r\nContent-Length: 0\r\n\r\n");
    PS_CHECK(test_http_execute("HTTP/1.1 200", 12, 0, 0, NULL, &response) == PS_ERR_PROTOCOL);
    PS_CHECK(test_http_execute(BAD_STATUS, strlen(BAD_STATUS), 0, 0, NULL, &response) ==
             PS_ERR_PROTOCOL);
    PS_CHECK(test_http_execute(BAD_LENGTH, strlen(BAD_LENGTH), 0, 0, NULL, &response) ==
             PS_ERR_PROTOCOL);
    PS_CHECK(test_http_execute(long_line, (size_t)used, 0, 0, NULL, &response) == PS_OK);
}

void test_begin_validation(void) {
    ps_url url;
    ps_http_async job = {.fd = -1};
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

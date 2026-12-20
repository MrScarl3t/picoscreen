#include <arpa/inet.h>
#include <math.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "core/ps_intent.h"
#include "core/ps_snapshot.h"
#include "net/ps_json.h"
#include "net/ps_moonraker.h"
#include "net/ps_session_internal.h"
#include "net/ps_session_merge.h"
#include "ps_test_util.h"

#include "test_moonraker_internal.h"

bool read_json(const char *name, char *buffer, size_t capacity, size_t *length) {
    return ps_fixture_read(name, buffer, capacity, length);
}

bool merge_status_json(ps_session *session, const char *json, size_t length, int64_t now) {
    uint8_t arena[PS_JSON_ARENA_BYTES];
    ps_json_doc document;
    yyjson_val *root;
    yyjson_val *result;
    yyjson_val *status;
    if (ps_json_parse((char *)json, length, arena, sizeof(arena), &document) != PS_OK) {
        return false;
    }
    root = document.root;
    result = yyjson_obj_get(root, "result");
    status = yyjson_is_obj(result) ? yyjson_obj_get(result, "status") : NULL;
    if (!yyjson_is_obj(status)) {
        ps_json_release(&document);
        return false;
    }
    ps_session_merge_status(session, status, now);
    ps_json_release(&document);
    return true;
}

static void *capture_http_serve(void *context) {
    capture_http_server *server = context;
    int client = accept(server->listen_fd, NULL, NULL);
    size_t used = 0;
    if (client < 0) {
        close(server->listen_fd);
        return NULL;
    }
    while (used + 1 < sizeof(server->request)) {
        ssize_t received =
            recv(client, server->request + used, sizeof(server->request) - 1 - used, 0);
        if (received <= 0) {
            break;
        }
        used += (size_t)received;
        server->request[used] = '\0';
        if (strstr(server->request, "\r\n\r\n") != NULL) {
            break;
        }
    }
    (void)send(client, server->response, server->response_length, MSG_NOSIGNAL);
    close(client);
    close(server->listen_fd);
    return NULL;
}

bool capture_http_start(capture_http_server *server, const char *response, size_t response_length) {
    struct sockaddr_in address;
    socklen_t address_length = sizeof(address);
    memset(server, 0, sizeof(*server));
    server->listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server->listen_fd < 0) {
        return false;
    }
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;
    if (bind(server->listen_fd, (struct sockaddr *)&address, sizeof(address)) != 0 ||
        listen(server->listen_fd, 1) != 0 ||
        getsockname(server->listen_fd, (struct sockaddr *)&address, &address_length) != 0) {
        close(server->listen_fd);
        return false;
    }
    server->port = ntohs(address.sin_port);
    server->response = response;
    server->response_length = response_length;
    if (pthread_create(&server->thread, NULL, capture_http_serve, server) != 0) {
        close(server->listen_fd);
        return false;
    }
    server->started = true;
    return true;
}

void capture_http_stop(capture_http_server *server) {
    if (server != NULL && server->started) {
        pthread_join(server->thread, NULL);
        server->started = false;
    }
}

bool capture_snapshot_request(bool with_mesh, char *request_out, size_t capacity) {
    char json[PS_HTTP_MAX_BODY];
    char response[PS_HTTP_MAX_BODY + 256];
    char base[64];
    size_t length = 0;
    int response_length;
    capture_http_server server;
    ps_moonraker moonraker;
    if (!read_json("objects_query_m17.json", json, sizeof(json), &length)) {
        return false;
    }
    response_length = snprintf(response, sizeof(response),
                               "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                               "Content-Length: %zu\r\n\r\n%s",
                               length, json);
    if (response_length <= 0 || (size_t)response_length >= sizeof(response) ||
        !capture_http_start(&server, response, (size_t)response_length)) {
        return false;
    }
    snprintf(base, sizeof(base), "http://127.0.0.1:%u", (unsigned)server.port);
    ps_moonraker_init(&moonraker);
    if (ps_moonraker_configure(&moonraker, base, NULL, NULL) != PS_OK) {
        capture_http_stop(&server);
        return false;
    }
    if (with_mesh) {
        moonraker.capabilities.object_count = 1;
        snprintf(moonraker.capabilities.objects[0], sizeof(moonraker.capabilities.objects[0]), "%s",
                 "bed_mesh");
    }
    {
        ps_err_t error = ps_moonraker_fetch_snapshot(&moonraker);
        capture_http_stop(&server);
        if (error != PS_OK) {
            return false;
        }
    }
    snprintf(request_out, capacity, "%s", server.request);
    return true;
}

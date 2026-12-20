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

void test_live_telemetry(void) {
    static const char *PARTIAL =
        "{\"result\":{\"status\":{\"extruder\":{\"pressure_advance\":0.05}}}}";
    static const char *FALLBACK =
        "{\"result\":{\"status\":{\"extruder1\":{\"pressure_advance\":0.06}}}}";
    static const char *BAD_SCALARS =
        "{\"result\":{\"status\":{\"toolhead\":{\"max_accel\":2000000.0,"
        "\"max_velocity\":-1.0}}}}";
    char json[PS_HTTP_MAX_BODY];
    size_t length = 0;
    ps_session session;
    PS_CHECK(read_json("objects_query_m17.json", json, sizeof(json), &length));
    ps_session_init(&session);
    PS_CHECK(merge_status_json(&session, json, length, 100));
    PS_CHECK(session.snapshot.pressure_advance_valid);
    PS_CHECK(fabsf(session.snapshot.pressure_advance - 0.045f) < 0.0001f);
    PS_CHECK(session.snapshot.max_accel_valid);
    PS_CHECK(fabsf(session.snapshot.max_accel - 3000.0f) < 0.01f);
    PS_CHECK(session.snapshot.max_velocity_valid);
    PS_CHECK(fabsf(session.snapshot.max_velocity - 200.0f) < 0.01f);
    PS_CHECK(session.snapshot.mesh_valid);
    PS_CHECK(session.snapshot.mesh_rows == 4);
    PS_CHECK(session.snapshot.mesh_cols == 4);
    PS_CHECK(strcmp(session.snapshot.mesh_profile, "default") == 0);
    PS_CHECK(fabsf(session.snapshot.mesh[0][0] - 0.02f) < 0.001f);
    PS_CHECK(fabsf(session.snapshot.mesh[3][3] + 0.04f) < 0.001f);

    PS_CHECK(merge_status_json(&session, PARTIAL, strlen(PARTIAL), 200));
    PS_CHECK(session.snapshot.pressure_advance_valid);
    PS_CHECK(fabsf(session.snapshot.pressure_advance - 0.05f) < 0.0001f);
    PS_CHECK(session.snapshot.mesh_valid);
    PS_CHECK(session.snapshot.mesh_rows == 4);
    PS_CHECK(session.snapshot.mesh_cols == 4);
    PS_CHECK(strcmp(session.snapshot.mesh_profile, "default") == 0);

    PS_CHECK(merge_status_json(&session, FALLBACK, strlen(FALLBACK), 300));
    PS_CHECK(session.snapshot.pressure_advance_valid);
    PS_CHECK(fabsf(session.snapshot.pressure_advance - 0.06f) < 0.0001f);

    PS_CHECK(merge_status_json(&session, BAD_SCALARS, strlen(BAD_SCALARS), 400));
    PS_CHECK(!session.snapshot.max_accel_valid);
    PS_CHECK(!session.snapshot.max_velocity_valid);
}

void test_bed_mesh_validation(void) {
    static const char VALID_MESH[] =
        "{\"result\":{\"status\":{\"bed_mesh\":{\"profile_name\":\"p\","
        "\"probed_matrix\":[[0.1,0.2],[0.3,0.4]]}}}}";
    static const char MALFORMED_MESH[] =
        "{\"result\":{\"status\":{\"bed_mesh\":{\"profile_name\":null,"
        "\"probed_matrix\":[[0.0,0.1],[0.2]]}}}}";
    static const char OVERSIZED_MESH[] =
        "{\"result\":{\"status\":{\"bed_mesh\":{\"profile_name\":\"too_big\","
        "\"probed_matrix\":[[0,0,0,0,0,0,0,0,0,0],[0,0,0,0,0,0,0,0,0,0]]}}}}";
    static const char RANGE_MESH[] =
        "{\"result\":{\"status\":{\"bed_mesh\":{\"profile_name\":\"range\","
        "\"probed_matrix\":[[0.0,51.0],[0.0,0.0]]}}}}";
    ps_session session;
    ps_session_init(&session);

    PS_CHECK(merge_status_json(&session, VALID_MESH, strlen(VALID_MESH), 100));
    PS_CHECK(session.snapshot.mesh_valid);
    PS_CHECK(session.snapshot.mesh_rows == 2);
    PS_CHECK(session.snapshot.mesh_cols == 2);
    PS_CHECK(strcmp(session.snapshot.mesh_profile, "p") == 0);
    PS_CHECK(fabsf(session.snapshot.mesh[1][1] - 0.4f) < 0.001f);
    static const char PARTIAL_MESH[] =
        "{\"result\":{\"status\":{\"bed_mesh\":{\"profile_name\":\"renamed\"}}}}";
    PS_CHECK(merge_status_json(&session, PARTIAL_MESH, strlen(PARTIAL_MESH), 150));
    PS_CHECK(session.snapshot.mesh_valid && session.snapshot.mesh_rows == 2);
    PS_CHECK(strcmp(session.snapshot.mesh_profile, "renamed") == 0);

    static const char OBJECTS[] =
        "{\"result\":{\"status\":{\"exclude_object\":{\"objects\":[\"a\",\"b\"],"
        "\"excluded_objects\":[\"a\"]}}}}";
    static const char EXCLUDED[] =
        "{\"result\":{\"status\":{\"exclude_object\":{\"excluded_objects\":[\"b\"]}}}}";
    static const char ACTIVE[] =
        "{\"result\":{\"status\":{\"exclude_object\":{\"objects\":[\"c\"]}}}}";
    PS_CHECK(merge_status_json(&session, OBJECTS, strlen(OBJECTS), 151));
    PS_CHECK(session.snapshot.object_count == 2 && session.snapshot.excluded_count == 1);
    PS_CHECK(merge_status_json(&session, EXCLUDED, strlen(EXCLUDED), 152));
    PS_CHECK(session.snapshot.object_count == 2 && strcmp(session.snapshot.excluded[0], "b") == 0);
    PS_CHECK(merge_status_json(&session, ACTIVE, strlen(ACTIVE), 153));
    PS_CHECK(session.snapshot.object_count == 1 && session.snapshot.excluded_count == 1);

    PS_CHECK(merge_status_json(&session, MALFORMED_MESH, strlen(MALFORMED_MESH), 200));
    PS_CHECK(!session.snapshot.mesh_valid);
    PS_CHECK(session.snapshot.mesh_rows == 0);
    PS_CHECK(session.snapshot.mesh_cols == 0);
    PS_CHECK(session.snapshot.mesh_profile[0] == '\0');

    PS_CHECK(merge_status_json(&session, VALID_MESH, strlen(VALID_MESH), 300));
    PS_CHECK(session.snapshot.mesh_valid);
    PS_CHECK(merge_status_json(&session, OVERSIZED_MESH, strlen(OVERSIZED_MESH), 400));
    PS_CHECK(!session.snapshot.mesh_valid);
    PS_CHECK(session.snapshot.mesh_rows == 0);
    PS_CHECK(session.snapshot.mesh_cols == 0);
    PS_CHECK(strcmp(session.snapshot.mesh_profile, "too_big") == 0);

    PS_CHECK(merge_status_json(&session, VALID_MESH, strlen(VALID_MESH), 500));
    PS_CHECK(session.snapshot.mesh_valid);
    PS_CHECK(merge_status_json(&session, RANGE_MESH, strlen(RANGE_MESH), 600));
    PS_CHECK(!session.snapshot.mesh_valid);
    PS_CHECK(session.snapshot.mesh_rows == 0);
    PS_CHECK(session.snapshot.mesh_cols == 0);
    PS_CHECK(strcmp(session.snapshot.mesh_profile, "range") == 0);
}

void test_subscribe_includes_bed_mesh(void) {
    ps_session session;
    int sockets[2];
    uint8_t frame[1024];
    char payload[1024];
    ssize_t received;
    size_t header;
    size_t length;
    size_t index;
    bool masked;
    PS_CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
    ps_session_init(&session);
    session.ws.fd = sockets[0];
    session.ws.state = PS_WS_OPEN;
    session.capabilities.object_count = 3;
    snprintf(session.capabilities.objects[0], sizeof(session.capabilities.objects[0]), "%s",
             "extruder");
    snprintf(session.capabilities.objects[1], sizeof(session.capabilities.objects[1]), "%s",
             "toolhead");
    snprintf(session.capabilities.objects[2], sizeof(session.capabilities.objects[2]), "%s",
             "bed_mesh");
    PS_CHECK(ps_session_send_subscribe(&session) == PS_OK);
    received = recv(sockets[1], frame, sizeof(frame), 0);
    PS_CHECK(received > 0);
    if (received > 0) {
        PS_CHECK((frame[0] & 0x0Fu) == 0x1u);
        masked = (frame[1] & 0x80u) != 0;
        length = frame[1] & 0x7Fu;
        header = 2;
        if (length == 126u) {
            PS_CHECK(received >= 4);
            length = ((size_t)frame[2] << 8) | frame[3];
            header = 4;
        }
        PS_CHECK(masked);
        PS_CHECK(header + 4 + length <= (size_t)received);
        if (header + 4 + length <= (size_t)received) {
            for (index = 0; index < length; index++) {
                payload[index] = (char)(frame[header + 4 + index] ^ frame[header + index % 4]);
            }
            payload[length] = '\0';
            PS_CHECK(strstr(payload, "\"bed_mesh\":[\"probed_matrix\",\"profile_name\"]") != NULL);
            PS_CHECK(strstr(payload, "\"extruder\":null") != NULL);
            PS_CHECK(strstr(payload, "\"toolhead\":null") != NULL);
        }
    }
    session.ws.fd = -1;
    session.ws.state = PS_WS_CLOSED;
    close(sockets[0]);
    close(sockets[1]);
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

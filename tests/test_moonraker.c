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

static bool read_json(const char *name, char *buffer, size_t capacity, size_t *length) {
    return ps_fixture_read(name, buffer, capacity, length);
}

static void test_server_info(void) {
    char json[PS_HTTP_MAX_BODY];
    size_t length = 0;
    ps_server_info server;
    PS_CHECK(read_json("server_info.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_server_info(json, length, &server) == PS_OK);
    PS_CHECK(strcmp(server.moonraker_version, "v0.9.3") == 0);
    PS_CHECK(strcmp(server.klippy_state, "ready") == 0);
    PS_CHECK(strcmp(server.api_version, "1.0") == 0);
    PS_CHECK(server.has_warnings == false);
    PS_CHECK(server.has_failed_components == false);
}

static void test_printer_info(void) {
    char json[PS_HTTP_MAX_BODY];
    size_t length = 0;
    ps_server_info server;
    ps_printer_id printer;
    memset(&server, 0, sizeof(server));
    PS_CHECK(read_json("printer_info.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_printer_info(json, length, &server, &printer) == PS_OK);
    PS_CHECK(strcmp(printer.name, "voron24") == 0);
    PS_CHECK(strcmp(server.hostname, "voron24") == 0);
    PS_CHECK(strcmp(server.state_message, "Printer is ready") == 0);
    PS_CHECK(server.firmware == PS_FIRMWARE_KLIPPER);
}

static void test_objects(void) {
    char json[PS_HTTP_MAX_BODY];
    size_t length = 0;
    ps_capabilities capabilities;
    PS_CHECK(read_json("objects_list.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_objects_list(json, length, &capabilities) == PS_OK);
    PS_CHECK(capabilities.object_count == 12);
    PS_CHECK((capabilities.flags & PS_CAP_EXTRUDER) != 0);
    PS_CHECK((capabilities.flags & PS_CAP_HEATER_BED) != 0);
    PS_CHECK((capabilities.flags & PS_CAP_CHAMBER) != 0);
    PS_CHECK((capabilities.flags & PS_CAP_BED_MESH) != 0);
    PS_CHECK((capabilities.flags & PS_CAP_INPUT_SHAPER) != 0);
    PS_CHECK((capabilities.flags & PS_CAP_PROBE) != 0);
    PS_CHECK((capabilities.flags & PS_CAP_FILAMENT_SENSOR) != 0);
    PS_CHECK((capabilities.flags & PS_CAP_PRINT_STATS) != 0);
}

static void test_large_objects(void) {
    char json[PS_HTTP_MAX_BODY];
    size_t length = 0;
    ps_capabilities capabilities;
    size_t index;
    bool found_chamber = false;
    PS_CHECK(read_json("objects_list_large.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_objects_list(json, length, &capabilities) == PS_OK);
    PS_CHECK(capabilities.object_count == 75);
    PS_CHECK(capabilities.truncated == false);
    PS_CHECK((capabilities.flags & PS_CAP_CHAMBER) != 0);
    PS_CHECK((capabilities.flags & PS_CAP_TEMP_SENSOR) != 0);
    PS_CHECK((capabilities.flags & PS_CAP_EXTRUDER) != 0);
    PS_CHECK((capabilities.flags & PS_CAP_HEATER_BED) != 0);
    for (index = 0; index < capabilities.object_count; index++) {
        if (strcmp(capabilities.objects[index], "chamber") == 0) {
            found_chamber = true;
        }
    }
    PS_CHECK(found_chamber);
}

static void test_kalico_cosmos(void) {
    char json[PS_HTTP_MAX_BODY];
    size_t length = 0;
    ps_server_info server;
    ps_printer_id printer;
    memset(&server, 0, sizeof(server));
    PS_CHECK(read_json("cosmos_printer_info.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_printer_info(json, length, &server, &printer) == PS_OK);
    PS_CHECK(strcmp(server.app_name, "OpenCentauri Cosmos") == 0);
    PS_CHECK(strcmp(server.software_version, "Release - 26.11.0") == 0);
    PS_CHECK(server.app == PS_APP_KIND_COSMOS);
    PS_CHECK(read_json("kalico_mcu.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_mcu_info(json, length, &server) == PS_OK);
    PS_CHECK(strcmp(server.mcu_app, "Kalico") == 0);
    PS_CHECK(server.firmware == PS_FIRMWARE_KALICO);
}

static void test_query(void) {
    char json[PS_HTTP_MAX_BODY];
    size_t length = 0;
    ps_snapshot snapshot;
    PS_CHECK(read_json("objects_query.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_query(json, length, &snapshot) == PS_OK);
    PS_CHECK(snapshot.state == PS_PRINT_PRINTING);
    PS_CHECK(strcmp(snapshot.filename, "benchy.gcode") == 0);
    PS_CHECK(snapshot.progress > 0.41f && snapshot.progress < 0.43f);
    PS_CHECK(snapshot.hotend.present);
    PS_CHECK(snapshot.hotend.current_c > 210.0f);
    PS_CHECK(snapshot.bed.present);
    PS_CHECK(snapshot.bed.target_c > 59.0f);
    PS_CHECK(snapshot.chamber.present);
    PS_CHECK(snapshot.chamber.target_c > 44.0f);
    PS_CHECK(snapshot.print_duration_s == 1234u);
    PS_CHECK(snapshot.estimated_total_s == 3600u);
    PS_CHECK(strcmp(snapshot.message, "Printing") == 0);
}

static void test_query_m17_telemetry(void) {
    char json[PS_HTTP_MAX_BODY];
    size_t length = 0;
    ps_snapshot snapshot;
    PS_CHECK(read_json("objects_query_m17.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_query(json, length, &snapshot) == PS_OK);
    PS_CHECK(snapshot.pressure_advance_valid);
    PS_CHECK(fabsf(snapshot.pressure_advance - 0.045f) < 0.0001f);
    PS_CHECK(snapshot.max_accel_valid);
    PS_CHECK(fabsf(snapshot.max_accel - 3000.0f) < 0.01f);
    PS_CHECK(snapshot.max_velocity_valid);
    PS_CHECK(fabsf(snapshot.max_velocity - 200.0f) < 0.01f);
    PS_CHECK(snapshot.mesh_valid);
    PS_CHECK(snapshot.mesh_rows == 4);
    PS_CHECK(snapshot.mesh_cols == 4);
    PS_CHECK(strcmp(snapshot.mesh_profile, "default") == 0);
    PS_CHECK(fabsf(snapshot.mesh[0][0] - 0.02f) < 0.001f);
    PS_CHECK(fabsf(snapshot.mesh[3][3] + 0.04f) < 0.001f);

    {
        char malformed[] = "{\"result\":{\"status\":{\"bed_mesh\":{\"profile_name\":null,"
                           "\"probed_matrix\":[[0.0,0.1],[0.2]]}}}}";
        PS_CHECK(ps_parse_query(malformed, strlen(malformed), &snapshot) == PS_OK);
        PS_CHECK(!snapshot.mesh_valid);
        PS_CHECK(snapshot.mesh_rows == 0);
        PS_CHECK(snapshot.mesh_cols == 0);
        PS_CHECK(snapshot.mesh_profile[0] == '\0');
    }
}

static void test_kalico_host_sensor(void) {
    char json[] = "{\"result\":{\"status\":{\"temperature_host mainboard\":{\"temperature\":35.71},"
                  "\"temperature_host_extra\":{\"temperature\":40.0}}}}";
    char objects[] = "{\"result\":{\"objects\":[\"temperature_host mainboard\"]}}";
    ps_snapshot snapshot;
    ps_capabilities capabilities;
    PS_CHECK(ps_parse_query(json, strlen(json), &snapshot) == PS_OK);
    PS_CHECK(snapshot.host_temp.present);
    PS_CHECK(snapshot.host_temp.current_c > 35.70f && snapshot.host_temp.current_c < 35.72f);
    PS_CHECK(ps_parse_objects_list(objects, strlen(objects), &capabilities) == PS_OK);
    PS_CHECK(capabilities.object_count == 1);
    PS_CHECK(strcmp(capabilities.objects[0], "temperature_host mainboard") == 0);
    PS_CHECK((capabilities.flags & PS_CAP_TEMP_SENSOR) != 0);
}

static void test_malformed(void) {
    char json[] = "{\"result\":";
    ps_server_info server;
    ps_capabilities capabilities;
    ps_snapshot snapshot;
    PS_CHECK(ps_parse_server_info(json, strlen(json), &server) == PS_ERR_PROTOCOL);
    PS_CHECK(ps_parse_objects_list(json, strlen(json), &capabilities) == PS_ERR_PROTOCOL);
    PS_CHECK(ps_parse_query(json, strlen(json), &snapshot) == PS_ERR_PROTOCOL);
}

static void test_fetch(void) {
    char json[PS_HTTP_MAX_BODY];
    char response[PS_HTTP_MAX_BODY + 256];
    size_t length = 0;
    int response_length;
    ps_mock_server server;
    ps_moonraker moonraker;
    char base[64];
    PS_CHECK(read_json("server_info.json", json, sizeof(json), &length));
    response_length = snprintf(response, sizeof(response),
                               "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                               "Content-Length: %zu\r\n\r\n%s",
                               length, json);
    PS_CHECK(ps_mock_start(&server, response, (size_t)response_length, 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    ps_moonraker_init(&moonraker);
    PS_CHECK(ps_moonraker_configure(&moonraker, base, "secret-token", NULL) == PS_OK);
    PS_CHECK(ps_moonraker_fetch_server_info(&moonraker) == PS_OK);
    PS_CHECK(strcmp(moonraker.server.moonraker_version, "v0.9.3") == 0);
    PS_CHECK(ps_snapshot_is_fresh(&moonraker.snapshot, 1) == false);
    ps_mock_stop(&server);
}

static bool merge_status_json(ps_session *session, const char *json, size_t length, int64_t now) {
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

static void test_live_telemetry(void) {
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

static void test_bed_mesh_validation(void) {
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

static void test_subscribe_includes_bed_mesh(void) {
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

typedef struct capture_http_server {
    int listen_fd;
    uint16_t port;
    pthread_t thread;
    const char *response;
    size_t response_length;
    char request[1024];
    bool started;
} capture_http_server;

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

static bool capture_http_start(capture_http_server *server, const char *response,
                               size_t response_length) {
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

static void capture_http_stop(capture_http_server *server) {
    if (server != NULL && server->started) {
        pthread_join(server->thread, NULL);
        server->started = false;
    }
}

static bool capture_snapshot_request(bool with_mesh, char *request_out, size_t capacity) {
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

static void test_m19_capabilities(void) {
    char json[PS_HTTP_MAX_BODY];
    size_t length = 0;
    ps_capabilities capabilities;
    PS_CHECK(read_json("objects_list_m19.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_objects_list(json, length, &capabilities) == PS_OK);
    PS_CHECK(capabilities.object_count == 9);
    PS_CHECK((capabilities.flags & PS_CAP_AFC) != 0);
    PS_CHECK((capabilities.flags & PS_CAP_CHAMBER) != 0);
    PS_CHECK((capabilities.flags & PS_CAP_CAMERA) != 0);
    PS_CHECK((capabilities.flags & PS_CAP_DRYER) != 0);
    PS_CHECK((capabilities.flags & PS_CAP_PURGE_LINE) != 0);

    {
        char afc_lane[] = "{\"result\":{\"objects\":[\"AFC_lane\"]}}";
        PS_CHECK(ps_parse_objects_list(afc_lane, strlen(afc_lane), &capabilities) == PS_OK);
        PS_CHECK((capabilities.flags & PS_CAP_AFC) != 0);
        PS_CHECK((capabilities.flags & PS_CAP_MMU) == 0);
    }
    {
        char webcam[] = "{\"result\":{\"objects\":[\"webcam main\"]}}";
        PS_CHECK(ps_parse_objects_list(webcam, strlen(webcam), &capabilities) == PS_OK);
        PS_CHECK((capabilities.flags & PS_CAP_CAMERA) != 0);
    }
    {
        char camera[] = "{\"result\":{\"objects\":[\"Camera\"]}}";
        PS_CHECK(ps_parse_objects_list(camera, strlen(camera), &capabilities) == PS_OK);
        PS_CHECK((capabilities.flags & PS_CAP_CAMERA) != 0);
    }
    {
        char dryer[] = "{\"result\":{\"objects\":[\"filament_dryer\"]}}";
        PS_CHECK(ps_parse_objects_list(dryer, strlen(dryer), &capabilities) == PS_OK);
        PS_CHECK((capabilities.flags & PS_CAP_DRYER) != 0);
    }
    {
        char dryer_box[] = "{\"result\":{\"objects\":[\"Dryer Box\"]}}";
        PS_CHECK(ps_parse_objects_list(dryer_box, strlen(dryer_box), &capabilities) == PS_OK);
        PS_CHECK((capabilities.flags & PS_CAP_DRYER) != 0);
    }
}

static void test_m19_chamber(void) {
    static const char SENSOR_CHAMBER[] =
        "{\"result\":{\"status\":{\"temperature_sensor chamber\":{\"temperature\":41.25}}}}";
    static const char MERGE_CHAMBER[] =
        "{\"result\":{\"status\":{\"heater_chamber\":{\"temperature\":42.5,\"target\":45.0}}}}";
    char json[PS_HTTP_MAX_BODY];
    size_t length = 0;
    ps_capabilities capabilities;
    ps_snapshot snapshot;
    ps_snapshot sensor_snapshot;
    ps_session session;
    ps_intent_context context;
    ps_intent_gate gate;
    ps_command_intent intent;

    PS_CHECK(read_json("objects_list_m19.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_objects_list(json, length, &capabilities) == PS_OK);
    PS_CHECK((capabilities.flags & PS_CAP_CHAMBER) != 0);
    PS_CHECK(read_json("objects_query_chamber.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_query(json, length, &snapshot) == PS_OK);
    PS_CHECK(snapshot.chamber.present);
    PS_CHECK(fabsf(snapshot.chamber.current_c - 43.5f) < 0.01f);
    PS_CHECK(fabsf(snapshot.chamber.target_c - 45.0f) < 0.01f);

    PS_CHECK(ps_parse_query((char *)SENSOR_CHAMBER, strlen(SENSOR_CHAMBER), &sensor_snapshot) ==
             PS_OK);
    PS_CHECK(sensor_snapshot.chamber.present);
    PS_CHECK(fabsf(sensor_snapshot.chamber.current_c - 41.25f) < 0.01f);
    PS_CHECK(sensor_snapshot.chamber.target_c == 0.0f);

    ps_session_init(&session);
    PS_CHECK(merge_status_json(&session, MERGE_CHAMBER, strlen(MERGE_CHAMBER), 100));
    PS_CHECK(session.snapshot.chamber.present);
    PS_CHECK(fabsf(session.snapshot.chamber.current_c - 42.5f) < 0.01f);
    PS_CHECK(fabsf(session.snapshot.chamber.target_c - 45.0f) < 0.01f);

    ps_snapshot_touch(&snapshot, 1000);
    memset(&context, 0, sizeof(context));
    context.snapshot = &snapshot;
    context.caps = &capabilities;
    context.now_ms = 1500;
    context.session = PS_INTENT_CONTROL;
    context.firmware = PS_FIRMWARE_KALICO;
    memset(&gate, 0, sizeof(gate));
    gate.session_gen = 9;

    intent = ps_intent_heater(PS_HEATER_CHAMBER, 60.0f);
    intent.snapshot_gen = 9;
    PS_CHECK(ps_intent_validate(&intent, &context, &gate) == PS_OK);
    intent = ps_intent_heater(PS_HEATER_CHAMBER, 70.0f);
    intent.snapshot_gen = 9;
    PS_CHECK(ps_intent_validate(&intent, &context, &gate) == PS_OK);
    intent = ps_intent_heater(PS_HEATER_CHAMBER, 71.0f);
    intent.snapshot_gen = 9;
    PS_CHECK(ps_intent_validate(&intent, &context, &gate) == PS_ERR_INVALID);
    capabilities.flags &= ~(uint32_t)PS_CAP_CHAMBER;
    intent = ps_intent_heater(PS_HEATER_CHAMBER, 40.0f);
    intent.snapshot_gen = 9;
    PS_CHECK(ps_intent_validate(&intent, &context, &gate) == PS_ERR_UNSUPPORTED);
}

static void test_configfile_calibration(void) {
    static const char CONFIG[] =
        "{\"result\":{\"status\":{\"configfile\":{\"settings\":{"
        "\"bed_mesh\":{\"mesh_min\":[10.0,10.0],\"mesh_max\":[246.0,246.0],"
        "\"probe_count\":[7,7],\"algorithm\":\"bicubic\"},"
        "\"input_shaper\":{\"shaper_type_x\":\"mzv\",\"shaper_freq_x\":54.6,"
        "\"shaper_type_y\":\"mzv\",\"shaper_freq_y\":47.0},"
        "\"load_cell_probe\":{\"z_offset\":0.0},"
        "\"extruder\":{\"control\":\"mpc\",\"pressure_advance\":0.04,"
        "\"nozzle_diameter\":0.4,\"max_temp\":335.0},"
        "\"heater_bed\":{\"control\":\"pid\",\"pid_kp\":18.742,\"pid_ki\":0.289,"
        "\"pid_kd\":304.317,\"max_temp\":125.0}},"
        "\"config\":{},\"warnings\":[],\"save_config_pending\":false}}}}";
    static const char PARTIAL[] =
        "{\"result\":{\"status\":{\"configfile\":{\"warnings\":[\"w\"]}}}}";
    static const char CONFIG_FALLBACK[] =
        "{\"result\":{\"status\":{\"configfile\":{\"config\":{"
        "\"bed_mesh\":{\"mesh_min\":[5,6],\"mesh_max\":[205,206],"
        "\"probe_count\":[5,5],\"algorithm\":\"lagrange\"},"
        "\"probe\":{\"z_offset\":0.125},"
        "\"input_shaper\":{\"shaper_type_x\":\"ei\",\"shaper_freq_x\":40.0,"
        "\"shaper_type_y\":\"mzv\",\"shaper_freq_y\":45.0},"
        "\"extruder\":{\"control\":\"pid\"},"
        "\"heater_bed\":{\"control\":\"pid\"}}}}}}";
    static const char EMPTY[] =
        "{\"result\":{\"status\":{\"configfile\":{\"settings\":{},\"config\":{}}}}}";
    static const char MALFORMED[] =
        "{\"result\":{\"status\":{\"configfile\":{\"settings\":{"
        "\"bed_mesh\":{\"mesh_min\":[1],\"mesh_max\":\"bad\",\"probe_count\":[0,999],"
        "\"algorithm\":\"too_long_algorithm_name\"},"
        "\"input_shaper\":{\"shaper_type_x\":\"\",\"shaper_freq_x\":-1,\"shaper_freq_y\":0},"
        "\"load_cell_probe\":{\"z_offset\":\"bad\"},"
        "\"extruder\":{\"control\":123,\"pressure_advance\":-5},"
        "\"heater_bed\":{\"control\":\"pid\",\"pid_kp\":\"bad\"}}}}}}";
    ps_session session;
    const ps_calibration *cal;
    ps_session_init(&session);
    PS_CHECK(merge_status_json(&session, CONFIG, strlen(CONFIG), 100));
    cal = ps_session_calibration_get(&session);
    PS_CHECK(cal != NULL);
    if (!cal) {
        return;
    }
    PS_CHECK(cal->seen);
    PS_CHECK(cal->bed_mesh_present);
    PS_CHECK(cal->mesh_min_valid && cal->mesh_max_valid && cal->mesh_count_valid);
    PS_CHECK(fabsf(cal->mesh_min_x - 10.0f) < 0.001f);
    PS_CHECK(fabsf(cal->mesh_max_y - 246.0f) < 0.001f);
    PS_CHECK(cal->probe_count_x == 7 && cal->probe_count_y == 7);
    PS_CHECK(strcmp(cal->mesh_algorithm, "bicubic") == 0);
    PS_CHECK(cal->input_shaper_present && cal->shaper_x_valid && cal->shaper_y_valid);
    PS_CHECK(strcmp(cal->shaper_type_x, "mzv") == 0);
    PS_CHECK(fabsf(cal->shaper_freq_x - 54.6f) < 0.001f);
    PS_CHECK(fabsf(cal->shaper_freq_y - 47.0f) < 0.001f);
    PS_CHECK(cal->probe_present && cal->probe_z_valid);
    PS_CHECK(strcmp(cal->probe_section, "load_cell_probe") == 0);
    PS_CHECK(fabsf(cal->probe_z_offset) < 0.0001f);
    PS_CHECK(cal->extruder_present);
    PS_CHECK(strcmp(cal->extruder_control, "mpc") == 0);
    PS_CHECK(cal->extruder_pa_valid && fabsf(cal->extruder_pa - 0.04f) < 0.001f);
    PS_CHECK(cal->extruder_nozzle_valid && fabsf(cal->extruder_nozzle - 0.4f) < 0.001f);
    PS_CHECK(cal->extruder_max_temp_valid && fabsf(cal->extruder_max_temp - 335.0f) < 0.1f);
    PS_CHECK(cal->bed_present && strcmp(cal->bed_control, "pid") == 0);
    PS_CHECK(cal->bed_pid_valid);
    PS_CHECK(fabsf(cal->pid_kp - 18.742f) < 0.001f);
    PS_CHECK(fabsf(cal->pid_ki - 0.289f) < 0.001f);
    PS_CHECK(fabsf(cal->pid_kd - 304.317f) < 0.01f);
    PS_CHECK(cal->bed_max_temp_valid && fabsf(cal->bed_max_temp - 125.0f) < 0.1f);

    /* A partial status update without config/settings must keep parsed values. */
    PS_CHECK(merge_status_json(&session, PARTIAL, strlen(PARTIAL), 200));
    cal = ps_session_calibration_get(&session);
    PS_CHECK(cal != NULL && cal->bed_mesh_present && cal->shaper_x_valid);

    /* Config fallback and probe section preference. */
    PS_CHECK(merge_status_json(&session, CONFIG_FALLBACK, strlen(CONFIG_FALLBACK), 300));
    cal = ps_session_calibration_get(&session);
    PS_CHECK(cal != NULL && cal->bed_mesh_present);
    PS_CHECK(fabsf(cal->mesh_min_x - 5.0f) < 0.001f);
    PS_CHECK(strcmp(cal->mesh_algorithm, "lagrange") == 0);
    PS_CHECK(cal->probe_present && cal->probe_z_valid);
    PS_CHECK(strcmp(cal->probe_section, "probe") == 0);
    PS_CHECK(fabsf(cal->probe_z_offset - 0.125f) < 0.0001f);
    PS_CHECK(cal->shaper_x_valid && strcmp(cal->shaper_type_x, "ei") == 0);
    PS_CHECK(strcmp(cal->extruder_control, "pid") == 0);
    PS_CHECK(!cal->bed_pid_valid);

    /* Missing sections clear calibration flags. */
    PS_CHECK(merge_status_json(&session, EMPTY, strlen(EMPTY), 400));
    cal = ps_session_calibration_get(&session);
    PS_CHECK(cal != NULL && cal->seen);
    PS_CHECK(!cal->bed_mesh_present && !cal->input_shaper_present && !cal->probe_present);
    PS_CHECK(!cal->extruder_present && !cal->bed_present);

    /* Malformed fields are rejected without trusting partial values. */
    PS_CHECK(merge_status_json(&session, MALFORMED, strlen(MALFORMED), 500));
    cal = ps_session_calibration_get(&session);
    PS_CHECK(cal != NULL && cal->seen && cal->bed_mesh_present);
    PS_CHECK(!cal->mesh_min_valid && !cal->mesh_max_valid && !cal->mesh_count_valid);
    PS_CHECK(cal->mesh_algorithm[0] != '\0');
    PS_CHECK(!cal->shaper_x_valid && !cal->shaper_y_valid);
    PS_CHECK(!cal->probe_z_valid);
    PS_CHECK(cal->extruder_present && cal->extruder_control[0] == '\0');
    PS_CHECK(!cal->extruder_pa_valid);
    PS_CHECK(cal->bed_present && !cal->bed_pid_valid);
}

static void test_raw_calibration_cfg(void) {
    static const char MACHINE[] = "[extruder]\nnozzle_diameter: 0.4\nmax_temp: 335\n"
                                  "pressure_advance: 0.04\ncontrol: pid\n"
                                  "[input_shaper]\ndamping_ratio_x: 0.06\n"
                                  "[heater_bed]\nmax_temp: 125\ncontrol: pid\n"
                                  "pid_Kp: 46.504839\npid_Ki: 1.453276\npid_Kd: 372.038710\n"
                                  "[bed_mesh]\nmesh_min: 10,10\nmesh_max: 246,246\n"
                                  "probe_count: 9,9\nalgorithm: bicubic\n"
                                  "[load_cell_probe]\nz_offset: 0.0\n";
    static const char BASE[] = "[extruder]\ncontrol: mpc\n";
    static const char PROBE[] = "[load_cell_probe]\nlift_speed: 20.0\n"
                                "[bed_mesh]\nprobe_count: 7,7\n";
    static const char SAVED[] = "#*# [input_shaper]\n#*# shaper_type_x = mzv\n"
                                "#*# shaper_freq_x = 54.6\n#*# shaper_type_y = mzv\n"
                                "#*# shaper_freq_y = 47.0\n#*# [heater_bed]\n"
                                "#*# pid_kp = 18.742\n#*# pid_ki = 0.289\n#*# pid_kd = 304.317\n";
    ps_session session;
    const ps_calibration *cal;
    ps_session_init(&session);
    ps_session_calibration_reset_cfg(&session);
    ps_session_apply_calibration_cfg(&session, MACHINE, strlen(MACHINE));
    ps_session_apply_calibration_cfg(&session, BASE, strlen(BASE));
    ps_session_apply_calibration_cfg(&session, PROBE, strlen(PROBE));
    ps_session_apply_calibration_cfg(&session, SAVED, strlen(SAVED));
    cal = ps_session_calibration_get(&session);
    PS_CHECK(cal != NULL);
    if (!cal) {
        return;
    }
    PS_CHECK(cal->seen && cal->bed_mesh_present && cal->mesh_min_valid && cal->mesh_max_valid);
    PS_CHECK(cal->mesh_count_valid && cal->probe_count_x == 7 && cal->probe_count_y == 7);
    PS_CHECK(fabsf(cal->mesh_max_x - 246.0f) < 0.001f);
    PS_CHECK(cal->input_shaper_present && cal->shaper_x_valid && cal->shaper_y_valid);
    PS_CHECK(strcmp(cal->shaper_type_x, "mzv") == 0 && fabsf(cal->shaper_freq_x - 54.6f) < 0.001f);
    PS_CHECK(strcmp(cal->shaper_type_y, "mzv") == 0 && fabsf(cal->shaper_freq_y - 47.0f) < 0.001f);
    PS_CHECK(cal->probe_present && cal->probe_z_valid &&
             strcmp(cal->probe_section, "load_cell_probe") == 0);
    PS_CHECK(cal->extruder_present && strcmp(cal->extruder_control, "mpc") == 0);
    PS_CHECK(cal->extruder_max_temp_valid && fabsf(cal->extruder_max_temp - 335.0f) < 0.1f);
    PS_CHECK(cal->bed_present && cal->bed_pid_valid && cal->bed_max_temp_valid);
    PS_CHECK(fabsf(cal->pid_kp - 18.742f) < 0.001f && fabsf(cal->pid_ki - 0.289f) < 0.001f);
    PS_CHECK(fabsf(cal->pid_kd - 304.317f) < 0.01f && fabsf(cal->bed_max_temp - 125.0f) < 0.1f);
    PS_CHECK((session.capabilities.flags & PS_CAP_MPC) != 0);
}

static void test_legacy_query_includes_bed_mesh(void) {
    char request[1024];
    PS_CHECK(capture_snapshot_request(true, request, sizeof(request)));
    PS_CHECK(strstr(request, "&bed_mesh") != NULL);
    PS_CHECK(capture_snapshot_request(false, request, sizeof(request)));
    PS_CHECK(strstr(request, "&bed_mesh") == NULL);
}

static void test_k1_camera_component(void) {
    char json[PS_HTTP_MAX_BODY];
    size_t length = 0;
    ps_server_info server;
    ps_capabilities capabilities;
    char camera[] = "{\"result\":{\"components\":[\"camera\"]}}";

    PS_CHECK(read_json("k1_server_info.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_server_info(json, length, &server) == PS_OK);
    PS_CHECK(server.has_camera);
    PS_CHECK(read_json("objects_list.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_objects_list(json, length, &capabilities) == PS_OK);
    PS_CHECK((capabilities.flags & PS_CAP_CAMERA) == 0);
    ps_capabilities_apply_server(&capabilities, &server);
    PS_CHECK((capabilities.flags & PS_CAP_CAMERA) != 0);

    PS_CHECK(ps_parse_server_info(camera, strlen(camera), &server) == PS_OK);
    PS_CHECK(server.has_camera);
    PS_CHECK(read_json("server_info.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_server_info(json, length, &server) == PS_OK);
    PS_CHECK(!server.has_camera);
}

static bool capture_k1_snapshot_request(char *request_out, size_t capacity,
                                        ps_snapshot *snapshot_out) {
    char json[PS_HTTP_MAX_BODY];
    char objects[PS_HTTP_MAX_BODY];
    char response[PS_HTTP_MAX_BODY + 256];
    char base[64];
    size_t length = 0;
    size_t objects_length = 0;
    int response_length;
    capture_http_server server;
    ps_moonraker moonraker;
    ps_capabilities capabilities;
    if (!read_json("k1_objects_query.json", json, sizeof(json), &length) ||
        !read_json("k1_objects_list.json", objects, sizeof(objects), &objects_length) ||
        ps_parse_objects_list(objects, objects_length, &capabilities) != PS_OK) {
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
    moonraker.capabilities = capabilities;
    if (ps_moonraker_configure(&moonraker, base, NULL, NULL) != PS_OK) {
        capture_http_stop(&server);
        return false;
    }
    {
        ps_err_t error = ps_moonraker_fetch_snapshot(&moonraker);
        capture_http_stop(&server);
        if (error != PS_OK) {
            return false;
        }
    }
    snprintf(request_out, capacity, "%s", server.request);
    if (snapshot_out != NULL) {
        *snapshot_out = moonraker.snapshot;
    }
    return true;
}

static void test_k1_chamber_and_mcu(void) {
    static const char NOZZLE_FIRST[] =
        "{\"result\":{\"status\":{\"temperature_sensor nozzle_mcu_temp\":{\"temperature\":41.0},"
        "\"temperature_sensor mcu_temp\":{\"temperature\":26.0}}}}";
    static const char MAINBOARD_FIRST[] =
        "{\"result\":{\"status\":{\"temperature_sensor mcu_temp\":{\"temperature\":26.0},"
        "\"temperature_sensor nozzle_mcu_temp\":{\"temperature\":41.0}}}}";
    static const char DIRECT_MCU[] =
        "{\"result\":{\"status\":{\"mcu\":{\"temperature\":31.5},"
        "\"temperature_sensor nozzle_mcu_temp\":{\"temperature\":41.0}}}}";
    static const char MAINBOARD_1[] =
        "{\"result\":{\"status\":{\"temperature_sensor mcu_temp\":{\"temperature\":27.0}}}}";
    static const char NOZZLE_ONLY[] =
        "{\"result\":{\"status\":{\"temperature_sensor nozzle_mcu_temp\":{\"temperature\":41.0}}}}";
    static const char MAINBOARD_2[] =
        "{\"result\":{\"status\":{\"temperature_sensor mcu_temp\":{\"temperature\":28.5}}}}";
    static const char HEATER_GENERIC[] =
        "{\"result\":{\"status\":{\"heater_generic chamber_heater\":{\"temperature\":50.0,"
        "\"target\":55.0}}}}";
    char json[PS_HTTP_MAX_BODY];
    char request[1024];
    size_t length = 0;
    ps_capabilities capabilities;
    ps_snapshot snapshot;
    ps_session session;

    PS_CHECK(read_json("k1_objects_list.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_objects_list(json, length, &capabilities) == PS_OK);
    PS_CHECK((capabilities.flags & PS_CAP_CHAMBER) != 0);
    PS_CHECK((capabilities.flags & PS_CAP_TEMP_SENSOR) != 0);

    PS_CHECK(read_json("k1_objects_query.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_query(json, length, &snapshot) == PS_OK);
    PS_CHECK(snapshot.chamber.present);
    PS_CHECK(fabsf(snapshot.chamber.current_c - 19.48f) < 0.01f);
    PS_CHECK(snapshot.chamber.target_c == 0.0f);
    PS_CHECK(snapshot.mcu_temp.present);
    PS_CHECK(fabsf(snapshot.mcu_temp.current_c - 27.77f) < 0.01f);

    ps_session_init(&session);
    PS_CHECK(merge_status_json(&session, json, length, 100));
    PS_CHECK(session.snapshot.chamber.present);
    PS_CHECK(fabsf(session.snapshot.chamber.current_c - 19.48f) < 0.01f);
    PS_CHECK(session.snapshot.chamber.target_c == 0.0f);
    PS_CHECK(session.snapshot.mcu_temp.present);
    PS_CHECK(fabsf(session.snapshot.mcu_temp.current_c - 27.77f) < 0.01f);

    PS_CHECK(capture_k1_snapshot_request(request, sizeof(request), &snapshot));
    PS_CHECK(strstr(request, "&temperature_sensor%20chamber_temp") != NULL);
    PS_CHECK(strstr(request, "temperature_sensor chamber ") == NULL);
    PS_CHECK(snapshot.chamber.present);
    PS_CHECK(fabsf(snapshot.chamber.current_c - 19.48f) < 0.01f);
    PS_CHECK(fabsf(snapshot.mcu_temp.current_c - 27.77f) < 0.01f);

    PS_CHECK(ps_parse_query((char *)NOZZLE_FIRST, strlen(NOZZLE_FIRST), &snapshot) == PS_OK);
    PS_CHECK(fabsf(snapshot.mcu_temp.current_c - 26.0f) < 0.01f);
    PS_CHECK(ps_parse_query((char *)MAINBOARD_FIRST, strlen(MAINBOARD_FIRST), &snapshot) == PS_OK);
    PS_CHECK(fabsf(snapshot.mcu_temp.current_c - 26.0f) < 0.01f);
    PS_CHECK(ps_parse_query((char *)DIRECT_MCU, strlen(DIRECT_MCU), &snapshot) == PS_OK);
    PS_CHECK(fabsf(snapshot.mcu_temp.current_c - 31.5f) < 0.01f);
    PS_CHECK(ps_parse_query((char *)HEATER_GENERIC, strlen(HEATER_GENERIC), &snapshot) == PS_OK);
    PS_CHECK(snapshot.chamber.present);
    PS_CHECK(fabsf(snapshot.chamber.current_c - 50.0f) < 0.01f);
    PS_CHECK(fabsf(snapshot.chamber.target_c - 55.0f) < 0.01f);

    ps_session_init(&session);
    PS_CHECK(merge_status_json(&session, MAINBOARD_1, strlen(MAINBOARD_1), 100));
    PS_CHECK(fabsf(session.snapshot.mcu_temp.current_c - 27.0f) < 0.01f);
    PS_CHECK(merge_status_json(&session, NOZZLE_ONLY, strlen(NOZZLE_ONLY), 200));
    PS_CHECK(fabsf(session.snapshot.mcu_temp.current_c - 27.0f) < 0.01f);
    PS_CHECK(merge_status_json(&session, MAINBOARD_2, strlen(MAINBOARD_2), 300));
    PS_CHECK(fabsf(session.snapshot.mcu_temp.current_c - 28.5f) < 0.01f);

    ps_session_init(&session);
    PS_CHECK(merge_status_json(&session, NOZZLE_FIRST, strlen(NOZZLE_FIRST), 100));
    PS_CHECK(fabsf(session.snapshot.mcu_temp.current_c - 26.0f) < 0.01f);
    ps_session_init(&session);
    PS_CHECK(merge_status_json(&session, MAINBOARD_FIRST, strlen(MAINBOARD_FIRST), 100));
    PS_CHECK(fabsf(session.snapshot.mcu_temp.current_c - 26.0f) < 0.01f);
    ps_session_init(&session);
    PS_CHECK(merge_status_json(&session, DIRECT_MCU, strlen(DIRECT_MCU), 100));
    PS_CHECK(fabsf(session.snapshot.mcu_temp.current_c - 31.5f) < 0.01f);
    ps_session_init(&session);
    PS_CHECK(merge_status_json(&session, HEATER_GENERIC, strlen(HEATER_GENERIC), 100));
    PS_CHECK(session.snapshot.chamber.present);
    PS_CHECK(fabsf(session.snapshot.chamber.current_c - 50.0f) < 0.01f);
    PS_CHECK(fabsf(session.snapshot.chamber.target_c - 55.0f) < 0.01f);
}

int main(void) {
    test_server_info();
    test_printer_info();
    test_objects();
    test_large_objects();
    test_kalico_cosmos();
    test_query();
    test_query_m17_telemetry();
    test_kalico_host_sensor();
    test_malformed();
    test_fetch();
    test_live_telemetry();
    test_bed_mesh_validation();
    test_subscribe_includes_bed_mesh();
    test_legacy_query_includes_bed_mesh();
    test_m19_capabilities();
    test_m19_chamber();
    test_k1_camera_component();
    test_k1_chamber_and_mcu();
    test_configfile_calibration();
    test_raw_calibration_cfg();
    return ps_test_report("moonraker");
}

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

void test_legacy_query_includes_bed_mesh(void) {
    char request[1024];
    PS_CHECK(capture_snapshot_request(true, request, sizeof(request)));
    PS_CHECK(strstr(request, "&bed_mesh") != NULL);
    PS_CHECK(capture_snapshot_request(false, request, sizeof(request)));
    PS_CHECK(strstr(request, "&bed_mesh") == NULL);
}

void test_k1_camera_component(void) {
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

void test_k1_chamber_and_mcu(void) {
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

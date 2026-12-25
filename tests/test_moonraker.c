#include <arpa/inet.h>
#include <math.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "core/ps_intent.h"
#include "core/ps_snapshot.h"
#include "net/ps_files_net.h"
#include "net/ps_json.h"
#include "net/ps_json_access.h"
#include "net/ps_moonraker.h"
#include "net/ps_session_internal.h"
#include "net/ps_session_merge.h"
#include "ps_test_util.h"
#include "test_moonraker_internal.h"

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
    PS_CHECK((capabilities.flags & (PS_CAP_RESONANCE_TESTER | PS_CAP_SCREWS_TILT)) == 0);
    char calibration[] = "{\"result\":{\"objects\":[\"resonance_tester\",\"screws_tilt_adjust\"]}}";
    PS_CHECK(ps_parse_objects_list(calibration, strlen(calibration), &capabilities) == PS_OK);
    PS_CHECK((capabilities.flags & PS_CAP_RESONANCE_TESTER) != 0);
    PS_CHECK((capabilities.flags & PS_CAP_SCREWS_TILT) != 0);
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
    PS_CHECK(snapshot.estimated_total_s >= 2937u && snapshot.estimated_total_s <= 2940u);
    PS_CHECK(strcmp(snapshot.message, "Printing") == 0);

    {
        char paused[] = "{\"result\":{\"status\":{\"print_stats\":{\"state\":\"paused\","
                        "\"print_duration\":600.0,\"total_duration\":1800.0},"
                        "\"display_status\":{\"progress\":0.5}}}}";
        PS_CHECK(ps_parse_query(paused, strlen(paused), &snapshot) == PS_OK);
        PS_CHECK(snapshot.state == PS_PRINT_PAUSED);
        PS_CHECK(snapshot.print_duration_s == 600u);
        PS_CHECK(snapshot.estimated_total_s == 1200u);
    }
}

static void test_jsonrpc_envelopes(void) {
    static char missing_error[] = "{\"result\":{\"moonraker_version\":\"v1\"}}";
    static char null_error[] = "{\"result\":{\"moonraker_version\":\"v1\"},\"error\":null}";
    static char object_error[] =
        "{\"result\":{\"moonraker_version\":\"v1\"},\"error\":{\"code\":-1}}";
    static char string_error[] = "{\"result\":{\"moonraker_version\":\"v1\"},\"error\":\"boom\"}";
    static char bool_error[] = "{\"result\":{\"moonraker_version\":\"v1\"},\"error\":true}";
    static char number_error[] = "{\"result\":{\"moonraker_version\":\"v1\"},\"error\":3}";
    static char array_error[] = "{\"result\":{\"moonraker_version\":\"v1\"},\"error\":[]}";
    static char files_missing[] = "{\"result\":[]}";
    static char files_null_error[] = "{\"result\":[],\"error\":null}";
    static char files_object_error[] = "{\"result\":[],\"error\":{\"code\":-1}}";
    static char files_array_error[] = "{\"result\":[],\"error\":[]}";
    ps_server_info server;
    ps_file_list list;
    PS_CHECK(text_value(NULL, "x") == NULL);
    PS_CHECK(ps_parse_server_info(missing_error, strlen(missing_error), &server) == PS_OK);
    PS_CHECK(ps_parse_server_info(null_error, strlen(null_error), &server) == PS_OK);
    PS_CHECK(ps_parse_server_info(object_error, strlen(object_error), &server) == PS_ERR_PROTOCOL);
    PS_CHECK(ps_parse_server_info(string_error, strlen(string_error), &server) == PS_ERR_PROTOCOL);
    PS_CHECK(ps_parse_server_info(bool_error, strlen(bool_error), &server) == PS_ERR_PROTOCOL);
    PS_CHECK(ps_parse_server_info(number_error, strlen(number_error), &server) == PS_ERR_PROTOCOL);
    PS_CHECK(ps_parse_server_info(array_error, strlen(array_error), &server) == PS_ERR_PROTOCOL);
    PS_CHECK(ps_parse_file_list(files_missing, strlen(files_missing), &list) == PS_OK);
    PS_CHECK(ps_parse_file_list(files_null_error, strlen(files_null_error), &list) == PS_OK);
    PS_CHECK(ps_parse_file_list(files_object_error, strlen(files_object_error), &list) ==
             PS_ERR_PROTOCOL);
    PS_CHECK(ps_parse_file_list(files_array_error, strlen(files_array_error), &list) ==
             PS_ERR_PROTOCOL);
}

static void test_display_message_and_object_names(void) {
    static const char WITH_MESSAGE[] =
        "{\"result\":{\"status\":{\"print_stats\":{\"message\":\"Printing\"}}}}";
    static const char NULL_DISPLAY[] =
        "{\"result\":{\"status\":{\"display_status\":{\"message\":null}}}}";
    static const char EMPTY_DISPLAY[] =
        "{\"result\":{\"status\":{\"display_status\":{\"message\":\"\"}}}}";
    static const char NEW_DISPLAY[] =
        "{\"result\":{\"status\":{\"display_status\":{\"message\":\"Paused\"}}}}";
    char ok_name[PS_NAME_MAX];
    char long_name[PS_NAME_MAX + 1];
    char json[512];
    ps_session session;
    memset(ok_name, 'b', sizeof(ok_name) - 1);
    ok_name[sizeof(ok_name) - 1] = '\0';
    memset(long_name, 'a', sizeof(long_name) - 1);
    long_name[sizeof(long_name) - 1] = '\0';
    ps_session_init(&session);
    PS_CHECK(merge_status_json(&session, WITH_MESSAGE, strlen(WITH_MESSAGE), 100));
    PS_CHECK(strcmp(session.snapshot.message, "Printing") == 0);
    PS_CHECK(merge_status_json(&session, NULL_DISPLAY, strlen(NULL_DISPLAY), 110));
    PS_CHECK(strcmp(session.snapshot.message, "Printing") == 0);
    PS_CHECK(merge_status_json(&session, EMPTY_DISPLAY, strlen(EMPTY_DISPLAY), 120));
    PS_CHECK(strcmp(session.snapshot.message, "Printing") == 0);
    PS_CHECK(merge_status_json(&session, NEW_DISPLAY, strlen(NEW_DISPLAY), 130));
    PS_CHECK(strcmp(session.snapshot.message, "Paused") == 0);
    snprintf(json, sizeof(json),
             "{\"result\":{\"status\":{\"exclude_object\":{\"objects\":[\"%s\",\"%s\"],"
             "\"excluded_objects\":[\"%s\",\"%s\"]}}}}",
             ok_name, long_name, long_name, ok_name);
    PS_CHECK(merge_status_json(&session, json, strlen(json), 140));
    PS_CHECK(session.snapshot.object_count == 1);
    PS_CHECK(strcmp(session.snapshot.objects[0], ok_name) == 0);
    PS_CHECK(session.snapshot.excluded_count == 1);
    PS_CHECK(strcmp(session.snapshot.excluded[0], ok_name) == 0);
}

static void test_dryer_capabilities(void) {
    static const char SENSOR[] = "{\"result\":{\"objects\":[\"temperature_sensor dryer\"]}}";
    static const char FAN[] = "{\"result\":{\"objects\":[\"temperature_fan dryer\"]}}";
    ps_capabilities capabilities;
    PS_CHECK(ps_parse_objects_list((char *)SENSOR, strlen(SENSOR), &capabilities) == PS_OK);
    PS_CHECK((capabilities.flags & PS_CAP_DRYER) != 0);
    PS_CHECK((capabilities.flags & PS_CAP_TEMP_SENSOR) != 0);
    PS_CHECK(ps_parse_objects_list((char *)FAN, strlen(FAN), &capabilities) == PS_OK);
    PS_CHECK((capabilities.flags & PS_CAP_DRYER) != 0);
    PS_CHECK((capabilities.flags & PS_CAP_TEMP_SENSOR) != 0);
    PS_CHECK((capabilities.flags & PS_CAP_FAN) != 0);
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
    test_jsonrpc_envelopes();
    test_display_message_and_object_names();
    test_dryer_capabilities();
    return ps_test_report("moonraker");
}

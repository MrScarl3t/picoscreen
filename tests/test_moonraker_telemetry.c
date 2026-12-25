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

    {
        static const char TIMING[] =
            "{\"result\":{\"status\":{\"print_stats\":{\"print_duration\":600.0,"
            "\"total_duration\":1800.0},\"display_status\":{\"progress\":0.5}}}}";
        static const char PAUSED_ELAPSED[] =
            "{\"result\":{\"status\":{\"print_stats\":{\"total_duration\":3000.0}}}}";
        ps_session timing;
        ps_session_init(&timing);
        PS_CHECK(merge_status_json(&timing, TIMING, strlen(TIMING), 500));
        PS_CHECK(timing.snapshot.print_duration_s == 600u);
        PS_CHECK(timing.snapshot.estimated_total_s == 1200u);
        PS_CHECK(merge_status_json(&timing, PAUSED_ELAPSED, strlen(PAUSED_ELAPSED), 600));
        PS_CHECK(timing.snapshot.print_duration_s == 600u);
        PS_CHECK(timing.snapshot.estimated_total_s == 1200u);
    }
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

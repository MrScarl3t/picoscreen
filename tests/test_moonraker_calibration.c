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

void test_m19_capabilities(void) {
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

    char status_lights[] = "{\"result\":{\"objects\":[\"neopixel status\",\"output_pin light\"]}}";
    PS_CHECK(ps_parse_objects_list(status_lights, strlen(status_lights), &capabilities) == PS_OK);
    PS_CHECK((capabilities.flags & PS_CAP_LIGHT) == 0);
    char controllable_light[] = "{\"result\":{\"objects\":[\"led light0\"]}}";
    PS_CHECK(ps_parse_objects_list(controllable_light, strlen(controllable_light), &capabilities) ==
             PS_OK);
    PS_CHECK((capabilities.flags & PS_CAP_LIGHT) != 0);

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

void test_m19_chamber(void) {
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

void test_configfile_calibration(void) {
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

    {
        static const char SCALAR_LEGACY[] =
            "{\"result\":{\"status\":{\"configfile\":{\"settings\":{"
            "\"bed_mesh\":{\"probe_count\":9},"
            "\"input_shaper\":{\"shaper_type\":\"mzv\",\"shaper_freq\":50.0}}}}}}";
        static const char CONFIG_LEGACY[] =
            "{\"result\":{\"status\":{\"configfile\":{\"config\":{"
            "\"bed_mesh\":{\"probe_count\":5},"
            "\"input_shaper\":{\"shaper_type\":\"ei\",\"shaper_freq\":40.0}}}}}}";
        PS_CHECK(merge_status_json(&session, SCALAR_LEGACY, strlen(SCALAR_LEGACY), 600));
        cal = ps_session_calibration_get(&session);
        PS_CHECK(cal != NULL && cal->mesh_count_valid);
        PS_CHECK(cal->probe_count_x == 9 && cal->probe_count_y == 9);
        PS_CHECK(cal->shaper_x_valid && cal->shaper_y_valid);
        PS_CHECK(strcmp(cal->shaper_type_x, "mzv") == 0);
        PS_CHECK(strcmp(cal->shaper_type_y, "mzv") == 0);
        PS_CHECK(fabsf(cal->shaper_freq_x - 50.0f) < 0.001f);
        PS_CHECK(fabsf(cal->shaper_freq_y - 50.0f) < 0.001f);
        PS_CHECK(merge_status_json(&session, CONFIG_LEGACY, strlen(CONFIG_LEGACY), 700));
        cal = ps_session_calibration_get(&session);
        PS_CHECK(cal != NULL && cal->mesh_count_valid);
        PS_CHECK(cal->probe_count_x == 5 && cal->probe_count_y == 5);
        PS_CHECK(cal->shaper_x_valid && cal->shaper_y_valid);
        PS_CHECK(strcmp(cal->shaper_type_x, "ei") == 0);
        PS_CHECK(fabsf(cal->shaper_freq_y - 40.0f) < 0.001f);
    }
}

void test_raw_calibration_cfg(void) {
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

    static ps_session sessions[5];
    for (size_t i = 0; i < 5; i++) {
        char cfg[96];
        int length = snprintf(cfg, sizeof(cfg), "[extruder]\nmax_temp: %zu\n", 200 + i);
        ps_session_init(&sessions[i]);
        ps_session_apply_calibration_cfg(&sessions[i], cfg, (size_t)length);
    }
    for (size_t i = 0; i < 5; i++) {
        const ps_calibration *distinct = ps_session_calibration_get(&sessions[i]);
        PS_CHECK(distinct != NULL && distinct->extruder_max_temp_valid &&
                 distinct->extruder_max_temp == (float)(200 + i));
    }
    ps_session_init(&sessions[0]);
    PS_CHECK(!ps_session_calibration_get(&sessions[0])->extruder_max_temp_valid);
}

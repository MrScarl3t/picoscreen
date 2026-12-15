/*
 * Purpose: Owns the LVGL subjects that mirror the printer snapshot for eco screens.
 * Ownership: Module-owned global subjects and static string buffers.
 * Threading: Initialise and update from the single UI thread.
 * Lifetime: Process lifetime; no per-update allocation.
 * Related: ui/ps_subjects.h, ui/ps_ui.c
 */
#include "ui/ps_subjects.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

lv_subject_t *ps_subj_hotend;
lv_subject_t *ps_subj_hotend_tgt;
lv_subject_t *ps_subj_bed;
lv_subject_t *ps_subj_bed_tgt;
lv_subject_t *ps_subj_chamber;
lv_subject_t *ps_subj_chamber_tgt;
lv_subject_t *ps_subj_mcu_temp;
lv_subject_t *ps_subj_host_temp;
lv_subject_t *ps_subj_progress;
lv_subject_t *ps_subj_speed;
lv_subject_t *ps_subj_flow;
lv_subject_t *ps_subj_layer;
lv_subject_t *ps_subj_layers;
lv_subject_t *ps_subj_eta_min;
lv_subject_t *ps_subj_state;
lv_subject_t *ps_subj_light;
lv_subject_t *ps_subj_alert_count;
lv_subject_t *ps_subj_fan0;
lv_subject_t *ps_subj_fan1;
lv_subject_t *ps_subj_fan2;
lv_subject_t *ps_subj_fan_part;
lv_subject_t *ps_subj_fan_aux;
lv_subject_t *ps_subj_light_pct;
lv_subject_t *ps_subj_queue_count;
lv_subject_t *ps_subj_update_pending;
lv_subject_t *ps_subj_host_pressure;
lv_subject_t *ps_subj_alert_text;
lv_subject_t *ps_subj_link_text;
lv_subject_t *ps_subj_console;
lv_subject_t *ps_subj_screen;
lv_subject_t *ps_subj_zoffset;
lv_subject_t *ps_subj_pa;
lv_subject_t *ps_subj_accel;
lv_subject_t *ps_subj_velocity;
lv_subject_t *ps_subj_mesh_profile;
lv_subject_t *ps_subj_mesh_seq;
lv_subject_t *ps_subj_status;
lv_subject_t *ps_subj_filename;
lv_subject_t *ps_subj_theme;
lv_subject_t *ps_subj_link;
lv_subject_t *ps_subj_stale;

static char s_status_buf[64];
static char s_status_prev[64];
static char s_file_buf[PS_FILENAME_MAX];
static char s_file_prev[PS_FILENAME_MAX];
static char s_zoff_buf[16];
static char s_zoff_prev[16];
static char s_pa_buf[16];
static char s_pa_prev[16];
static char s_accel_buf[16];
static char s_accel_prev[16];
static char s_velocity_buf[16];
static char s_velocity_prev[16];
static char s_mesh_profile_buf[64];
static char s_mesh_profile_prev[64];
static char s_alert_buf[PS_MESSAGE_MAX];
static char s_alert_prev[PS_MESSAGE_MAX];
static char s_link_buf[24];
static char s_link_prev[24];
static char s_console_buf[PS_UI_CONSOLE_WIDTH];
static char s_console_prev[PS_UI_CONSOLE_WIDTH];
static int32_t s_zoff_value;
static bool s_zoff_valid;
static bool s_mesh_prev_valid;
static uint8_t s_mesh_prev_rows;
static uint8_t s_mesh_prev_cols;
static char s_mesh_prev_profile[64];
static float s_mesh_prev[9][9];
static int32_t s_mesh_seq;

static int32_t round_c(float v) {
    return (int32_t)(v >= 0.0f ? v + 0.5f : v - 0.5f);
}

static int32_t to_deg(float v) {
    return round_c(v);
}

void ps_subjects_init(void) {
    static bool ready;
    if (ready)
        return;
    ready = true;
    ps_subj_hotend = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_hotend, 0);
    ps_subj_hotend_tgt = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_hotend_tgt, 0);
    ps_subj_bed = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_bed, 0);
    ps_subj_bed_tgt = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_bed_tgt, 0);
    ps_subj_chamber = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_chamber, 0);
    ps_subj_chamber_tgt = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_chamber_tgt, 0);
    ps_subj_mcu_temp = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_mcu_temp, -1);
    ps_subj_host_temp = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_host_temp, -1);
    ps_subj_progress = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_progress, 0);
    ps_subj_speed = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_speed, 100);
    ps_subj_flow = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_flow, 100);
    ps_subj_layer = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_layer, 0);
    ps_subj_layers = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_layers, 0);
    ps_subj_eta_min = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_eta_min, 0);
    ps_subj_state = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_state, PS_PRINT_STANDBY);
    ps_subj_light = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_light, 0);
    ps_subj_alert_count = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_alert_count, 0);
    ps_subj_fan0 = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_fan0, 0);
    ps_subj_fan1 = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_fan1, 0);
    ps_subj_fan2 = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_fan2, 0);
    ps_subj_fan_part = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_fan_part, 0);
    ps_subj_fan_aux = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_fan_aux, 0);
    ps_subj_light_pct = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_light_pct, 0);
    ps_subj_queue_count = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_queue_count, 0);
    ps_subj_update_pending = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_update_pending, 0);
    ps_subj_host_pressure = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_host_pressure, 0);
    ps_subj_screen = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_screen, 0);
    ps_subj_theme = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_theme, M3E_MODE_DARK);
    ps_subj_link = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_link, PS_LINK_DISCONNECTED);
    ps_subj_stale = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_stale, 0);
    ps_subj_zoffset = lv_subject_create(LV_SUBJECT_TYPE_STRING);
    lv_subject_set_string_buffer_static(ps_subj_zoffset, s_zoff_buf, s_zoff_prev,
                                        sizeof(s_zoff_buf));
    lv_subject_set_string(ps_subj_zoffset, "0.00");
    ps_subj_pa = lv_subject_create(LV_SUBJECT_TYPE_STRING);
    lv_subject_set_string_buffer_static(ps_subj_pa, s_pa_buf, s_pa_prev, sizeof(s_pa_buf));
    lv_subject_set_string(ps_subj_pa, "--");
    ps_subj_accel = lv_subject_create(LV_SUBJECT_TYPE_STRING);
    lv_subject_set_string_buffer_static(ps_subj_accel, s_accel_buf, s_accel_prev,
                                        sizeof(s_accel_buf));
    lv_subject_set_string(ps_subj_accel, "--");
    ps_subj_velocity = lv_subject_create(LV_SUBJECT_TYPE_STRING);
    lv_subject_set_string_buffer_static(ps_subj_velocity, s_velocity_buf, s_velocity_prev,
                                        sizeof(s_velocity_buf));
    lv_subject_set_string(ps_subj_velocity, "--");
    ps_subj_mesh_profile = lv_subject_create(LV_SUBJECT_TYPE_STRING);
    lv_subject_set_string_buffer_static(ps_subj_mesh_profile, s_mesh_profile_buf,
                                        s_mesh_profile_prev, sizeof(s_mesh_profile_buf));
    lv_subject_set_string(ps_subj_mesh_profile, "None");
    ps_subj_mesh_seq = lv_subject_create(LV_SUBJECT_TYPE_INT);
    lv_subject_set_int(ps_subj_mesh_seq, 0);
    ps_subj_status = lv_subject_create(LV_SUBJECT_TYPE_STRING);
    lv_subject_set_string_buffer_static(ps_subj_status, s_status_buf, s_status_prev,
                                        sizeof(s_status_buf));
    lv_subject_set_string(ps_subj_status, "Ready");
    ps_subj_filename = lv_subject_create(LV_SUBJECT_TYPE_STRING);
    lv_subject_set_string_buffer_static(ps_subj_filename, s_file_buf, s_file_prev,
                                        sizeof(s_file_buf));
    lv_subject_set_string(ps_subj_filename, "No file selected");
    ps_subj_alert_text = lv_subject_create(LV_SUBJECT_TYPE_STRING);
    lv_subject_set_string_buffer_static(ps_subj_alert_text, s_alert_buf, s_alert_prev,
                                        sizeof(s_alert_buf));
    lv_subject_set_string(ps_subj_alert_text, "");
    ps_subj_link_text = lv_subject_create(LV_SUBJECT_TYPE_STRING);
    lv_subject_set_string_buffer_static(ps_subj_link_text, s_link_buf, s_link_prev,
                                        sizeof(s_link_buf));
    lv_subject_set_string(ps_subj_link_text, "Offline");
    ps_subj_console = lv_subject_create(LV_SUBJECT_TYPE_STRING);
    lv_subject_set_string_buffer_static(ps_subj_console, s_console_buf, s_console_prev,
                                        sizeof(s_console_buf));
    lv_subject_set_string(ps_subj_console, "");
}

static void pub_int(lv_subject_t *subject, int32_t value) {
    if (subject != NULL && lv_subject_get_int(subject) != value) {
        lv_subject_set_int(subject, value);
    }
}

static void pub_str(lv_subject_t *subject, const char *value) {
    const char *current;
    if (subject == NULL) {
        return;
    }
    current = lv_subject_get_string(subject);
    if (current == NULL || strcmp(current, value) != 0) {
        lv_subject_set_string(subject, value);
    }
}

static void set_status(ps_print_state state) {
    const char *text = ps_print_state_name(state);
    pub_str(ps_subj_status, text ? text : "Unknown");
}

static const char *link_text(const ps_ui_model *m) {
    if (m->link_stale) {
        return "Stale";
    }
    switch (m->link_state) {
    case PS_LINK_LIVE:
        return "Live";
    case PS_LINK_CONNECTING:
        return "Connecting";
    case PS_LINK_STALE:
        return "Stale";
    default:
        return "Offline";
    }
}

static const char *alert_text(const ps_ui_model *m) {
    if (m->alert_count > 0 && m->alerts[0][0] != '\0') {
        return m->alerts[0];
    }
    return m->snap.message;
}

static const char *console_text(const ps_ui_model *m) {
    if (m->console_count == 0 || m->console_count > PS_UI_CONSOLE_LINES) {
        return "";
    }
    return m->console[m->console_count - 1];
}

static void publish_tune(const ps_ui_model *m) {
    char buf[16];
    const char *profile;
    if (m->snap.pressure_advance_valid) {
        snprintf(buf, sizeof(buf), "%.2f", m->snap.pressure_advance);
        pub_str(ps_subj_pa, buf);
    } else {
        pub_str(ps_subj_pa, "--");
    }
    if (m->snap.max_accel_valid) {
        snprintf(buf, sizeof(buf), "%.0f", m->snap.max_accel);
        pub_str(ps_subj_accel, buf);
    } else {
        pub_str(ps_subj_accel, "--");
    }
    if (m->snap.max_velocity_valid) {
        snprintf(buf, sizeof(buf), "%.1f", m->snap.max_velocity);
        pub_str(ps_subj_velocity, buf);
    } else {
        pub_str(ps_subj_velocity, "--");
    }
    profile = (m->snap.mesh_valid && m->snap.mesh_profile[0]) ? m->snap.mesh_profile : "None";
    pub_str(ps_subj_mesh_profile, profile);
}

static bool mesh_changed(const ps_ui_model *m, uint8_t rows, uint8_t cols) {
    bool changed = false;
    if (m->snap.mesh_valid != s_mesh_prev_valid || rows != s_mesh_prev_rows ||
        cols != s_mesh_prev_cols || strcmp(m->snap.mesh_profile, s_mesh_prev_profile) != 0) {
        changed = true;
    } else {
        for (uint8_t r = 0; r < rows && !changed; r++)
            for (uint8_t c = 0; c < cols; c++)
                if (m->snap.mesh[r][c] != s_mesh_prev[r][c]) {
                    changed = true;
                    break;
                }
    }
    if (!changed)
        return false;
    s_mesh_prev_valid = m->snap.mesh_valid;
    s_mesh_prev_rows = rows;
    s_mesh_prev_cols = cols;
    snprintf(s_mesh_prev_profile, sizeof(s_mesh_prev_profile), "%s", m->snap.mesh_profile);
    memset(s_mesh_prev, 0, sizeof(s_mesh_prev));
    for (uint8_t r = 0; r < rows; r++)
        for (uint8_t c = 0; c < cols; c++)
            s_mesh_prev[r][c] = m->snap.mesh[r][c];
    return true;
}

static void publish_mesh(const ps_ui_model *m) {
    uint8_t rows = m->snap.mesh_rows > 9 ? 9 : m->snap.mesh_rows;
    uint8_t cols = m->snap.mesh_cols > 9 ? 9 : m->snap.mesh_cols;
    if (mesh_changed(m, rows, cols)) {
        s_mesh_seq++;
        pub_int(ps_subj_mesh_seq, s_mesh_seq);
    }
}

void ps_subjects_update(const ps_ui_model *m) {
    int32_t progress;
    int32_t pending = 0;
    int32_t pressure = 0;
    char zoff[16];
    float z;
    int32_t z100;
    if (!m)
        return;
    pub_int(ps_subj_hotend, to_deg(m->snap.hotend.current_c));
    pub_int(ps_subj_hotend_tgt, to_deg(m->snap.hotend.target_c));
    pub_int(ps_subj_bed, to_deg(m->snap.bed.current_c));
    pub_int(ps_subj_bed_tgt, to_deg(m->snap.bed.target_c));
    pub_int(ps_subj_chamber, to_deg(m->snap.chamber.current_c));
    pub_int(ps_subj_chamber_tgt, to_deg(m->snap.chamber.target_c));
    /* -1 keeps the UI honest when Moonraker does not expose the sensor. */
    pub_int(ps_subj_mcu_temp, m->mcu_temp_valid ? to_deg(m->mcu_temp_c) : -1);
    pub_int(ps_subj_host_temp, m->host_temp_valid ? to_deg(m->host_temp_c) : -1);
    progress = round_c(m->snap.progress * 100.0f);
    if (progress < 0)
        progress = 0;
    if (progress > 100)
        progress = 100;
    pub_int(ps_subj_progress, progress);
    pub_int(ps_subj_speed, round_c(m->snap.speed_factor * 100.0f));
    pub_int(ps_subj_flow, round_c(m->snap.flow_factor * 100.0f));
    pub_int(ps_subj_layer, m->layer);
    pub_int(ps_subj_layers, m->layers);
    pub_int(ps_subj_eta_min, (int32_t)(m->eta_s / 60u));
    pub_int(ps_subj_state, (int32_t)m->snap.state);
    pub_int(ps_subj_light, m->light_on ? 1 : 0);
    pub_int(ps_subj_light_pct, m->light_on ? 100 : 0);
    pub_int(ps_subj_alert_count, m->alert_count);
    pub_int(ps_subj_queue_count, m->queue_count);
    pub_int(ps_subj_fan0, m->fans[0]);
    pub_int(ps_subj_fan1, m->fan_count > 1 ? m->fans[1] : m->fans[0]);
    pub_int(ps_subj_fan2, m->fan_count > 2 ? m->fans[2] : m->fans[0]);
    pub_int(ps_subj_fan_part, m->fans[0]);
    pub_int(ps_subj_fan_aux, m->fan_count > 1 ? m->fans[1] : m->fans[0]);
    pub_int(ps_subj_theme, (int32_t)m->theme);
    pub_int(ps_subj_link, m->link_state);
    pub_int(ps_subj_stale, m->link_stale ? 1 : 0);
    pub_str(ps_subj_link_text, link_text(m));
#if PS_TIER_ID >= 4
    pending = (int32_t)ps_updates_pending(&m->updates);
#else
    pending = (int32_t)m->update_pending;
#endif
    pub_int(ps_subj_update_pending, pending);
    pressure = (int32_t)m->diag.rss_kib;
    if (pressure == 0) {
        pressure = m->host_pressure;
    }
    pub_int(ps_subj_host_pressure, pressure);
    pub_str(ps_subj_alert_text, alert_text(m));
    pub_str(ps_subj_console, console_text(m));

    z = m->z_offset;
    z100 = (int32_t)(z * 100.0f + (z >= 0 ? 0.5f : -0.5f));
    if (!s_zoff_valid || z100 != s_zoff_value) {
        snprintf(zoff, sizeof(zoff), "%s%d.%02d", z100 < 0 ? "-" : "", abs(z100) / 100,
                 abs(z100) % 100);
        s_zoff_value = z100;
        s_zoff_valid = true;
        pub_str(ps_subj_zoffset, zoff);
    }
    publish_tune(m);
    publish_mesh(m);
    set_status(m->snap.state);
    pub_str(ps_subj_filename, m->snap.filename[0] ? m->snap.filename : "No file selected");
}

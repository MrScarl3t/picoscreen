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
lv_subject_t *ps_subj_screen;
lv_subject_t *ps_subj_zoffset;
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
    ps_subj_status = lv_subject_create(LV_SUBJECT_TYPE_STRING);
    lv_subject_set_string_buffer_static(ps_subj_status, s_status_buf, s_status_prev,
                                        sizeof(s_status_buf));
    lv_subject_set_string(ps_subj_status, "Ready");
    ps_subj_filename = lv_subject_create(LV_SUBJECT_TYPE_STRING);
    lv_subject_set_string_buffer_static(ps_subj_filename, s_file_buf, s_file_prev,
                                        sizeof(s_file_buf));
    lv_subject_set_string(ps_subj_filename, "No file selected");
}

static void set_status(ps_print_state state) {
    const char *text = ps_print_state_name(state);
    if (!text)
        text = "Unknown";
    lv_subject_set_string(ps_subj_status, text);
}

void ps_subjects_update(const ps_ui_model *m) {
    if (!m)
        return;
    lv_subject_set_int(ps_subj_hotend, to_deg(m->snap.hotend.current_c));
    lv_subject_set_int(ps_subj_hotend_tgt, to_deg(m->snap.hotend.target_c));
    lv_subject_set_int(ps_subj_bed, to_deg(m->snap.bed.current_c));
    lv_subject_set_int(ps_subj_bed_tgt, to_deg(m->snap.bed.target_c));
    lv_subject_set_int(ps_subj_chamber, to_deg(m->snap.chamber.current_c));
    lv_subject_set_int(ps_subj_chamber_tgt, to_deg(m->snap.chamber.target_c));
    int32_t progress = round_c(m->snap.progress * 100.0f);
    if (progress < 0)
        progress = 0;
    if (progress > 100)
        progress = 100;
    lv_subject_set_int(ps_subj_progress, progress);
    lv_subject_set_int(ps_subj_speed, round_c(m->snap.speed_factor * 100.0f));
    lv_subject_set_int(ps_subj_flow, round_c(m->snap.flow_factor * 100.0f));
    lv_subject_set_int(ps_subj_layer, m->layer);
    lv_subject_set_int(ps_subj_layers, m->layers);
    lv_subject_set_int(ps_subj_eta_min, (int32_t)(m->eta_s / 60u));
    lv_subject_set_int(ps_subj_state, (int32_t)m->snap.state);
    lv_subject_set_int(ps_subj_light, m->light_on ? 1 : 0);
    lv_subject_set_int(ps_subj_alert_count, m->alert_count);
    lv_subject_set_int(ps_subj_fan0, m->fans[0]);
    lv_subject_set_int(ps_subj_fan1, m->fan_count > 1 ? m->fans[1] : m->fans[0]);
    lv_subject_set_int(ps_subj_fan2, m->fan_count > 2 ? m->fans[2] : m->fans[0]);
    lv_subject_set_int(ps_subj_theme, (int32_t)m->theme);
    lv_subject_set_int(ps_subj_link, m->link_state);
    lv_subject_set_int(ps_subj_stale, m->link_stale ? 1 : 0);

    char zoff[16];
    float z = m->z_offset;
    int32_t z100 = (int32_t)(z * 100.0f + (z >= 0 ? 0.5f : -0.5f));
    snprintf(zoff, sizeof(zoff), "%s%d.%02d", z100 < 0 ? "-" : "", abs(z100) / 100,
             abs(z100) % 100);
    lv_subject_set_string(ps_subj_zoffset, zoff);
    set_status(m->snap.state);
    lv_subject_set_string(ps_subj_filename,
                          m->snap.filename[0] ? m->snap.filename : "No file selected");
}

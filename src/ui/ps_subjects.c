/*
 * Purpose: Owns the LVGL subjects that mirror the printer snapshot for eco screens.
 * Ownership: Module-owned global subjects and static string buffers.
 * Threading: Initialise and update from the single UI thread.
 * Lifetime: Process lifetime; no per-update allocation.
 * Related: ui/ps_subjects.h, ui/ps_ui.c
 */
#include "ui/ps_subjects.h"
#include "ui/ps_subjects_detail.h"
#include "ui/ps_subjects_text.h"

#include <math.h>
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
lv_subject_t *ps_subj_elapsed_text;
lv_subject_t *ps_subj_print_stats;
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
static char s_elapsed_buf[32];
static char s_elapsed_prev[32];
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
    ps_subj_elapsed_text = lv_subject_create(LV_SUBJECT_TYPE_STRING);
    lv_subject_set_string_buffer_static(ps_subj_elapsed_text, s_elapsed_buf, s_elapsed_prev,
                                        sizeof(s_elapsed_buf));
    lv_subject_set_string(ps_subj_elapsed_text, "Elapsed 0h00m");
    ps_subj_print_stats = lv_subject_create(LV_SUBJECT_TYPE_INT);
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

/*
 * Purpose: Declares the LVGL subject bridge shared by every eco screen.
 * Ownership: Subjects are module globals owned by ps_subjects.c.
 * Threading: Update from the single UI thread only.
 * Lifetime: Value subjects live for the process; string buffers are static.
 * Related: ui/ps_subjects.c, ui/ps_ui_m3.h, LVGL 9.6 lv_subject
 */
#ifndef PS_SUBJECTS_H
#define PS_SUBJECTS_H

#include <stdint.h>

#include "ui/ps_ui_types.h"

#include "lvgl.h"

extern lv_subject_t *ps_subj_hotend;
extern lv_subject_t *ps_subj_hotend_tgt;
extern lv_subject_t *ps_subj_bed;
extern lv_subject_t *ps_subj_bed_tgt;
extern lv_subject_t *ps_subj_chamber;
extern lv_subject_t *ps_subj_chamber_tgt;
/* -1 means the printer did not expose the sensor. */
extern lv_subject_t *ps_subj_mcu_temp;
extern lv_subject_t *ps_subj_host_temp;
extern lv_subject_t *ps_subj_progress;
extern lv_subject_t *ps_subj_speed;
extern lv_subject_t *ps_subj_flow;
extern lv_subject_t *ps_subj_layer;
extern lv_subject_t *ps_subj_layers;
extern lv_subject_t *ps_subj_eta_min;
extern lv_subject_t *ps_subj_elapsed_text;
/* Notifies after the current print metrics have been published. */
extern lv_subject_t *ps_subj_print_stats;
extern lv_subject_t *ps_subj_state;
extern lv_subject_t *ps_subj_light;
extern lv_subject_t *ps_subj_alert_count;
extern lv_subject_t *ps_subj_fan0;
extern lv_subject_t *ps_subj_fan1;
extern lv_subject_t *ps_subj_fan2;
extern lv_subject_t *ps_subj_fan_part;
extern lv_subject_t *ps_subj_fan_aux;
extern lv_subject_t *ps_subj_light_pct;
extern lv_subject_t *ps_subj_queue_count;
extern lv_subject_t *ps_subj_update_pending;
extern lv_subject_t *ps_subj_host_pressure;
extern lv_subject_t *ps_subj_alert_text;
extern lv_subject_t *ps_subj_link_text;
extern lv_subject_t *ps_subj_console;
extern lv_subject_t *ps_subj_console_commands;
extern lv_subject_t *ps_subj_screen;
extern lv_subject_t *ps_subj_zoffset;
extern lv_subject_t *ps_subj_pa;
extern lv_subject_t *ps_subj_accel;
extern lv_subject_t *ps_subj_velocity;
extern lv_subject_t *ps_subj_mesh_profile;
extern lv_subject_t *ps_subj_mesh_seq;
extern lv_subject_t *ps_subj_status;
extern lv_subject_t *ps_subj_filename;
extern lv_subject_t *ps_subj_theme;
extern lv_subject_t *ps_subj_link;
extern lv_subject_t *ps_subj_stale;

/* Initialises every subject once after lv_init(). */
void ps_subjects_init(void);

/* Publishes a model snapshot into the subjects. */
void ps_subjects_update(const ps_ui_model *model);
void ps_subjects_publish_console(const ps_ui_model *model);

#endif /* PS_SUBJECTS_H */

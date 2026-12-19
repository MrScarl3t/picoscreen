#include "ui/ps_subjects_detail.h"

#include <stdio.h>
#include <string.h>

#include "ui/ps_subjects.h"

static bool s_mesh_valid;
static uint8_t s_mesh_rows;
static uint8_t s_mesh_cols;
static char s_mesh_profile[64];
static float s_mesh[9][9];
static int32_t s_mesh_seq;

static void publish_int(lv_subject_t *subject, int32_t value) {
    if (subject && lv_subject_get_int(subject) != value)
        lv_subject_set_int(subject, value);
}

static void publish_string(lv_subject_t *subject, const char *value) {
    const char *current = subject ? lv_subject_get_string(subject) : NULL;
    if (subject && (!current || strcmp(current, value) != 0))
        lv_subject_set_string(subject, value);
}

void ps_subjects_publish_tune(const ps_ui_model *m) {
    char buf[16];
    if (m->snap.pressure_advance_valid) {
        snprintf(buf, sizeof(buf), "%.2f", m->snap.pressure_advance);
        publish_string(ps_subj_pa, buf);
    } else {
        publish_string(ps_subj_pa, "--");
    }
    if (m->snap.max_accel_valid) {
        snprintf(buf, sizeof(buf), "%.0f", m->snap.max_accel);
        publish_string(ps_subj_accel, buf);
    } else {
        publish_string(ps_subj_accel, "--");
    }
    if (m->snap.max_velocity_valid) {
        snprintf(buf, sizeof(buf), "%.1f", m->snap.max_velocity);
        publish_string(ps_subj_velocity, buf);
    } else {
        publish_string(ps_subj_velocity, "--");
    }
    publish_string(ps_subj_mesh_profile,
                   (m->snap.mesh_valid && m->snap.mesh_profile[0]) ? m->snap.mesh_profile : "None");
}

void ps_subjects_publish_mesh(const ps_ui_model *m) {
    uint8_t rows = m->snap.mesh_rows > 9 ? 9 : m->snap.mesh_rows;
    uint8_t cols = m->snap.mesh_cols > 9 ? 9 : m->snap.mesh_cols;
    bool changed = m->snap.mesh_valid != s_mesh_valid || rows != s_mesh_rows ||
                   cols != s_mesh_cols || strcmp(m->snap.mesh_profile, s_mesh_profile) != 0;
    for (uint8_t r = 0; r < rows && !changed; r++)
        for (uint8_t c = 0; c < cols; c++)
            if (m->snap.mesh[r][c] != s_mesh[r][c]) {
                changed = true;
                break;
            }
    if (!changed)
        return;
    s_mesh_valid = m->snap.mesh_valid;
    s_mesh_rows = rows;
    s_mesh_cols = cols;
    snprintf(s_mesh_profile, sizeof(s_mesh_profile), "%s", m->snap.mesh_profile);
    memset(s_mesh, 0, sizeof(s_mesh));
    for (uint8_t r = 0; r < rows; r++)
        for (uint8_t c = 0; c < cols; c++)
            s_mesh[r][c] = m->snap.mesh[r][c];
    publish_int(ps_subj_mesh_seq, ++s_mesh_seq);
}

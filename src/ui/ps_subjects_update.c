#include "ui/ps_subjects.h"
#include "ui/ps_subjects_detail.h"
#include "ui/ps_subjects_text.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int32_t s_zoff_value;
static bool s_zoff_valid;

static int32_t round_c(float v) {
    if (!isfinite(v))
        return 0;
    if (v >= 2147483520.0f)
        return INT32_MAX;
    if (v <= -2147483520.0f)
        return -INT32_MAX;
    return (int32_t)(v >= 0.0f ? v + 0.5f : v - 0.5f);
}

static int32_t to_deg(float v) {
    return round_c(v);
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

void ps_subjects_publish_console(const ps_ui_model *m) {
    static uint32_t sequence;
    static uint8_t count;
    static ps_console_direction direction;
    static bool live;
    bool connected = m->link_state == PS_LINK_LIVE;

    if (sequence == m->console_seq && count == m->console_count &&
        direction == m->console_direction && live == connected)
        return;

    sequence = m->console_seq;
    count = m->console_count;
    direction = m->console_direction;
    live = connected;
    if (ps_subj_console) {
        int32_t revision = lv_subject_get_int(ps_subj_console);
        lv_subject_set_int(ps_subj_console, revision == INT32_MAX ? 0 : revision + 1);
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
    char elapsed[32];
    snprintf(elapsed, sizeof(elapsed), "Elapsed %uh%02um",
             (unsigned)(m->snap.print_duration_s / 3600u),
             (unsigned)((m->snap.print_duration_s / 60u) % 60u));
    pub_str(ps_subj_elapsed_text, elapsed);
    pub_int(ps_subj_state, (int32_t)m->snap.state);
    pub_int(ps_subj_light, m->light_on ? 1 : 0);
    pub_int(ps_subj_light_pct, m->light_on ? m->snap.light_percent : 0);
    pub_int(ps_subj_alert_count, m->alert_count);
    pub_int(ps_subj_queue_count, m->queue_count);
    pub_int(ps_subj_fan0, m->fans[0]);
    pub_int(ps_subj_fan1, m->fan_count > 1 ? m->fans[1] : 0);
    pub_int(ps_subj_fan2, m->fan_count > 2 ? m->fans[2] : 0);
    pub_int(ps_subj_fan_part, m->fans[0]);
    pub_int(ps_subj_fan_aux, m->fan_count > 1 ? m->fans[1] : 0);
    pub_int(ps_subj_theme, (int32_t)m->theme);
    pub_int(ps_subj_link, m->link_state);
    pub_int(ps_subj_stale, m->link_stale ? 1 : 0);
    pub_str(ps_subj_link_text, ps_subjects_link_text(m));
#if PS_TIER_ID >= 3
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
    pub_str(ps_subj_alert_text, ps_subjects_alert_text(m));
    ps_subjects_publish_console(m);

    z = m->z_offset;
    z100 = round_c(z * 100.0f);
    if (!s_zoff_valid || z100 != s_zoff_value) {
        snprintf(zoff, sizeof(zoff), "%s%d.%02d", z100 < 0 ? "-" : "", abs(z100) / 100,
                 abs(z100) % 100);
        s_zoff_value = z100;
        s_zoff_valid = true;
        pub_str(ps_subj_zoffset, zoff);
    }
    ps_subjects_publish_tune(m);
    ps_subjects_publish_mesh(m);
    set_status(m->snap.state);
    pub_str(ps_subj_filename, m->snap.filename[0] ? m->snap.filename : "No file selected");
    if (ps_subj_print_stats)
        lv_subject_notify(ps_subj_print_stats);
}

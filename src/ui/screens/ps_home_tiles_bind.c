#include "ui/screens/ps_home_tiles_int.h"

#include <stdio.h>

#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"

static const char *thermal_status(const ps_ui_model *m, const ps_heater_state *h) {
    bool compact = ps_ui_m3_tokens_compact();
    if (m->link_state != PS_LINK_LIVE)
        return compact ? PS_UI_TR(home_stale) : "Stale reading";
    if (!h->present)
        return "-";
    if (h->target_c <= 0.0f)
        return h->current_c > 35.0f ? (compact ? PS_UI_TR(home_cool) : "Cooling")
                                    : (compact ? PS_UI_TR(off) : "Heater off");
    float diff = h->current_c - h->target_c;
    if (diff < 0.0f)
        diff = -diff;
    if (diff <= 2.0f)
        return compact ? PS_UI_TR(home_ready) : PS_UI_TR(at_target);
    return h->current_c < h->target_c ? "Heating" : (compact ? PS_UI_TR(home_cool) : "Cooling");
}

static void tile_status_changed(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    lv_obj_t *label = lv_observer_get_target(observer);
    int id = (int)(intptr_t)lv_observer_get_user_data(observer);
    const ps_ui_model *m = ps_ui_model_get();
    const char *status;
    switch (id) {
    case PS_TILE_LIGHT:
        status = m->light_on ? PS_UI_TR(on) : PS_UI_TR(off);
        break;
    case PS_TILE_FANS:
        status = m->fans[0] ? PS_UI_TR(running) : PS_UI_TR(home_all_off);
        break;
    case PS_TILE_ALERTS:
        status = m->alert_count ? (ps_ui_m3_tokens_compact() ? PS_UI_TR(view_alerts) : m->alerts[0])
                                : PS_UI_TR(no_alerts);
        break;
    default:
        status = thermal_status(m, heater_state(m, id == PS_TILE_BED       ? PS_HEATER_BED
                                                   : id == PS_TILE_CHAMBER ? PS_HEATER_CHAMBER
                                                                           : PS_HEATER_TOOLHEAD));
        break;
    }
    lv_label_set_text(label, status);
}

static void light_value_changed(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    lv_obj_t *label = lv_observer_get_target(observer);
    int pct = lv_subject_get_int(ps_subj_light_pct);
    if (ps_ui_model_get()->light_on && pct == 0)
        lv_label_set_text(label, "--");
    else
        lv_label_set_text_fmt(label, "%d%%", pct);
}

static void alert_count_changed(lv_observer_t *observer, lv_subject_t *subject) {
    lv_obj_t *label = lv_observer_get_target(observer);
    int count = lv_subject_get_int(subject);
    char text[24];
    if (count > 0) {
        snprintf(text, sizeof(text), "%d Active", count);
        ps_ui_m3_style_apply_fg(label, PS_UI_M3_ROLE_ERROR);
    } else {
        snprintf(text, sizeof(text), "OK");
        ps_ui_m3_style_apply_fg(label, PS_UI_M3_ROLE_ON_SURFACE);
    }
    lv_label_set_text(label, text);
}

static void cooldown_changed(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    lv_obj_t *value = lv_observer_get_target(observer);
    lv_obj_t *subtitle = lv_observer_get_user_data(observer);
    const ps_ui_model *model = ps_ui_model_get();
    bool active = heaters_targeted(model);
    lv_label_set_text(value, active ? PS_UI_TR(on) : PS_UI_TR(off));
    lv_label_set_text(subtitle, active ? "" : PS_UI_TR(home_all_off));
}

static void observe_status(lv_obj_t *label, lv_subject_t *subject, int id) {
    lv_subject_add_observer_obj(subject, tile_status_changed, label, (void *)(intptr_t)id);
}

void ps_home_tile_bind(ps_tile t, int id, const ps_ui_model *m) {
    char buf[48];
    if (id == PS_TILE_COLORS)
        return;
    if (id == PS_TILE_LIGHT && !(m->caps.flags & PS_CAP_LIGHT)) {
        lv_label_set_text(t.value, "Settings");
        lv_label_set_text(t.sub, "");
        return;
    }
    int heat = id == PS_TILE_BED ? PS_HEATER_BED : PS_HEATER_TOOLHEAD;
    bool ready = id == PS_TILE_LIGHT    ? m->light_valid || m->snap.light_present || m->light_on
                 : id == PS_TILE_FANS   ? m->fan_count > 0 || (m->caps.flags & PS_CAP_FAN) != 0u
                 : id == PS_TILE_COLORS ? m->color_count > 0
                 : id == PS_TILE_BED    ? (m->caps.flags & PS_CAP_HEATER_BED) != 0u
                                        : true;

    switch (id) {
    case PS_TILE_LIGHT: {
        int pct = lv_subject_get_int(ps_subj_light_pct);
        snprintf(buf, sizeof(buf), "%d%%", pct);
        lv_label_set_text(t.value, m->light_on && pct == 0 ? "--" : buf);
        lv_label_set_text(t.sub, m->light_on ? PS_UI_TR(on) : PS_UI_TR(off));
        break;
    }
    case PS_TILE_FANS:
        if (!ready) {
            lv_label_set_text(t.value, "--");
            lv_label_set_text(t.sub, PS_UI_TR(unavailable));
            break;
        }
        snprintf(buf, sizeof(buf), "P:%d%%", (int)m->fans[0]);
        lv_label_set_text(t.value, buf);
        if (m->fan_count > 1) {
            snprintf(buf, sizeof(buf), "Aux:%d%%", (int)m->fans[1]);
            lv_label_set_text(t.sub, buf);
        } else
            lv_label_set_text(t.sub, m->fans[0] ? PS_UI_TR(running) : PS_UI_TR(home_all_off));
        break;
    case PS_TILE_ALERTS:
        lv_subject_add_observer_obj(ps_subj_alert_count, alert_count_changed, t.value, NULL);
        observe_status(t.sub, ps_subj_alert_count, id);
        observe_status(t.sub, ps_subj_alert_text, id);
        ps_ui_fit(t.value);
        ps_ui_text_center(t.value);
        break;
    case PS_TILE_CHAMBER:
        if (motors_tile(m, id)) {
            lv_label_set_text(t.value, "--");
            lv_label_set_text(t.sub, PS_UI_TR(unavailable));
            break;
        }
        heat = PS_HEATER_CHAMBER;
        /* fall through */
    default:
        lv_label_set_text(t.sub, thermal_status(m, heater_state(m, heat)));
        break;
    case PS_TILE_COOLDOWN:
        lv_subject_add_observer_obj(ps_subj_hotend_tgt, cooldown_changed, t.value, t.sub);
        lv_subject_add_observer_obj(ps_subj_bed_tgt, cooldown_changed, t.value, t.sub);
        lv_subject_add_observer_obj(ps_subj_chamber_tgt, cooldown_changed, t.value, t.sub);
        break;
    }

    if (!ready) {
        ps_ui_m3_style_apply_fg(t.value, PS_UI_M3_ROLE_OUTLINE);
        ps_ui_m3_style_apply_fg(t.caption, PS_UI_M3_ROLE_OUTLINE);
        ps_ui_m3_style_apply_fg(t.sub, PS_UI_M3_ROLE_OUTLINE);
    }
    if (ready) {
        switch (id) {
        case PS_TILE_LIGHT:
            lv_subject_add_observer_obj(ps_subj_light_pct, light_value_changed, t.value, NULL);
            lv_subject_add_observer_obj(ps_subj_light, light_value_changed, t.value, NULL);
            observe_status(t.sub, ps_subj_light, id);
            break;
        case PS_TILE_FANS:
            lv_label_bind_text(t.value, ps_subj_fan_part, "P:%d%%");
            if (m->fan_count > 1)
                lv_label_bind_text(t.sub, ps_subj_fan_aux, "Aux:%d%%");
            else
                observe_status(t.sub, ps_subj_fan_part, id);
            break;
        case PS_TILE_TOOLHEAD:
            ps_ui_bind_temp_label(t.value, ps_subj_hotend);
            observe_status(t.sub, ps_subj_hotend, id);
            observe_status(t.sub, ps_subj_hotend_tgt, id);
            observe_status(t.sub, ps_subj_link, id);
            break;
        case PS_TILE_BED:
            ps_ui_bind_temp_label(t.value, ps_subj_bed);
            observe_status(t.sub, ps_subj_bed, id);
            observe_status(t.sub, ps_subj_bed_tgt, id);
            observe_status(t.sub, ps_subj_link, id);
            break;
        case PS_TILE_CHAMBER:
            if (!motors_tile(m, id)) {
                ps_ui_bind_temp_label(t.value, ps_subj_chamber);
                observe_status(t.sub, ps_subj_chamber, id);
                observe_status(t.sub, ps_subj_chamber_tgt, id);
                observe_status(t.sub, ps_subj_link, id);
            }
            break;
        default:
            break;
        }
    }
}

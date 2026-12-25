/*
 * Purpose: Builds the Console "Tune" pane with live speed, flow, Z-offset, PA, limits
 * cards. Ownership: Widgets are created under the Console pane parent owned by ps_console.c.
 * Threading: Single UI thread; intents are queued, never sent from here.
 * Lifetime: Widgets are LVGL-owned; the pane is destroyed with the Console screen.
 * Related: ui/screens/ps_console.c, core/ps_intent.h, ui/ps_ui_util.h
 */
#include "ui/widgets/ps_ui_widgets.h"
#include <math.h>
#include <stdint.h>

#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

typedef enum tune_control {
    TUNE_SPEED,
    TUNE_FLOW,
    TUNE_ZOFFSET,
    TUNE_PA,
    TUNE_ACCEL,
    TUNE_VELOCITY
} tune_control;

static uint8_t clamp_percent(int32_t value) {
    return (uint8_t)LV_CLAMP(1, value, (int32_t)PS_INTENT_MAX_PERCENT);
}

static int32_t zoffset_limit_centi(void) {
    return (int32_t)roundf(PS_INTENT_MAX_ZOFFSET_MM * 100.0f);
}

static int32_t clamped_zoffset_centi(float offset_mm) {
    int32_t limit = zoffset_limit_centi();
    int32_t value = (int32_t)roundf(offset_mm * 100.0f);
    return LV_CLAMP(-limit, value, limit);
}

static int32_t s_zoffset_synced_centi;
static bool s_zoffset_synced_valid;

static bool limit_read(const ps_ui_model *model, tune_control control, float *value) {
    const ps_snapshot *snap = &model->snap;
    switch (control) {
    case TUNE_PA:
        *value = snap->pressure_advance;
        return (model->caps.flags & PS_CAP_EXTRUDER) && snap->pressure_advance_valid;
    case TUNE_ACCEL:
        *value = snap->max_accel;
        return (model->caps.flags & PS_CAP_TOOLHEAD) && snap->max_accel_valid;
    case TUNE_VELOCITY:
        *value = snap->max_velocity;
        return (model->caps.flags & PS_CAP_TOOLHEAD) && snap->max_velocity_valid;
    default:
        return false;
    }
}

static bool tune_available(const ps_ui_model *model, tune_control control, bool slider) {
    if (!model || !model->control_enabled || !ps_ui_intent_control() ||
        model->link_state != PS_LINK_LIVE || model->link_stale)
        return false;
    if (control >= TUNE_PA) {
        float value;
        return limit_read(model, control, &value) && isfinite(value);
    }
    return (model->caps.flags & PS_CAP_GCODE_MOVE) &&
           ((slider && control == TUNE_ZOFFSET) || ps_print_state_is_active(model->snap.state));
}

static void tune_limit_step(tune_control control, bool up, const ps_ui_model *model) {
    static const float steps[] = {0.01f, 100.0f, 10.0f};
    ps_tune_limit kind = (ps_tune_limit)(control - TUNE_PA);
    float value, lo, hi;
    if (!limit_read(model, control, &value) || !ps_intent_tune_limit_bounds(kind, &lo, &hi))
        return;
    float next = LV_CLAMP(lo, value + (up ? steps[kind] : -steps[kind]), hi);
    if (up ? next > value : next < value)
        (void)ps_ui_intent_submit(ps_intent_tune_limit(kind, next));
}

static void refresh_tune_gate(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    intptr_t code = (intptr_t)lv_observer_get_user_data(observer);
    lv_obj_set_state(lv_observer_get_target_obj(observer), LV_STATE_DISABLED,
                     !tune_available(ps_ui_model_get(), (tune_control)(code >> 1), code & 1));
}

static void bind_tune_gate(lv_obj_t *obj, tune_control control, bool slider, lv_subject_t *value) {
    void *data = (void *)(intptr_t)((control << 1) | slider);
    lv_subject_add_observer_obj(ps_subj_state, refresh_tune_gate, obj, data);
    lv_subject_add_observer_obj(ps_subj_link, refresh_tune_gate, obj, data);
    if (value)
        lv_subject_add_observer_obj(value, refresh_tune_gate, obj, data);
}

static void tune_step(lv_event_t *e) {
    intptr_t code = (intptr_t)lv_event_get_user_data(e);
    tune_control control = (tune_control)(code >> 1);
    bool up = (code & 1) != 0;
    const ps_ui_model *model = ps_ui_model_get();
    if (!tune_available(model, control, false))
        return;
    switch (control) {
    case TUNE_SPEED:
        (void)ps_ui_intent_submit(
            ps_intent_tune_speed(clamp_percent(lv_subject_get_int(ps_subj_speed) + (up ? 5 : -5))));
        break;
    case TUNE_FLOW:
        (void)ps_ui_intent_submit(
            ps_intent_tune_flow(clamp_percent(lv_subject_get_int(ps_subj_flow) + (up ? 5 : -5))));
        break;
    case TUNE_ZOFFSET: {
        float current = model->z_offset;
        float next = current + (up ? 0.02f : -0.02f);
        next = LV_CLAMP(-PS_INTENT_MAX_ZOFFSET_MM, next, PS_INTENT_MAX_ZOFFSET_MM);
        float delta = next - current;
        if (fabsf(delta) > 0.0001f) {
            if (fabsf(delta) > PS_INTENT_MAX_ZOFFSET_MM)
                (void)ps_ui_intent_submit(ps_intent_zoffset_abs(next));
            else
                (void)ps_ui_intent_submit(ps_intent_zoffset(delta));
        }
        break;
    }
    default:
        tune_limit_step(control, up, model);
        break;
    }
}

static void step_button(lv_obj_t *row, tune_control control, bool up, lv_subject_t *subject) {
    lv_obj_t *btn = ps_ui_m3_button_create(row, up ? "+" : "-", PS_UI_M3_BUTTON_OUTLINED);
    ps_ui_compact_button(btn, ps_ui_m3_scale_px(32));
    ps_ui_text_font(lv_obj_get_child(btn, 0), &lv_font_montserrat_12);
    lv_obj_set_ext_click_area(btn, ps_ui_m3_space(2));
    bind_tune_gate(btn, control, false, control >= TUNE_PA ? subject : NULL);
    lv_obj_add_event_cb(btn, tune_step, LV_EVENT_CLICKED, (void *)(intptr_t)((control << 1) | up));
}

static ps_card_parts card_base(lv_obj_t *parent, int32_t width, int32_t min_height) {
    ps_card_parts card = ps_ui_card(parent, NULL, PS_UI_M3_CARD_STANDARD);
    lv_obj_set_size(card.card, LV_PCT(width), LV_SIZE_CONTENT);
    ps_ui_min_height(card.card, min_height > 0 ? min_height : 62);
    ps_ui_card_inset(&card, PS_UI_CARD_COMPACT);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    return card;
}

static void tune_slider_ready(lv_event_t *event) {
    tune_control control = (tune_control)(intptr_t)lv_event_get_user_data(event);
    const ps_ui_model *model = ps_ui_model_get();
    if (!tune_available(model, control, true))
        return;
    lv_obj_t *slider = lv_event_get_current_target(event);
    int32_t value = ps_ui_m3_slider_get_value(slider);
    switch (control) {
    case TUNE_SPEED:
        if (value != lv_subject_get_int(ps_subj_speed))
            (void)ps_ui_intent_submit(ps_intent_tune_speed(clamp_percent(value)));
        break;
    case TUNE_FLOW:
        if (value != lv_subject_get_int(ps_subj_flow))
            (void)ps_ui_intent_submit(ps_intent_tune_flow(clamp_percent(value)));
        break;
    case TUNE_ZOFFSET: {
        int32_t limit = zoffset_limit_centi();
        int32_t current = clamped_zoffset_centi(model->z_offset);
        value = LV_CLAMP(-limit, value, limit);
        if (s_zoffset_synced_valid && value == s_zoffset_synced_centi &&
            current != s_zoffset_synced_centi) {
            ps_ui_m3_slider_set_value(slider, current);
            s_zoffset_synced_centi = current;
            break;
        }
        if (value != current) {
            s_zoffset_synced_centi = value;
            s_zoffset_synced_valid = true;
            (void)ps_ui_intent_submit(ps_intent_zoffset_abs((float)value / 100.0f));
        }
        break;
    }
    default:
        break;
    }
}

static void sync_tune_slider(lv_observer_t *observer, lv_subject_t *subject) {
    lv_obj_t *slider = lv_observer_get_target_obj(observer);
    if (ps_ui_m3_slider_is_animating(slider) || lv_obj_has_state(slider, LV_STATE_PRESSED))
        return;
    bool zoffset = subject == ps_subj_zoffset;
    int32_t value =
        zoffset ? clamped_zoffset_centi(ps_ui_model_get()->z_offset) : lv_subject_get_int(subject);
    if (zoffset) {
        s_zoffset_synced_centi = value;
        s_zoffset_synced_valid = true;
    }
    ps_ui_m3_slider_set_value(slider, value);
}

static void add_tune_slider(lv_obj_t *card, tune_control control, lv_subject_t *subject) {
    int32_t limit = zoffset_limit_centi();
    bool zoffset = control == TUNE_ZOFFSET;
    int32_t initial =
        zoffset ? clamped_zoffset_centi(ps_ui_model_get()->z_offset) : lv_subject_get_int(subject);
    if (zoffset) {
        s_zoffset_synced_centi = initial;
        s_zoffset_synced_valid = true;
    }
    lv_obj_t *slider = ps_ui_m3_slider_safe_create(
        card, zoffset ? -limit : 1, zoffset ? limit : (int32_t)PS_INTENT_MAX_PERCENT, initial);
    lv_subject_add_observer_obj(subject, sync_tune_slider, slider, NULL);
    bind_tune_gate(slider, control, true, NULL);
    lv_obj_add_event_cb(slider, tune_slider_ready, LV_EVENT_READY, (void *)(intptr_t)control);
}

static lv_obj_t *step_card(lv_obj_t *parent, const char *title, lv_subject_t *subject,
                           const char *fmt, tune_control control, int32_t width,
                           int32_t min_height) {
    ps_card_parts card = card_base(parent, width, min_height);
    lv_obj_t *head =
        ps_ui_label(card.body, title, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_fit(head);
    lv_obj_t *row = ps_ui_row(card.body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, LV_SIZE_CONTENT);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    step_button(row, control, false, subject);
    lv_obj_t *value = ps_ui_label(row, "", PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    lv_label_bind_text(value, subject, fmt);
    ps_ui_text_center(value);
    lv_obj_set_width(value, 58);
    step_button(row, control, true, subject);
    if (control <= TUNE_ZOFFSET)
        add_tune_slider(card.body, control, subject);
    return card.card;
}

static lv_obj_t *tune_row(lv_obj_t *pane) {
    lv_obj_t *row = ps_ui_row(pane);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, LV_SIZE_CONTENT);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    return row;
}

lv_obj_t *ps_console_tune_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *pane = lv_obj_create(parent);
    bool compact = ps_breakpoint_compact(ctx->bp);
    lv_obj_set_size(pane, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(pane, true);
    lv_obj_set_scroll_dir(pane, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(pane, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(pane, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(pane, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    ps_ui_transparent(pane);
    ps_ui_pad(pane, 0, ps_ui_m3_space(1), ps_ui_m3_space(1));

    if (compact) {
        (void)step_card(pane, "Speed factor", ps_subj_speed, "%d%%", TUNE_SPEED, 100, 0);
        (void)step_card(pane, "Flow rate", ps_subj_flow, "%d%%", TUNE_FLOW, 100, 0);
        (void)step_card(pane, "Pressure advance", ps_subj_pa, "%s", TUNE_PA, 100, 0);
        (void)step_card(pane, "Z-offset (mm)", ps_subj_zoffset, "%s", TUNE_ZOFFSET, 100, 0);
        (void)step_card(pane, PS_UI_TR(tune_accel_units), ps_subj_accel, "%s", TUNE_ACCEL, 100, 0);
        (void)step_card(pane, PS_UI_TR(tune_velocity_units), ps_subj_velocity, "%s", TUNE_VELOCITY,
                        100, 0);
        return pane;
    }
    int32_t card_min = ps_ui_m3_scale_px(160);
    lv_obj_t *row = tune_row(pane);
    (void)step_card(row, "Speed factor", ps_subj_speed, "%d%%", TUNE_SPEED, 49, card_min);
    (void)step_card(row, "Flow rate", ps_subj_flow, "%d%%", TUNE_FLOW, 49, card_min);
    row = tune_row(pane);
    (void)step_card(row, "Pressure advance", ps_subj_pa, "%s", TUNE_PA, 49, card_min);
    (void)step_card(row, "Z-offset (mm)", ps_subj_zoffset, "%s", TUNE_ZOFFSET, 49, card_min);
    row = tune_row(pane);
    (void)step_card(row, PS_UI_TR(tune_accel_units), ps_subj_accel, "%s", TUNE_ACCEL, 49, card_min);
    (void)step_card(row, PS_UI_TR(tune_velocity_units), ps_subj_velocity, "%s", TUNE_VELOCITY, 49,
                    card_min);
    return pane;
}

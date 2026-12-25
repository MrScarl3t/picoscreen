/*
 * Purpose: Heater target/mode cards with PID/MPC selection for Calibrate.
 * Ownership: Creates children under caller parent; tracks per-heater UI state.
 * Threading: Single UI thread only; intents are submitted from LVGL callbacks.
 * Lifetime: Widgets are LVGL-owned; static refs reset on begin/end pane lifecycle.
 * Related: ui/screens/ps_console_calibrate_int.h, ui/ps_ui_intent.h
 */
#include "ui/screens/ps_console_calibrate_int.h"

#include <stdio.h>

#include "core/ps_intent_limits.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

#define HEATER_COUNT 3
#define TARGET_MIN_TOOLHEAD ((int32_t)PS_INTENT_MIN_EXTRUDE_C)
#define TARGET_MAX_TOOLHEAD ((int32_t)PS_INTENT_MAX_TOOLHEAD_C)
#define TARGET_MAX_BED ((int32_t)PS_INTENT_MAX_BED_C)
#define TARGET_MAX_CHAMBER ((int32_t)PS_INTENT_MAX_CHAMBER_C)

static const char *const HEATER_LABELS[HEATER_COUNT] = {"Toolhead", "Heated Bed", "Chamber"};
static const int32_t HEATER_DEFAULTS[HEATER_COUNT] = {215, 60, 45};
static int32_t s_target[HEATER_COUNT];
static bool s_mpc[HEATER_COUNT];
static lv_obj_t *s_value_label[HEATER_COUNT];
static lv_obj_t *s_algo_label[HEATER_COUNT];
static lv_obj_t *s_tune_button[HEATER_COUNT];
static lv_obj_t *s_mode_pid[HEATER_COUNT];
static lv_obj_t *s_mode_mpc[HEATER_COUNT];

static bool is_kalico(const ps_ui_model *model) {
    return model != NULL && model->firmware == PS_FIRMWARE_KALICO;
}

static bool mpc_capable(const ps_ui_model *model) {
    return is_kalico(model) && (model->caps.flags & PS_CAP_MPC) != 0;
}

static bool text_eq_ci(const char *left, const char *right) {
    if (!left || !right)
        return false;
    while (*left && *right) {
        char a = *left++;
        char b = *right++;
        if (a >= 'A' && a <= 'Z')
            a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z')
            b = (char)(b - 'A' + 'a');
        if (a != b)
            return false;
    }
    return *left == '\0' && *right == '\0';
}

static bool saved_mpc(const ps_ui_model *model, ps_heater_target target) {
    if (!model || !mpc_capable(model))
        return false;
    if (target == PS_HEATER_TOOLHEAD)
        return model->cal.extruder_present && text_eq_ci(model->cal.extruder_control, "mpc");
    if (target == PS_HEATER_BED)
        return model->cal.bed_present && text_eq_ci(model->cal.bed_control, "mpc");
    return false;
}

static bool heater_use_mpc_at(const ps_ui_model *model, int index) {
    if (index < 0 || index >= HEATER_COUNT)
        return false;
    return mpc_capable(model) && s_mpc[index];
}

static void saved_caption(const ps_ui_model *model, ps_heater_target target, char *out,
                          size_t cap) {
    const ps_calibration *cal = model ? &model->cal : NULL;
    if (!cal || !out || cap == 0)
        return;
    if (target == PS_HEATER_TOOLHEAD && cal->extruder_present && cal->extruder_control[0] != '\0') {
        (void)snprintf(out, cap, "printer.cfg control: %.15s", cal->extruder_control);
    } else if (target == PS_HEATER_BED && cal->bed_present && cal->bed_control[0] != '\0') {
        if (cal->bed_pid_valid) {
            (void)snprintf(out, cap, "printer.cfg: %.15s  Kp %.3f Ki %.3f Kd %.3f",
                           cal->bed_control, (double)cal->pid_kp, (double)cal->pid_ki,
                           (double)cal->pid_kd);
        } else {
            (void)snprintf(out, cap, "printer.cfg control: %.15s", cal->bed_control);
        }
    }
}

static int32_t clamp_target(ps_heater_target target, int32_t value) {
    const ps_ui_model *model = ps_ui_model_get();
    const ps_calibration *cal = model != NULL ? &model->cal : NULL;
    int32_t lo = target == PS_HEATER_TOOLHEAD ? TARGET_MIN_TOOLHEAD : 1;
    int32_t hi = TARGET_MAX_CHAMBER;
    if (target == PS_HEATER_TOOLHEAD)
        hi = cal != NULL && cal->extruder_max_temp_valid
                 ? LV_MIN(TARGET_MAX_TOOLHEAD, (int)cal->extruder_max_temp)
                 : TARGET_MAX_TOOLHEAD;
    if (target == PS_HEATER_BED)
        hi = cal != NULL && cal->bed_max_temp_valid ? LV_MIN(TARGET_MAX_BED, (int)cal->bed_max_temp)
                                                    : TARGET_MAX_BED;
    if (target == PS_HEATER_CHAMBER)
        hi = TARGET_MAX_CHAMBER;
    return LV_MIN(hi, LV_MAX(lo, value));
}

static int32_t default_target(const ps_ui_model *model, ps_heater_target target) {
    float current = 0.0f;
    if (model != NULL) {
        current = target == PS_HEATER_BED       ? model->snap.bed.target_c
                  : target == PS_HEATER_CHAMBER ? model->snap.chamber.target_c
                                                : model->snap.hotend.target_c;
    }
    int32_t value = current > 0.0f ? (int32_t)(current + 0.5f) : HEATER_DEFAULTS[(int)target];
    return clamp_target(target, value);
}

bool ps_calibrate_heater_available(const ps_ui_model *model, ps_heater_target target) {
    if (model == NULL)
        return false;
    if (target == PS_HEATER_TOOLHEAD)
        return (model->caps.flags & PS_CAP_EXTRUDER) != 0;
    if (target == PS_HEATER_BED)
        return (model->caps.flags & PS_CAP_HEATER_BED) != 0;
    if (target == PS_HEATER_CHAMBER)
        return (model->caps.flags & PS_CAP_CHAMBER) != 0;
    return false;
}

bool ps_calibrate_heater_use_mpc(const ps_ui_model *model, ps_heater_target target) {
    if ((int)target < 0 || (int)target >= HEATER_COUNT)
        return false;
    return heater_use_mpc_at(model, (int)target);
}

int32_t ps_calibrate_heater_target_value(ps_heater_target target) {
    if ((int)target < 0 || (int)target >= HEATER_COUNT)
        return 0;
    return s_target[(int)target];
}

void ps_calibrate_heaters_begin(const ps_ui_model *model) {
    for (int i = 0; i < HEATER_COUNT; i++) {
        s_target[i] = default_target(model, (ps_heater_target)i);
        s_mpc[i] = mpc_capable(model) && saved_mpc(model, (ps_heater_target)i);
    }
}

void ps_calibrate_heaters_end(void) {
    for (int i = 0; i < HEATER_COUNT; i++) {
        s_value_label[i] = NULL;
        s_algo_label[i] = NULL;
        s_tune_button[i] = NULL;
        s_mode_pid[i] = NULL;
        s_mode_mpc[i] = NULL;
    }
}

static void update_target_text(int index) {
    if (!s_value_label[index])
        return;
    char buf[16];
    snprintf(buf, sizeof(buf), "%d°C", (int)s_target[index]);
    lv_label_set_text(s_value_label[index], buf);
}

static void update_mode_widgets(int index) {
    bool use_mpc = heater_use_mpc_at(ps_ui_model_get(), index);
    if (s_mode_pid[index])
        ps_ui_m3_button_set_checked(s_mode_pid[index], !use_mpc);
    if (s_mode_mpc[index])
        ps_ui_m3_button_set_checked(s_mode_mpc[index], use_mpc);
    if (s_algo_label[index])
        lv_label_set_text(s_algo_label[index],
                          (use_mpc ? PS_UI_TR(algorithm_mpc) : PS_UI_TR(algorithm_pid)));
    if (s_tune_button[index])
        ps_ui_m3_button_set_label(s_tune_button[index],
                                  (use_mpc ? PS_UI_TR(tune_mpc) : PS_UI_TR(tune_pid)));
}

static void step_pressed(lv_event_t *e) {
    int32_t code = (int32_t)(intptr_t)lv_event_get_user_data(e);
    int index = code >> 1;
    bool plus = (code & 1) != 0;
    if (index < 0 || index >= HEATER_COUNT)
        return;
    int32_t delta = plus ? 5 : -5;
    s_target[index] = clamp_target((ps_heater_target)index, s_target[index] + delta);
    update_target_text(index);
}

static void mode_pressed(lv_event_t *e) {
    int32_t code = (int32_t)(intptr_t)lv_event_get_user_data(e);
    int index = code >> 1;
    bool want_mpc = (code & 1) != 0;
    if (index < 0 || index >= HEATER_COUNT)
        return;
    if (want_mpc && !mpc_capable(ps_ui_model_get()))
        return;
    s_mpc[index] = want_mpc;
    update_mode_widgets(index);
}

static void tune_pressed(lv_event_t *e) {
    if (!ps_calibrate_available())
        return;
    ps_heater_target target = (ps_heater_target)(intptr_t)lv_event_get_user_data(e);
    const ps_ui_model *model = ps_ui_model_get();
    int index = (int)target;
    if (index < 0 || index >= HEATER_COUNT || !ps_calibrate_heater_available(model, target))
        return;
    s_target[index] = clamp_target(target, s_target[index]);
    update_target_text(index);
    float target_c = (float)s_target[index];
    ps_command_intent intent = ps_calibrate_heater_use_mpc(model, target)
                                   ? ps_intent_mpc_calibrate(target, target_c)
                                   : ps_intent_pid_calibrate(target, target_c);
    (void)ps_ui_intent_submit(intent);
}

static lv_obj_t *small_button(lv_obj_t *parent, const char *label,
                              ps_ui_m3_button_variant_t variant, lv_event_cb_t cb, void *data,
                              bool square) {
    lv_obj_t *button = ps_ui_m3_button_create(parent, label, variant);
    if (square) {
        ps_ui_compact_button(button, 32);
        lv_obj_set_ext_click_area(button, 8);
    } else {
        ps_ui_dense(button);
        lv_obj_set_height(button, 34);
        ps_ui_text_font(lv_obj_get_child(button, 0), &lv_font_montserrat_10);
        lv_obj_set_ext_click_area(button, 7);
    }
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, data);
    return button;
}

lv_obj_t *ps_calibrate_heater_card(lv_obj_t *parent, ps_heater_target target,
                                   const ps_ui_model *model) {
    int index = (int)target;
    ps_card_parts card = ps_ui_card(parent, NULL, PS_UI_M3_CARD_STANDARD);
    lv_obj_set_width(card.card, LV_PCT(100));
    lv_obj_set_height(card.card, LV_SIZE_CONTENT);
    ps_ui_card_inset(&card, PS_UI_CARD_COMPACT);
    lv_obj_set_flex_flow(card.body, LV_FLEX_FLOW_COLUMN);
    ps_ui_pad(card.body, 0, ps_ui_m3_space(2), 0);

    lv_obj_t *top = ps_ui_row(card.body);
    lv_obj_set_width(top, LV_PCT(100));
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(top, 0, 0, ps_ui_m3_space(1));
    lv_obj_t *info = ps_ui_col(top);
    lv_obj_set_width(info, 0);
    lv_obj_set_flex_grow(info, 1);
    ps_ui_pad(info, 0, 0, 0);
    lv_obj_t *title =
        ps_ui_label(info, HEATER_LABELS[index], PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(title, &lv_font_montserrat_12);
    s_algo_label[index] = ps_ui_label(
        info, (heater_use_mpc_at(model, index) ? PS_UI_TR(algorithm_mpc) : PS_UI_TR(algorithm_pid)),
        PS_UI_M3_TEXT_MICRO, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(s_algo_label[index], &lv_font_montserrat_10);
    {
        char saved[96];
        saved[0] = '\0';
        saved_caption(model, target, saved, sizeof(saved));
        if (saved[0] != '\0') {
            lv_obj_t *saved_label =
                ps_ui_label(info, saved, PS_UI_M3_TEXT_MICRO, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
            ps_ui_text_font(saved_label, &lv_font_montserrat_10);
            lv_label_set_long_mode(saved_label, LV_LABEL_LONG_WRAP);
            lv_obj_set_width(saved_label, LV_PCT(100));
        }
    }

    if (mpc_capable(model) && target != PS_HEATER_CHAMBER) {
        lv_obj_t *modes = ps_ui_row(top);
        ps_ui_pad(modes, 0, 0, ps_ui_m3_space(1));
        s_mode_pid[index] = small_button(modes, "PID", PS_UI_M3_BUTTON_OUTLINED, mode_pressed,
                                         (void *)(intptr_t)((index << 1) | 0), false);
        s_mode_mpc[index] = small_button(modes, "MPC", PS_UI_M3_BUTTON_OUTLINED, mode_pressed,
                                         (void *)(intptr_t)((index << 1) | 1), false);
        update_mode_widgets(index);
    }

    lv_obj_t *controls = ps_ui_row(card.body);
    lv_obj_set_width(controls, LV_PCT(100));
    lv_obj_set_flex_align(controls, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(controls, 0, 0, ps_ui_m3_space(1));
    lv_obj_t *stepper = ps_ui_row(controls);
    ps_ui_pad(stepper, 0, 0, ps_ui_m3_space(1));
    small_button(stepper, "-", PS_UI_M3_BUTTON_OUTLINED, step_pressed,
                 (void *)(intptr_t)((index << 1) | 0), true);
    char value_text[16];
    snprintf(value_text, sizeof(value_text), "%d°C", (int)s_target[index]);
    s_value_label[index] =
        ps_ui_label(stepper, value_text, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(s_value_label[index], &lv_font_montserrat_12);
    ps_ui_text_center(s_value_label[index]);
    lv_obj_set_width(s_value_label[index], 56);
    small_button(stepper, "+", PS_UI_M3_BUTTON_OUTLINED, step_pressed,
                 (void *)(intptr_t)((index << 1) | 1), true);

    s_tune_button[index] = small_button(
        controls, (heater_use_mpc_at(model, index) ? PS_UI_TR(tune_mpc) : PS_UI_TR(tune_pid)),
        PS_UI_M3_BUTTON_TONAL, tune_pressed, (void *)(intptr_t)target, false);
    ps_calibrate_gate(s_tune_button[index]);
    return card.card;
}

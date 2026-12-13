/*
 * Purpose: Action modals (motion, preheat, light, fans, alerts) for the Home grid.
 * Ownership: Each function creates one modal subtree under the given layer parent.
 * Threading: Single UI thread; callbacks submit intents through ps_ui_intent_submit.
 * Lifetime: Modal objects self-delete on close; per-dialog state freed on delete.
 * Related: ui/screens/ps_modals.c, ui/screens/ps_modals.h
 */
#include "ui/screens/ps_modals.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_subjects.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

static void close_modal(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

void ps_toast(lv_obj_t *parent, const char *text) {
    m3e_toast_create(parent, text, 2200);
}

static int32_t action_height(void) {
    return m3e_tokens_compact() ? 30 : 36;
}

static lv_obj_t *action_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb, uintptr_t code,
                               m3e_button_variant_t variant) {
    lv_obj_t *button = m3e_button_create(parent, text, variant);
    ps_ui_dense(button);
    lv_obj_set_height(button, action_height());
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_width(button, 0);
    ps_ui_button_fit(button);
    lv_obj_set_ext_click_area(button, 4);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, (void *)code);
    return button;
}

/* ------------------------------- motion ------------------------------- */

static int s_step = 10;
static lv_obj_t *s_step_buttons[3];

static void motion_jog(lv_event_t *e) {
    uintptr_t code = (uintptr_t)lv_event_get_user_data(e);
    int axis = (int)(code >> 8);
    float delta = (code & 1u) ? -(float)s_step : (float)s_step;
    uint32_t feedrate = axis == 2 ? 600u : 3000u;
    (void)ps_ui_intent_submit(ps_intent_jog((char)('X' + axis), delta, feedrate));
}

static void motion_home(lv_event_t *e) {
    (void)ps_ui_intent_submit(ps_intent_home((ps_home_axes)(uintptr_t)lv_event_get_user_data(e)));
}

static void motors_off_confirmed(void *user_data) {
    (void)user_data;
    (void)ps_ui_intent_submit(ps_intent_motors_off());
}

static void motion_motors_off(lv_event_t *e) {
    m3e_confirm_dialog(ps_ui_layer(), "Motors off", "Disable stepper motors?", "Motors off",
                       "Cancel", motors_off_confirmed, NULL);
    (void)e;
}

static void motion_step(lv_event_t *e) {
    int index = (int)(uintptr_t)lv_event_get_user_data(e);
    static const int STEPS[] = {1, 10, 50};
    s_step = STEPS[index];
    for (int i = 0; i < 3; i++)
        m3e_button_set_checked(s_step_buttons[i], i == index);
}

static int s_extrude_delta;

static void extrude_confirmed(void *user_data) {
    (void)user_data;
    (void)ps_ui_intent_submit(ps_intent_extrude(0, (float)s_extrude_delta, 5.0f));
}

static void motion_extrude(lv_event_t *e) {
    const ps_ui_model *model = ps_ui_model_get();
    s_extrude_delta = (int)(intptr_t)lv_event_get_user_data(e);
    if (model && model->snap.hotend.current_c < PS_INTENT_MIN_EXTRUDE_C) {
        m3e_confirm_dialog(ps_ui_layer(), "Cold extrude", "Nozzle is below 170 C. Extrude anyway?",
                           "Extrude", "Cancel", extrude_confirmed, NULL);
        return;
    }
    extrude_confirmed(NULL);
}

static void axis_row(lv_obj_t *body, int axis) {
    static const char AXES[] = "XYZ";
    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, m3e_space(1));
    char name[2] = {AXES[axis], '\0'};
    lv_obj_t *label = ps_ui_label(row, name, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(label, 16);
    action_button(row, "-", motion_jog, (uintptr_t)((axis << 8) | 1), M3E_BUTTON_TONAL);
    action_button(row, "+", motion_jog, (uintptr_t)(axis << 8), M3E_BUTTON_TONAL);
    action_button(row, LV_SYMBOL_HOME, motion_home, (uintptr_t)(PS_HOME_X + axis), M3E_BUTTON_TEXT);
}

void ps_modal_motion(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    (void)ctx;
    lv_obj_t *dialog = ps_modal_open(parent, "Move / Home");
    if (!dialog)
        return;
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, m3e_space(1), m3e_space(1));

    lv_obj_t *steps = ps_ui_row(body);
    lv_obj_set_width(steps, LV_PCT(100));
    ps_ui_pad(steps, 0, 0, m3e_space(1));
    static const char *const LABELS[] = {"1 mm", "10 mm", "50 mm"};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *btn =
            action_button(steps, LABELS[i], motion_step, (uintptr_t)i, M3E_BUTTON_OUTLINED);
        s_step_buttons[i] = btn;
        m3e_button_set_checked(btn, s_step == (i == 0 ? 1 : (i == 1 ? 10 : 50)));
    }

    lv_obj_t *home = ps_ui_row(body);
    lv_obj_set_width(home, LV_PCT(100));
    ps_ui_pad(home, 0, 0, m3e_space(1));
    static const char *const HOME_LABELS[] = {"Home X", "Home Y", "Home Z", "All"};
    for (int i = 0; i < 4; i++)
        action_button(home, HOME_LABELS[i], motion_home,
                      (uintptr_t)(i < 3 ? PS_HOME_X + i : PS_HOME_ALL), M3E_BUTTON_OUTLINED);

    for (int axis = 0; axis < 3; axis++)
        axis_row(body, axis);

    lv_obj_t *extrude = ps_ui_row(body);
    lv_obj_set_width(extrude, LV_PCT(100));
    ps_ui_pad(extrude, 0, 0, m3e_space(1));
    action_button(extrude, "Extrude 10", motion_extrude, 10, M3E_BUTTON_OUTLINED);
    action_button(extrude, "Retract 10", motion_extrude, (uintptr_t)-10, M3E_BUTTON_OUTLINED);

    lv_obj_t *motors = ps_modal_footer_button(dialog, "Motors off", M3E_BUTTON_DANGER);
    lv_obj_add_event_cb(motors, motion_motors_off, LV_EVENT_CLICKED, NULL);
    ps_modal_finish(dialog);
}

/* ------------------------------- preheat ------------------------------ */

typedef struct {
    lv_obj_t *dialog;
    lv_obj_t *sliders[2];
    lv_obj_t *values[2];
    lv_obj_t *presets[4];
    uint8_t preset;
    bool custom;
} preheat_state;

static void preheat_paint(preheat_state *st) {
    static const int TEMPS[4][2] = {{205, 60}, {240, 80}, {260, 100}, {230, 50}};
    char text[16];
    for (int i = 0; i < 4; i++)
        m3e_button_set_checked(st->presets[i], !st->custom && i == st->preset);
    if (st->custom)
        return;
    for (int i = 0; i < 2; i++) {
        if (!st->sliders[i])
            continue;
        m3e_slider_set_value(st->sliders[i], TEMPS[st->preset][i]);
        snprintf(text, sizeof(text), "%d°C", TEMPS[st->preset][i]);
        lv_label_set_text(st->values[i], text);
    }
}

static void preheat_chip(lv_event_t *e) {
    preheat_state *st = lv_event_get_user_data(e);
    st->preset = (uint8_t)(uintptr_t)lv_obj_get_user_data(lv_event_get_target(e));
    st->custom = false;
    preheat_paint(st);
}

static void preheat_custom(lv_event_t *e) {
    preheat_state *st = lv_event_get_user_data(e);
    st->custom = true;
    for (int i = 0; i < 4; i++)
        m3e_button_set_checked(st->presets[i], false);
}

static void preheat_apply(lv_event_t *e) {
    preheat_state *st = lv_event_get_user_data(e);
    if (st->custom) {
        (void)ps_ui_intent_submit(
            ps_intent_heater(PS_HEATER_TOOLHEAD, (float)m3e_slider_get_value(st->sliders[0])));
        if (st->sliders[1])
            (void)ps_ui_intent_submit(
                ps_intent_heater(PS_HEATER_BED, (float)m3e_slider_get_value(st->sliders[1])));
    } else {
        (void)ps_ui_intent_submit(ps_intent_preheat(st->preset));
    }
    m3e_modal_close(st->dialog);
}

static void preheat_delete(lv_event_t *e) {
    lv_free(lv_event_get_user_data(e));
}

static void slider_label_cb(lv_event_t *e) {
    lv_obj_t *label = lv_event_get_user_data(e);
    char text[10];
    snprintf(text, sizeof(text), "%d%%", m3e_slider_get_value(lv_event_get_target(e)));
    lv_label_set_text(label, text);
}

static void preheat_slider_cb(lv_event_t *e) {
    preheat_state *st = lv_event_get_user_data(e);
    preheat_custom(e);
    for (int i = 0; i < 2; i++) {
        if (!st->values[i])
            continue;
        char text[10];
        snprintf(text, sizeof(text), "%d°C", m3e_slider_get_value(st->sliders[i]));
        lv_label_set_text(st->values[i], text);
    }
}

static lv_obj_t *slider_block(lv_obj_t *body, const char *name, int32_t min, int32_t max,
                              int32_t value, const char *suffix, lv_obj_t **out_label) {
    lv_obj_t *head = ps_ui_row(body);
    lv_obj_set_width(head, LV_PCT(100));
    lv_obj_t *label = ps_ui_label(head, name, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_obj_set_flex_grow(label, 1);
    char text[12];
    snprintf(text, sizeof(text), "%d%s", (int)value, suffix);
    lv_obj_t *val = m3e_label_create(head, text, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    if (out_label)
        *out_label = val;
    lv_obj_t *slider = m3e_slider_create(body, min, max, value);
    lv_obj_set_width(slider, LV_PCT(100));
    return slider;
}

void ps_modal_preheat(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ctx ? ctx->model : NULL;
    lv_obj_t *dialog = ps_modal_open(parent, "Preheat");
    if (!dialog)
        return;
    preheat_state *st = lv_malloc(sizeof(*st));
    if (!st) {
        m3e_modal_close(dialog);
        return;
    }
    memset(st, 0, sizeof(*st));
    st->dialog = dialog;
    lv_obj_add_event_cb(dialog, preheat_delete, LV_EVENT_DELETE, st);
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, m3e_space(1), m3e_space(1));

    lv_obj_t *presets = ps_ui_col(body);
    lv_obj_set_width(presets, LV_PCT(100));
    lv_obj_set_flex_flow(presets, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(presets, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(presets, 0, m3e_space(1), 0);
    for (int i = 0; i < 4; i++) {
        const ps_material_preset *p = ps_intent_preset((uint8_t)i);
        char label[32];
        snprintf(label, sizeof(label), "%s %d/%d", p->name, (int)p->toolhead_c, (int)p->bed_c);
        lv_obj_t *btn = m3e_button_create(presets, label, M3E_BUTTON_OUTLINED);
        lv_obj_set_width(btn, LV_PCT(49));
        ps_ui_dense(btn);
        lv_obj_set_height(btn, action_height());
        ps_ui_button_fit(btn);
        lv_obj_set_user_data(btn, (void *)(uintptr_t)i);
        lv_obj_add_event_cb(btn, preheat_chip, LV_EVENT_CLICKED, st);
        st->presets[i] = btn;
    }
    lv_obj_t *caption = ps_ui_caption(body, "CUSTOM", M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(caption, LV_PCT(100));
    st->sliders[0] =
        slider_block(body, "Toolhead", 0, PS_INTENT_MAX_TOOLHEAD_C,
                     model ? (int)model->snap.hotend.target_c : 0, "°C", &st->values[0]);
    lv_obj_add_event_cb(st->sliders[0], preheat_slider_cb, LV_EVENT_VALUE_CHANGED, st);
    if (!model || (model->caps.flags & PS_CAP_HEATER_BED)) {
        st->sliders[1] =
            slider_block(body, "Bed", 0, PS_INTENT_MAX_BED_C,
                         model ? (int)model->snap.bed.target_c : 0, "°C", &st->values[1]);
        lv_obj_add_event_cb(st->sliders[1], preheat_slider_cb, LV_EVENT_VALUE_CHANGED, st);
    }
    lv_obj_t *apply = ps_modal_footer_button(dialog, "Apply", M3E_BUTTON_FILLED);
    lv_obj_add_event_cb(apply, preheat_apply, LV_EVENT_CLICKED, st);
    preheat_paint(st);
    ps_modal_finish(dialog);
}

/* -------------------------------- light ------------------------------- */

typedef struct {
    lv_obj_t *dialog;
    lv_obj_t *slider;
    lv_obj_t *value_label;
} light_state;

static light_state s_light;

static void light_quick(lv_event_t *e) {
    lv_obj_t *btn = lv_event_get_target(e);
    int value = (int)(uintptr_t)lv_obj_get_user_data(btn);
    m3e_slider_set_value(s_light.slider, value);
    char text[10];
    snprintf(text, sizeof(text), "%d%%", value);
    lv_label_set_text(s_light.value_label, text);
}

static void light_apply(lv_event_t *e) {
    (void)e;
    (void)ps_ui_intent_submit(ps_intent_light(0, (uint8_t)m3e_slider_get_value(s_light.slider)));
    m3e_modal_close(s_light.dialog);
}

void ps_modal_light(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    (void)ctx;
    lv_obj_t *dialog = ps_modal_open(parent, "Light");
    if (!dialog)
        return;
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, m3e_space(2), m3e_space(1));
    int pct = lv_subject_get_int(ps_subj_light_pct);
    if (pct <= 0)
        pct = 50;
    s_light.dialog = dialog;
    s_light.slider = slider_block(body, "Brightness", 0, 100, pct, "%", &s_light.value_label);
    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    const char *labels[] = {"Off", "50%", "On"};
    const uintptr_t values[] = {0, 50, 100};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *btn = m3e_button_create(row, labels[i], M3E_BUTTON_TONAL);
        lv_obj_set_flex_grow(btn, 1);
        lv_obj_set_width(btn, 0);
        ps_ui_dense(btn);
        lv_obj_set_height(btn, action_height());
        lv_obj_set_user_data(btn, (void *)values[i]);
        lv_obj_add_event_cb(btn, light_quick, LV_EVENT_CLICKED, NULL);
    }
    lv_obj_t *apply = ps_modal_footer_button(dialog, "Apply", M3E_BUTTON_FILLED);
    lv_obj_add_event_cb(apply, light_apply, LV_EVENT_CLICKED, NULL);
    ps_modal_finish(dialog);
}

/* -------------------------------- fans -------------------------------- */

typedef struct {
    lv_obj_t *dialog;
    lv_obj_t *sliders[PS_UI_FANS_MAX];
    uint8_t count;
} fan_state;

static fan_state *s_fans;

static void fans_delete(lv_event_t *e) {
    lv_free(lv_event_get_user_data(e));
    s_fans = NULL;
}

static lv_obj_t *fan_block(lv_obj_t *body, const char *name, int32_t value) {
    lv_obj_t *head = ps_ui_row(body);
    lv_obj_set_width(head, LV_PCT(100));
    lv_obj_t *label = ps_ui_label(head, name, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_obj_set_flex_grow(label, 1);
    lv_obj_t *val = m3e_label_create(head, "", M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    char text[8];
    snprintf(text, sizeof(text), "%d%%", (int)value);
    lv_label_set_text(val, text);
    lv_obj_t *slider = m3e_slider_create(body, 0, 100, value);
    lv_obj_set_width(slider, LV_PCT(100));
    lv_obj_add_event_cb(slider, slider_label_cb, LV_EVENT_VALUE_CHANGED, val);
    return slider;
}

static void fans_apply(lv_event_t *e) {
    fan_state *st = lv_event_get_user_data(e);
    if (!st)
        return;
    for (uint8_t i = 0; i < st->count; i++)
        (void)ps_ui_intent_submit(ps_intent_fan(i, (uint8_t)m3e_slider_get_value(st->sliders[i])));
    m3e_modal_close(st->dialog);
}

void ps_modal_fans(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    if (s_fans)
        return;
    lv_obj_t *dialog = ps_modal_open(parent, "Fans");
    if (!dialog)
        return;
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, m3e_space(1), 0);
    fan_state *st = lv_malloc(sizeof(*st));
    if (!st) {
        m3e_modal_close(dialog);
        return;
    }
    memset(st, 0, sizeof(*st));
    st->dialog = dialog;
    st->count = ctx->model->fan_count > PS_UI_FANS_MAX ? PS_UI_FANS_MAX : ctx->model->fan_count;
    s_fans = st;
    lv_obj_set_user_data(dialog, st);
    lv_obj_add_event_cb(dialog, fans_delete, LV_EVENT_DELETE, st);
    if (st->count == 0) {
        lv_obj_t *empty =
            ps_ui_label(body, "No controllable fans", M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(empty, LV_PCT(100));
    } else {
        static const char *const NAMES[] = {"Part cooling", "Aux fan", "Chamber fan"};
        for (uint8_t i = 0; i < st->count; i++)
            st->sliders[i] = fan_block(body, NAMES[i], ctx->model->fans[i]);
    }
    if (st->count) {
        lv_obj_t *apply = ps_modal_footer_button(dialog, "Apply", M3E_BUTTON_FILLED);
        lv_obj_add_event_cb(apply, fans_apply, LV_EVENT_CLICKED, st);
    }
    ps_modal_finish(dialog);
}

void ps_modal_alerts(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *dialog = ps_modal_open(parent, "Alerts");
    if (!dialog)
        return;
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, m3e_space(1), m3e_space(1));
    if (ctx->model->alert_count == 0) {
        lv_obj_t *empty =
            ps_ui_label(body, "No active alerts", M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
        lv_obj_set_width(empty, LV_PCT(100));
    }
    for (uint8_t i = 0; i < ctx->model->alert_count && i < PS_UI_ALERTS_MAX; i++) {
        lv_obj_t *row = ps_ui_row(body);
        lv_obj_set_width(row, LV_PCT(100));
        ps_ui_dot(row, M3E_ROLE_ERROR, 8);
        lv_obj_t *label =
            ps_ui_label(row, ctx->model->alerts[i], M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
        lv_obj_set_flex_grow(label, 1);
        lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    }
    lv_obj_t *dismiss = ps_modal_footer_button(dialog, "Dismiss", M3E_BUTTON_TONAL);
    lv_obj_add_event_cb(dismiss, close_modal, LV_EVENT_CLICKED, dialog);
    ps_modal_finish(dialog);
}

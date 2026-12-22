/*
 * Purpose: Move / Home modal with jog steps, homing rows, and extrude actions.
 * Ownership: Creates one modal subtree under the given layer parent.
 * Threading: Single UI thread; callbacks submit intents through ps_ui_intent_submit.
 * Lifetime: Modal objects self-delete on close; state is file-static only.
 * Related: ui/screens/ps_modals_actions.c, ui/screens/ps_modals.h
 */
#include "ui/screens/ps_modals.h"

#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

static int s_step = 10;
static lv_obj_t *s_step_buttons[3];
static lv_obj_t *s_dialog;
static void motion_deleted(lv_event_t *e) {
    (void)e;
    s_dialog = NULL;
    memset(s_step_buttons, 0, sizeof(s_step_buttons));
}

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
    ps_command_intent intent = ps_intent_motors_off();
    intent.confirmed = true;
    (void)ps_ui_intent_submit(intent);
}

static void motion_motors_off(lv_event_t *e) {
    m3e_confirm_dialog(ps_ui_layer(), "Motors off", "Disable stepper motors?", "Motors off",
                       PS_UI_TR(cancel), motors_off_confirmed, NULL);
    (void)e;
}

static void motion_step(lv_event_t *e) {
    int index = (int)(uintptr_t)lv_event_get_user_data(e);
    static const int STEPS[] = {1, 10, 50};
    s_step = STEPS[index];
    for (int i = 0; i < 3; i++)
        m3e_button_set_checked(s_step_buttons[i], i == index);
}

static void extrude_confirmed(void *user_data) {
    int *delta = user_data;
    if (!delta)
        return;
    ps_command_intent intent = ps_intent_extrude(0, (float)*delta, 5.0f);
    intent.confirmed = true;
    (void)ps_ui_intent_submit(intent);
}

static void motion_extrude(lv_event_t *e) {
    const ps_ui_model *model = ps_ui_model_get();
    int delta = (int)(intptr_t)lv_event_get_user_data(e);
    if (model && model->snap.hotend.current_c < PS_INTENT_MIN_EXTRUDE_C) {
        int *owned_delta = lv_malloc(sizeof(*owned_delta));
        if (!owned_delta)
            return;
        *owned_delta = delta;
        (void)m3e_confirm_dialog_owned(ps_ui_layer(), "Cold extrude",
                                       "Nozzle is below 170 C. Extrude anyway?", "Extrude",
                                       PS_UI_TR(cancel), extrude_confirmed, owned_delta, lv_free);
        return;
    }
    (void)ps_ui_intent_submit(ps_intent_extrude(0, (float)delta, 5.0f));
}

static void axis_row(lv_obj_t *body, int axis) {
    static const char AXES[] = "XYZ";
    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    ps_ui_pad(row, 0, 0, m3e_space(1));
    char name[2] = {AXES[axis], '\0'};
    lv_obj_t *label = ps_ui_label(row, name, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(label, m3e_scale_px(16));
    lv_obj_t *minus = ps_modal_action_button(row, "-", motion_jog, (uintptr_t)((axis << 8) | 1),
                                             M3E_BUTTON_TONAL);
    lv_obj_t *plus =
        ps_modal_action_button(row, "+", motion_jog, (uintptr_t)(axis << 8), M3E_BUTTON_TONAL);
    lv_obj_set_width(minus, m3e_scale_px(40));
    lv_obj_set_width(plus, m3e_scale_px(40));
    lv_obj_t *home = ps_modal_action_button(row, LV_SYMBOL_HOME, motion_home,
                                            (uintptr_t)(PS_HOME_X + axis), M3E_BUTTON_TEXT);
    lv_obj_set_width(home, m3e_scale_px(40));
    lv_obj_set_flex_grow(minus, 0);
    lv_obj_set_flex_grow(plus, 0);
    lv_obj_set_flex_grow(home, 0);
}

void ps_modal_motion(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    (void)ctx;
    if (s_dialog)
        return;
    lv_obj_t *dialog = ps_modal_open(parent, "Move / Home");
    if (!dialog)
        return;
    s_dialog = dialog;
    lv_obj_add_event_cb(dialog, motion_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, m3e_space(1), m3e_space(1));

    lv_obj_t *steps = ps_ui_row(body);
    lv_obj_set_width(steps, LV_PCT(100));
    ps_ui_pad(steps, 0, 0, m3e_space(1));
    static const char *const LABELS[] = {"1 mm", "10 mm", "50 mm"};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *btn = ps_modal_action_button(steps, LABELS[i], motion_step, (uintptr_t)i,
                                               M3E_BUTTON_OUTLINED);
        s_step_buttons[i] = btn;
        m3e_button_set_checked(btn, s_step == (i == 0 ? 1 : (i == 1 ? 10 : 50)));
    }

    lv_obj_t *home = ps_ui_row(body);
    lv_obj_set_width(home, LV_PCT(100));
    ps_ui_pad(home, 0, 0, m3e_space(1));
    static const char *const HOME_LABELS[] = {"Home X", "Home Y", "Home Z", "All"};
    for (int i = 0; i < 4; i++)
        ps_modal_action_button(home, HOME_LABELS[i], motion_home,
                               (uintptr_t)(i < 3 ? PS_HOME_X + i : PS_HOME_ALL),
                               M3E_BUTTON_OUTLINED);

    for (int axis = 0; axis < 3; axis++)
        axis_row(body, axis);

    /* Share the footer on short displays so the final action row stays visible. */
    int32_t height = lv_display_get_vertical_resolution(lv_obj_get_display(parent));
    bool short_screen = height <= 320 || m3e_panel_dp(height) <= 320;
    lv_obj_t *extrude = short_screen ? m3e_modal_footer(dialog) : ps_ui_row(body);
    if (!short_screen) {
        lv_obj_set_width(extrude, LV_PCT(100));
        ps_ui_pad(extrude, 0, 0, m3e_space(1));
    }
    ps_modal_action_button(extrude, "Extrude 10", motion_extrude, 10, M3E_BUTTON_OUTLINED);
    ps_modal_action_button(extrude, "Retract 10", motion_extrude, (uintptr_t)-10,
                           M3E_BUTTON_OUTLINED);

    lv_obj_t *motors = ps_modal_footer_button(dialog, "Motors off", M3E_BUTTON_DANGER);
    lv_obj_set_height(motors, ps_modal_action_height());
    lv_obj_add_event_cb(motors, motion_motors_off, LV_EVENT_CLICKED, NULL);
    ps_modal_finish(dialog);
}

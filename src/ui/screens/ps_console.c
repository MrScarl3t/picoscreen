/*
 * Purpose: Composes Console with terminal, macro chips, basic Tune, mesh and PID panes.
 * Ownership: Creates widgets under the shell content parent; pane pointers are static.
 * Threading: Single UI thread; no network or command submission.
 * Lifetime: Widgets are LVGL-owned and rebuilt on navigation.
 * Related: ui/ps_ui.h, libs/m3e/m3e_chip_bar, lv_textarea
 */
#include <stdio.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_tokens.h"
#include "m3e/m3e_viz.h"

#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"

static lv_obj_t *s_panes[3];
static lv_obj_t *s_terminal;
static char s_terminal_buf[768];

static void tab_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    for (int i = 0; i < 3; i++) {
        if (!s_panes[i])
            continue;
        if (i == index)
            lv_obj_set_hidden(s_panes[i], false);
        else
            lv_obj_set_hidden(s_panes[i], true);
    }
}

static void console_deleted(lv_event_t *e) {
    (void)e;
    s_panes[0] = NULL;
    s_panes[1] = NULL;
    s_panes[2] = NULL;
    s_terminal = NULL;
    s_terminal_buf[0] = '\0';
}

static void macro_pressed(lv_event_t *e) {
    char msg[80];
    snprintf(msg, sizeof(msg), "Macro %s is read-only until M4",
             (const char *)lv_event_get_user_data(e));
    ps_toast(ps_ui_layer(), msg);
}

static void send_pressed(lv_event_t *e) {
    lv_obj_t *input = lv_event_get_user_data(e);
    if (!input || !s_terminal)
        return;
    const char *text = lv_textarea_get_text(input);
    if (!text || !text[0])
        return;
    size_t used = strlen(s_terminal_buf);
    size_t room = sizeof(s_terminal_buf) - used - 1;
    if (room > 8) {
        char line[120];
        snprintf(line, sizeof(line), "\n> %s", text);
        strncat(s_terminal_buf, line, room);
        lv_label_set_text(s_terminal, s_terminal_buf);
    }
    lv_textarea_set_text(input, "");
}

static lv_obj_t *terminal_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *pane = ps_ui_col(parent);
    lv_obj_set_size(pane, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(pane, 0, m3e_space(1), 0);

    ps_card_parts term = ps_ui_card(pane, NULL, M3E_CARD_STANDARD);
    lv_obj_set_width(term.card, LV_PCT(100));
    lv_obj_set_flex_grow(term.card, 1);
    ps_ui_card_fill(&term);
    s_terminal_buf[0] = '\0';
    for (uint8_t i = 0; i < ctx->model->console_count && i < PS_UI_CONSOLE_LINES; i++) {
        size_t used = strlen(s_terminal_buf);
        if (used + 1 >= sizeof(s_terminal_buf))
            break;
        strncat(s_terminal_buf, ctx->model->console[i], sizeof(s_terminal_buf) - used - 1);
        strncat(s_terminal_buf, "\n", sizeof(s_terminal_buf) - strlen(s_terminal_buf) - 1);
    }
    if (s_terminal_buf[0] == '\0')
        strcpy(s_terminal_buf, "PicoScreen M2b console - offline preview");
    s_terminal = ps_ui_label(term.body, s_terminal_buf, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    lv_label_set_long_mode(s_terminal, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(s_terminal, LV_PCT(100));

    lv_obj_t *row = ps_ui_row(pane);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_t *input = lv_textarea_create(row);
    lv_textarea_set_one_line(input, true);
    lv_textarea_set_placeholder_text(input, "Send G-code (e.g. G28, M105)");
    lv_obj_set_flex_grow(input, 1);
    ps_ui_input_style(input);
    lv_obj_t *send = m3e_button_create(row, "Send", M3E_BUTTON_FILLED);
    lv_obj_set_size(send, 88, 48);
    lv_obj_add_event_cb(send, send_pressed, LV_EVENT_CLICKED, input);
    return pane;
}

static void tune_value_row(lv_obj_t *parent, const char *label, lv_subject_t *subject,
                           const char *fmt) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_label(row, label, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE);
    lv_obj_t *value =
        ps_ui_chip(row, "", M3E_ROLE_SECONDARY_CONTAINER, M3E_ROLE_ON_SECONDARY_CONTAINER);
    lv_label_bind_text(value, subject, fmt);
}

static lv_obj_t *tune_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *pane = ps_ui_col(parent);
    lv_obj_set_size(pane, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(pane, 0, m3e_space(2), 0);

    ps_card_parts speed = ps_ui_card(pane, "Speed and Flow", M3E_CARD_STANDARD);
    lv_obj_set_width(speed.card, LV_PCT(100));
    tune_value_row(speed.body, "Speed factor", ps_subj_speed, "%d%%");
    tune_value_row(speed.body, "Flow rate", ps_subj_flow, "%d%%");

    ps_card_parts pid = ps_ui_card(pane, "PID / MPC", M3E_CARD_STANDARD);
    lv_obj_set_width(pid.card, LV_PCT(100));
    char text[96];
    snprintf(text, sizeof(text), "%s %d C / %d C - %s", ctx->model->pid_temp > 0 ? "PID" : "MPC",
             ctx->model->pid_temp, ctx->model->pid_target,
             ctx->guard.firmware == PS_FIRMWARE_KALICO ? "Kalico" : "Klipper");
    lv_obj_t *label = ps_ui_label(pid.body, text, M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(label, LV_PCT(100));
    return pane;
}

static lv_obj_t *calibrate_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *pane = ps_ui_col(parent);
    lv_obj_set_size(pane, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(pane, 0, m3e_space(2), 0);

    ps_card_parts mesh = ps_ui_card(pane, "Bed Mesh", M3E_CARD_STANDARD);
    lv_obj_set_width(mesh.card, LV_PCT(100));
    lv_obj_set_flex_grow(mesh.card, 1);
    ps_ui_card_fill(&mesh);
    lv_obj_t *viz = m3e_mesh_create(mesh.body, 8, 8);
    lv_obj_set_size(viz, LV_PCT(100), LV_PCT(100));
    for (int32_t r = 0; r < 8; r++)
        for (int32_t c = 0; c < 8; c++)
            m3e_mesh_set_point(viz, c, r, (float)((c - 3) * (c - 3) - (r - 3)) * 0.05f);

    lv_obj_t *row = ps_ui_row(pane);
    lv_obj_set_width(row, LV_PCT(100));
    const char *actions[] = {"PID CALIBRATE", "PROBE", "INPUT SHAPER"};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *btn = m3e_button_create(row, actions[i], M3E_BUTTON_OUTLINED);
        lv_obj_set_flex_grow(btn, 1);
        lv_obj_set_height(btn, 44);
        if (!(ctx->guard.caps & PS_CAP_PROBE) && i != 0)
            lv_obj_add_state(btn, LV_STATE_DISABLED);
    }
    return pane;
}

lv_obj_t *ps_screen_console(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    ps_ui_pad(root, 0, m3e_space(1), 0);

    lv_obj_t *top = ps_ui_row(root);
    lv_obj_set_width(top, LV_PCT(100));
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    bool compact = ps_breakpoint_compact(ctx->bp);
    lv_obj_t *tabs = ps_ui_row(top);
    ps_ui_pad(tabs, 0, 0, m3e_space(1));
    const char *tab_names[] = {"Terminal", "Tune", "Calibrate"};
    for (int i = 0; i < 3; i++) {
        lv_obj_t *btn =
            m3e_button_create(tabs, tab_names[i], i == 0 ? M3E_BUTTON_FILLED : M3E_BUTTON_TEXT);
        lv_obj_set_height(btn, 44);
        lv_obj_add_event_cb(btn, tab_selected, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    lv_obj_t *fw = m3e_button_create(
        top, ctx->guard.firmware == PS_FIRMWARE_KALICO ? "Kalico" : "Klipper", M3E_BUTTON_OUTLINED);
    lv_obj_set_height(fw, compact ? 34 : 40);
    if (compact)
        ps_ui_dense(fw);
    lv_obj_t *macros = m3e_button_create(top, "Macros", M3E_BUTTON_TONAL);
    lv_obj_set_height(macros, compact ? 34 : 44);
    if (compact)
        ps_ui_dense(macros);

    lv_obj_t *chips = m3e_chip_bar_create(root);
    lv_obj_set_width(chips, LV_PCT(100));
    const char *chips_text[] = {"STATUS", "M105", "GET_POSITION", "QUERY_ENDSTOPS", "HELP"};
    int chip_count = compact ? 3 : 5;
    for (int i = 0; i < chip_count; i++) {
        lv_obj_t *chip =
            m3e_chip_bar_add(chips, chips_text[i], false, macro_pressed, (void *)chips_text[i]);
        (void)chip;
    }

    s_panes[0] = terminal_pane(root, ctx);
    s_panes[1] = tune_pane(root, ctx);
    s_panes[2] = calibrate_pane(root, ctx);
    lv_obj_set_flex_grow(s_panes[0], 1);
    lv_obj_set_flex_grow(s_panes[1], 1);
    lv_obj_set_flex_grow(s_panes[2], 1);
    lv_obj_set_hidden(s_panes[1], true);
    lv_obj_set_hidden(s_panes[2], true);
    lv_obj_add_event_cb(root, console_deleted, LV_EVENT_DELETE, NULL);
    return root;
}

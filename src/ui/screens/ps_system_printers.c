/*
 * Purpose: System Printers page: connection summary and saved printer profile actions.
 * Ownership: Appends LVGL content to caller's body; modal inputs are module-static.
 * Threading: Single UI thread; callbacks mutate config/ps_printers synchronously.
 * Lifetime: Widgets are LVGL-owned; no heap; modal pointers clear on delete.
 * Related: config/ps_printers.h, ui/screens/ps_system_printers.h, ps_modals.h
 */
#include "ui/screens/ps_system_printers.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config/ps_policy.h"
#include "config/ps_printers.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_system_pages_int.h"
#include "ui/screens/ps_text_keyboard.h"
#include "ui/widgets/ps_ui_widgets.h"

static lv_obj_t *s_dialog, *s_name, *s_host, *s_port, *s_kb_box, *s_kb_target;
static int32_t s_edit_index;

static void editor_deleted(lv_event_t *e) {
    (void)e;
    s_dialog = s_name = s_host = s_port = s_kb_box = s_kb_target = NULL;
}
static void focus_field(lv_event_t *e) {
    lv_obj_t *ta = lv_event_get_current_target(e);
    if (!ta)
        ta = lv_event_get_target(e);
    if (!s_kb_box || !ta || ta == s_kb_target)
        return;
    lv_obj_clean(s_kb_box);
    ps_text_keyboard(s_kb_box, ta);
    s_kb_target = ta;
}
static lv_obj_t *modal_field(lv_obj_t *body, const char *label, const char *value,
                             const char *placeholder, uint32_t max_len) {
    (void)ps_ui_caption(body, label, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_t *ta = lv_textarea_create(body);
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_placeholder_text(ta, placeholder);
    lv_textarea_set_text(ta, value ? value : "");
    lv_textarea_set_max_length(ta, max_len);
    lv_obj_set_width(ta, LV_PCT(100));
    ps_ui_input_style(ta);
    lv_obj_add_event_cb(ta, focus_field, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(ta, focus_field, LV_EVENT_FOCUSED, NULL);
    return ta;
}
static void editor_save(lv_event_t *e) {
    (void)e;
    if (!ps_policy_allow_printers_edit())
        return;
    const char *name = s_name ? lv_textarea_get_text(s_name) : "";
    const char *host = s_host ? lv_textarea_get_text(s_host) : "";
    const char *port_text = s_port ? lv_textarea_get_text(s_port) : "";
    if (!name[0] || !host[0]) {
        ps_ui_toast_show(PS_UI_TR(printer_required_fields), 2200, true);
        return;
    }
    if (strlen(name) >= PS_PRINTER_NAME_MAX || strlen(host) >= PS_PRINTER_HOST_MAX) {
        ps_ui_toast_show(PS_UI_TR(printer_fields_too_long), 2200, true);
        return;
    }
    char *end = NULL;
    long port = strtol(port_text, &end, 10);
    if (!end || end == port_text || *end != '\0' || port < 1 || port > 65535) {
        ps_ui_toast_show(PS_UI_TR(printer_port_range), 2200, true);
        return;
    }
    bool editing = s_edit_index >= 0;
    ps_err_t err = editing ? ps_printers_update((size_t)s_edit_index, name, host, (int32_t)port)
                           : ps_printers_add(name, host, (int32_t)port);
    if (err != PS_OK) {
        ps_ui_toast_show(editing ? PS_UI_TR(printer_update_failed) : PS_UI_TR(printer_add_failed),
                         2200, true);
        return;
    }
    lv_obj_t *dialog = s_dialog;
    ps_ui_m3_modal_close(dialog);
    ps_ui_toast_show(editing ? PS_UI_TR(printer_updated) : PS_UI_TR(printer_added), 2200, false);
    ps_sys_refresh_async();
}
static void open_editor(int32_t index) {
    if (!ps_policy_allow_printers_edit() || s_dialog)
        return;
    const ps_printer_profile *profile = NULL;
    if (index >= 0) {
        if ((size_t)index >= ps_printers_count() ||
            (profile = ps_printers_at((size_t)index)) == NULL)
            return;
    } else if (ps_printers_count() >= PS_PRINTERS_MAX) {
        ps_ui_toast_show(PS_UI_TR(printer_list_full), 2200, true);
        return;
    }
    lv_obj_t *dialog = ps_modal_open(ps_ui_layer(), profile ? PS_UI_TR(edit_printer_title)
                                                            : PS_UI_TR(add_printer_title));
    if (!dialog)
        return;
    s_dialog = dialog;
    s_edit_index = profile ? index : -1;
    lv_obj_add_event_cb(dialog, editor_deleted, LV_EVENT_DELETE, NULL);
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(body, true);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    ps_ui_pad(body, 0, ps_ui_m3_space(1), ps_ui_m3_space(1));
    char port[16] = "7125";
    if (profile)
        snprintf(port, sizeof(port), "%d", (int)profile->port);
    s_name = modal_field(body, PS_UI_TR(name_label), profile ? profile->name : "",
                         PS_UI_TR(printer_name_placeholder), PS_PRINTER_NAME_MAX - 1);
    s_host = modal_field(body, PS_UI_TR(host), profile ? profile->host : "",
                         PS_UI_TR(host_placeholder), PS_PRINTER_HOST_MAX - 1);
    s_port = modal_field(body, PS_UI_TR(port), port, "7125", 5);
    s_kb_box = ps_ui_col(body);
    lv_obj_set_width(s_kb_box, LV_PCT(100));
    ps_text_keyboard(s_kb_box, s_name);
    s_kb_target = s_name;
    lv_obj_t *cancel = ps_modal_footer_button(dialog, PS_UI_TR(cancel), PS_UI_M3_BUTTON_TEXT);
    lv_obj_t *save = ps_modal_footer_button(dialog, PS_UI_TR(save), PS_UI_M3_BUTTON_FILLED);
    lv_obj_add_event_cb(cancel, ps_modal_close_cb, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(save, editor_save, LV_EVENT_CLICKED, dialog);
    ps_modal_finish(dialog);
}
static void add_pressed(lv_event_t *e) {
    (void)e;
    open_editor(-1);
}
static void edit_pressed(lv_event_t *e) {
    open_editor((int32_t)(intptr_t)lv_event_get_user_data(e));
}
static void delete_confirm(void *user_data) {
    int32_t index = (int32_t)(intptr_t)user_data;
    if (!ps_policy_allow_printers_edit())
        return;
    if (ps_printers_count() <= 1) {
        ps_ui_toast_show(PS_UI_TR(printer_remove_last), 2200, true);
        return;
    }
    ps_err_t err = ps_printers_remove((size_t)index);
    ps_ui_toast_show(err == PS_OK ? PS_UI_TR(printer_removed) : PS_UI_TR(printer_remove_failed),
                     2200, err != PS_OK);
    ps_sys_refresh_async();
}
static void delete_pressed(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (!ps_policy_allow_printers_edit())
        return;
    if (ps_printers_count() <= 1) {
        ps_ui_toast_show(PS_UI_TR(printer_remove_last), 2200, true);
        return;
    }
    const ps_printer_profile *profile = ps_printers_at((size_t)index);
    char message[160];
    snprintf(message, sizeof(message), PS_UI_TR(remove_printer_format),
             profile && profile->name[0] ? profile->name : PS_UI_TR(printer),
             profile ? profile->host : "");
    ps_ui_m3_confirm_dialog(ps_ui_layer(), PS_UI_TR(delete_printer_title), message,
                            PS_UI_TR(delete), PS_UI_TR(cancel), delete_confirm,
                            (void *)(intptr_t)index);
}
static void switch_pressed(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    bool ok =
        ps_policy_allow_printers_edit() && ps_ui_request_action(PS_UI_ACTION_PRINTER_SWITCH, index);
    ps_ui_toast_show(ok ? PS_UI_TR(switching_printer) : PS_UI_TR(printer_switch_unavailable), 2200,
                     !ok);
}
static const char *link_name(const ps_ui_model *m) {
    switch (m->link_state) {
    case PS_LINK_LIVE:
        return PS_UI_TR(connected);
    case PS_LINK_CONNECTING:
        return PS_UI_TR(connecting);
    case PS_LINK_STALE:
        return PS_UI_TR(stale);
    default:
        return PS_UI_TR(offline);
    }
}
static void build_summary(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *m = ctx->model;
    char text[32];
    ps_card_parts card = ps_sys_card(parent);
    ps_sys_info(card.body, PS_UI_TR(host),
                m->snap.printer.host[0] ? m->snap.printer.host : PS_UI_TR(not_set));
    snprintf(text, sizeof(text), "%u", (unsigned)m->snap.printer.port);
    ps_sys_info(card.body, PS_UI_TR(port), text);
    ps_sys_info(card.body, PS_UI_TR(name_label),
                m->snap.printer.name[0] ? m->snap.printer.name : "Moonraker");
    ps_sys_info(card.body, PS_UI_TR(link), link_name(m));
    ps_sys_info(card.body, PS_UI_TR(firmware), ps_firmware_name(m->firmware));
}
static lv_obj_t *row_action(lv_obj_t *row, const char *label, lv_event_cb_t cb, void *data,
                            ps_ui_m3_button_variant_t variant) {
    lv_obj_t *button = ps_ui_m3_button_create(row, label, variant);
    lv_obj_set_width(button, 0);
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_height(button, 34);
    ps_ui_dense(button);
    ps_ui_button_fit(button);
    lv_obj_set_ext_click_area(button, 7);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, data);
    return button;
}
static void build_profile_head(lv_obj_t *body, const char *name, bool active) {
    lv_obj_t *head = ps_ui_row(body);
    lv_obj_set_width(head, LV_PCT(100));
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *title = ps_ui_label(head, name, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    lv_obj_set_flex_grow(title, 1);
    ps_ui_fit(title);
    if (active)
        (void)ps_ui_chip(head, PS_UI_TR(printer_active), PS_UI_M3_ROLE_PRIMARY_CONTAINER,
                         PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER);
}

static void build_profile_card(lv_obj_t *parent, size_t index, size_t active) {
    const ps_printer_profile *profile = ps_printers_at(index);
    if (!profile)
        return;
    ps_card_parts card = ps_sys_card(parent);
    build_profile_head(card.body, profile->name[0] ? profile->name : PS_UI_TR(printer),
                       index == active);
    char host[128];
    snprintf(host, sizeof(host), "%s:%d", profile->host, (int)profile->port);
    ps_sys_info(card.body, PS_UI_TR(host), host);
    if (!ps_policy_allow_printers_edit())
        return;
    lv_obj_t *actions = ps_ui_row(card.body);
    lv_obj_set_width(actions, LV_PCT(100));
    ps_ui_pad(actions, 0, 0, ps_ui_m3_space(1));
    if (index != active)
        (void)row_action(actions, PS_UI_TR(printer_switch), switch_pressed, (void *)(intptr_t)index,
                         PS_UI_M3_BUTTON_TONAL);
    (void)row_action(actions, PS_UI_TR(printer_edit), edit_pressed, (void *)(intptr_t)index,
                     PS_UI_M3_BUTTON_OUTLINED);
    (void)row_action(actions, PS_UI_TR(printer_delete), delete_pressed, (void *)(intptr_t)index,
                     PS_UI_M3_BUTTON_TEXT);
}
static void build_profiles(lv_obj_t *parent) {
    size_t count = ps_printers_count();
    size_t active = ps_printers_active();
    if (active < count)
        build_profile_card(parent, active, active);
    for (size_t i = 0; i < count && i < PS_PRINTERS_MAX; i++)
        if (i != active)
            build_profile_card(parent, i, active);
}
void ps_system_build_printers_page(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    if (!parent || !ctx || !ctx->model)
        return;
    const ps_ui_model *m = ctx->model;
    bool current_only = ps_printers_count() == 0 && m->link_state == PS_LINK_LIVE;
    if (current_only) {
        ps_card_parts current = ps_sys_card(parent);
        build_profile_head(
            current.body, m->snap.printer.name[0] ? m->snap.printer.name : PS_UI_TR(printer), true);
        ps_sys_note(current.body, PS_UI_TR(printer_current_only));
    }
    build_profiles(parent);
    if (!ps_policy_allow_printers_edit()) {
        build_summary(parent, ctx);
        ps_card_parts card = ps_sys_card(parent);
        ps_sys_note(card.body, PS_UI_TR(printer_edit_locked));
        return;
    }
    ps_card_parts add_card = ps_sys_card(parent);
    ps_ui_pad(add_card.body, ps_ui_m3_space(1), ps_ui_m3_space(1), 0);
    lv_obj_t *add = ps_sys_action(add_card.body, PS_UI_TR(printer_add), add_pressed, NULL,
                                  PS_UI_M3_BUTTON_FILLED);
    lv_obj_set_width(add, LV_SIZE_CONTENT);
    lv_obj_set_ext_click_area(add, 7);
    build_summary(parent, ctx);
    if (current_only)
        return;
    char note[64];
    snprintf(note, sizeof(note), PS_UI_TR(printer_saved_count), (unsigned)ps_printers_count(),
             (unsigned)PS_PRINTERS_MAX);
    ps_sys_note(add_card.body, note);
    if (ps_printers_count() == 0) {
        ps_card_parts empty = ps_sys_card(parent);
        ps_sys_note(empty.body, PS_UI_TR(printer_empty_note));
    }
}

/*
 * Purpose: Shared modal chrome: width clamp, compact metrics and scroll fallback.
 * Ownership: Owns no state; callers own the returned dialog subtree.
 * Threading: Single UI thread only.
 * Lifetime: Borrowed LVGL objects; self-delete with their scrim.
 * Related: ui/screens/ps_modal_temp.c, ps_modal_print.c, ps_modals_actions.c
 */
#include "ui/screens/ps_modals.h"

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

lv_obj_t *ps_modal_open(lv_obj_t *parent, const char *title) {
    if (!parent)
        parent = ps_ui_layer();
    if (!parent)
        return NULL;
    lv_obj_t *dialog = ps_ui_m3_modal_create(parent, title);
    if (!dialog)
        return NULL;
    int32_t width = lv_obj_get_width(parent) * 92 / 100;
    if (width > 440)
        width = 440;
    if (width < 280)
        width = 280;
    if (width > lv_obj_get_width(parent) - 8)
        width = lv_obj_get_width(parent) - 8;
    lv_obj_set_width(dialog, width);
    int32_t pad = ps_ui_m3_tokens_compact() ? 8 : 12;
    ps_ui_pad(dialog, pad, ps_ui_m3_space(2), ps_ui_m3_space(2));
    return dialog;
}

void ps_modal_finish(lv_obj_t *dialog) {
    if (!dialog)
        return;
    lv_obj_t *scrim = lv_obj_get_parent(dialog);
    if (!scrim)
        return;
    lv_obj_update_layout(scrim);
    int32_t available = lv_obj_get_height(scrim) - ps_ui_m3_space(4) * 2;
    if (available < 120)
        available = lv_obj_get_height(scrim);
    if (lv_obj_get_height(dialog) <= available)
        return;
    lv_obj_set_height(dialog, available);
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    if (!body)
        return;
    lv_obj_set_height(body, 0);
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_scrollable(body, true);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
}

lv_obj_t *ps_modal_footer_button(lv_obj_t *dialog, const char *label,
                                 ps_ui_m3_button_variant_t variant) {
    lv_obj_t *footer = ps_ui_m3_modal_footer(dialog);
    if (!footer)
        return NULL;
    lv_obj_t *button = ps_ui_m3_button_create(footer, label, variant);
    if (!button)
        return NULL;
    int32_t height = ps_ui_m3_tokens_compact() ? 32 : 44;
    ps_ui_dense(button);
    lv_obj_set_height(button, height);
    int32_t outset = ps_ui_m3_scale_px(height == 32 ? 8 : 6);
    /* Use the dialog's existing spacing for the footer's enlarged touch area. */
    int32_t bottom_growth = LV_MAX(0, outset - lv_obj_get_style_pad_bottom(footer, 0));
    int32_t bottom = lv_obj_get_style_pad_bottom(dialog, 0);
    ps_ui_m3_num(dialog, LV_STYLE_PAD_BOTTOM, LV_MAX(0, bottom - bottom_growth), 0);
    ps_ui_m3_num(footer, LV_STYLE_MARGIN_TOP, -LV_MIN(outset, lv_obj_get_style_pad_row(dialog, 0)),
                 0);
    ps_ui_m3_button_extend_in_row(button, outset);
    /* Footer buttons keep their own text width; callers may grow one of them. */
    lv_obj_set_width(button, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(button, 0);
    return button;
}

static void close_dialog(lv_event_t *e) {
    ps_ui_m3_modal_close(lv_event_get_user_data(e));
}

static void power_reboot(void *user_data) {
    (void)user_data;
    ps_command_intent intent = ps_intent_host_reboot();
    intent.confirmed = true;
    (void)ps_ui_intent_submit(intent);
}

static void power_shutdown(void *user_data) {
    (void)user_data;
    ps_command_intent intent = ps_intent_host_shutdown();
    intent.confirmed = true;
    (void)ps_ui_intent_submit(intent);
}

static void firmware_confirmed(void *user_data) {
    (void)user_data;
    ps_command_intent intent = ps_intent_firmware_restart();
    intent.confirmed = true;
    (void)ps_ui_intent_submit(intent);
}

static void firmware_restart(lv_event_t *e) {
    ps_ui_m3_confirm_dialog(ps_ui_layer(), PS_UI_TR(firmware_restart_confirm),
                            PS_UI_TR(firmware_restart_note), PS_UI_TR(firmware_restart),
                            PS_UI_TR(cancel), firmware_confirmed, NULL);
    ps_ui_m3_modal_close(lv_event_get_user_data(e));
}

static void reboot_confirm(lv_event_t *e) {
    ps_ui_m3_confirm_dialog(ps_ui_layer(), PS_UI_TR(reboot_host_confirm),
                            PS_UI_TR(reboot_host_note), PS_UI_TR(reboot), PS_UI_TR(cancel),
                            power_reboot, NULL);
    ps_ui_m3_modal_close(lv_event_get_user_data(e));
}

static void shutdown_confirm(lv_event_t *e) {
    ps_ui_m3_confirm_dialog(ps_ui_layer(), PS_UI_TR(shutdown_host_confirm),
                            PS_UI_TR(shutdown_host_note), PS_UI_TR(shutdown), PS_UI_TR(cancel),
                            power_shutdown, NULL);
    ps_ui_m3_modal_close(lv_event_get_user_data(e));
}

void ps_modal_power(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    (void)ctx;
    lv_obj_t *dialog = ps_modal_open(parent, PS_UI_TR(power_host_control));
    if (!dialog)
        return;
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, ps_ui_m3_space(1), ps_ui_m3_space(1));
    const ps_ui_model *model = ps_ui_model_get();
    bool busy = model && ps_print_state_is_active(model->snap.state);
    if (busy) {
        lv_obj_t *why =
            ps_ui_caption(body, PS_UI_TR(host_actions_blocked_printing), PS_UI_M3_ROLE_ERROR);
        lv_obj_set_width(why, LV_PCT(100));
    }
    lv_obj_t *column = ps_ui_col(body);
    lv_obj_set_width(column, LV_PCT(100));
    lv_obj_t *fw =
        ps_ui_m3_button_create(column, PS_UI_TR(firmware_restart), PS_UI_M3_BUTTON_OUTLINED);
    lv_obj_set_width(fw, LV_PCT(100));
    lv_obj_add_event_cb(fw, firmware_restart, LV_EVENT_CLICKED, dialog);
    ps_ui_caption(column, PS_UI_TR(destructive_actions), PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_t *reboot =
        ps_ui_m3_button_create(column, PS_UI_TR(reboot_host), PS_UI_M3_BUTTON_OUTLINED);
    lv_obj_set_width(reboot, LV_PCT(100));
    lv_obj_add_event_cb(reboot, reboot_confirm, LV_EVENT_CLICKED, dialog);
    lv_obj_t *off = ps_ui_m3_button_create(column, PS_UI_TR(shutdown_host), PS_UI_M3_BUTTON_DANGER);
    lv_obj_set_width(off, LV_PCT(100));
    lv_obj_add_event_cb(off, shutdown_confirm, LV_EVENT_CLICKED, dialog);
    if (busy) {
        lv_obj_add_state(fw, LV_STATE_DISABLED);
        lv_obj_add_state(reboot, LV_STATE_DISABLED);
        lv_obj_add_state(off, LV_STATE_DISABLED);
    }
    lv_obj_t *close = ps_modal_footer_button(dialog, PS_UI_TR(close), PS_UI_M3_BUTTON_OUTLINED);
    if (close)
        lv_obj_add_event_cb(close, close_dialog, LV_EVENT_CLICKED, dialog);
    ps_modal_finish(dialog);
}

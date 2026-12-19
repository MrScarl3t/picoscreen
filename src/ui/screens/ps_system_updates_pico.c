/* See ps_system_updates_pico.h for the contract. */
#include "ui/screens/ps_system_updates_pico.h"

#include <stdio.h>
#include <string.h>

#include "config/ps_policy.h"
#include "core/ps_err.h"
#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_system_pages_int.h"

static lv_obj_t *button(lv_obj_t *parent, const char *label, int32_t width, lv_event_cb_t callback,
                        void *data, m3e_button_variant_t variant) {
    lv_obj_t *obj = m3e_button_create(parent, label, variant);
    ps_ui_dense(obj);
    ps_ui_button_fit(obj);
    lv_obj_t *text = lv_obj_get_child(obj, 0);
    int32_t fit_width = m3e_scale_px(width);
    if (text) {
        const lv_font_t *font = lv_obj_get_style_text_font(text, LV_PART_MAIN);
        if (font) {
            lv_point_t size = {0, 0};
            lv_text_get_size(&size, label, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            int32_t needed = size.x + lv_obj_get_style_pad_left(obj, LV_PART_MAIN) +
                             lv_obj_get_style_pad_right(obj, LV_PART_MAIN) + 2;
            if (needed > fit_width)
                fit_width = needed;
        }
    }
    lv_obj_set_size(obj, fit_width, m3e_scale_px(34));
    lv_obj_set_ext_click_area(obj, 8);
    if (callback)
        lv_obj_add_event_cb(obj, callback, LV_EVENT_CLICKED, data);
    return obj;
}

static const char *error_text(ps_err_t error) {
    switch (error) {
    case PS_ERR_INVALID:
        return "Invalid update channel or manifest URL";
    case PS_ERR_IO:
        return "Could not run the update downloader";
    case PS_ERR_NOMEM:
        return "Insufficient memory for the update check";
    case PS_ERR_TIMEOUT:
        return "The update server timed out. Check the network and try again.";
    case PS_ERR_HTTP:
        return "The update server rejected the request. Try again later.";
    case PS_ERR_PROTOCOL:
        return "The update manifest is invalid or incomplete.";
    case PS_ERR_TOO_LARGE:
        return "The update manifest was too large to accept.";
    case PS_ERR_UNSUPPORTED:
        return "No update is published for this device or tier.";
    case PS_ERR_READ_ONLY:
        return "Updates are disabled by device policy.";
    case PS_ERR_BUSY:
        return "An update check is already running.";
    default:
        return "The update check failed. Try again.";
    }
}

static void check_pressed(lv_event_t *event) {
    (void)event;
    if (ps_policy_allow_updates_ui() && !ps_ui_request_action(PS_UI_ACTION_UPDATE_CHECK, 0))
        ps_ui_toast_show("Update check is unavailable", 2200, true);
}

static void channel_pressed(lv_event_t *event) {
    const char *name = (const char *)lv_event_get_user_data(event);
    const char *value = strcmp(name, "beta") == 0 ? "1" : strcmp(name, "nightly") == 0 ? "2" : "0";
    if (!ps_policy_allow_updates_ui())
        return;
    if (ps_ui_cfg_set("updates.channel", value)) {
        ps_ui_toast_show("Update channel saved", 1600, false);
        ps_ui_refresh_screen();
    } else {
        ps_ui_toast_show("Channel change unavailable", 1800, true);
    }
}

static void install_prepare_pressed(lv_event_t *event) {
    const ps_ui_model *model = ps_ui_model_get();
    (void)event;
    if (!model || !model->self_install_can_request)
        return;
    if (!ps_ui_request_action(PS_UI_ACTION_INSTALL_PREPARE, model->self_install_offer_id))
        ps_ui_toast_show("Update is no longer ready; check again.", 2200, true);
}

static void install_confirm(void *user_data) {
    const ps_ui_model *model = ps_ui_model_get();
    int32_t id = (int32_t)(intptr_t)user_data;
    if (!model || model->self_install_offer_id != id)
        return;
    (void)ps_ui_request_action(PS_UI_ACTION_INSTALL_CONFIRM, id);
}

static void install_confirm_unknown(void *user_data) {
    const ps_ui_model *model = ps_ui_model_get();
    int32_t id = (int32_t)(intptr_t)user_data;
    if (!model || model->self_install_offer_id != id)
        return;
    (void)ps_ui_request_action(PS_UI_ACTION_INSTALL_CONFIRM_UNKNOWN, id);
}

static void install_action_pressed(lv_event_t *event) {
    const ps_ui_model *model = ps_ui_model_get();
    int32_t id = model ? model->self_install_offer_id : 0;
    if (!model || !model->self_install_can_request)
        return;
    if (model->self_install_phase == PS_UI_INSTALL_UNKNOWN) {
        m3e_confirm_dialog(ps_ui_layer(), "Unknown installed build",
                           "The installed identity cannot be verified. Continue only if you "
                           "explicitly trust this build.",
                           "Trust and install", "Cancel", install_confirm_unknown,
                           (void *)(intptr_t)id);
    } else if (model->self_install_phase == PS_UI_INSTALL_CONFIRM_READY) {
        m3e_confirm_dialog(
            ps_ui_layer(), "Install PicoScreen update?",
            "The printer must be idle. PicoScreen will verify the release again before installing.",
            "Install", "Cancel", install_confirm, (void *)(intptr_t)id);
    } else {
        install_prepare_pressed(event);
    }
}

void ps_system_updates_build_pico(lv_obj_t *parent, const ps_ui_model *model, bool managed) {
    static const char *const names[] = {"stable", "beta", "nightly"};
    char selected[16] = "0";
    char detail[320];
    lv_obj_t *head;
    (void)ps_ui_cfg_get("updates.channel", selected, sizeof(selected));
    if (!managed) {
        head = ps_sys_tile(parent, M3E_ROLE_SURFACE_LOW);
        lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
        ps_ui_min_height(head, m3e_scale_px(40));
        lv_obj_set_width(head, LV_PCT(100));
        lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        ps_ui_pad(head, 0, 0, m3e_space(1));
        ps_ui_label(head, "PicoScreen", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
        lv_obj_t *install =
            button(head, "Install Update", 112, install_action_pressed, NULL, M3E_BUTTON_FILLED);
        if (!model->self_install_can_request)
            lv_obj_add_state(install, LV_STATE_DISABLED);
        button(head, "Check", 64, check_pressed, NULL, M3E_BUTTON_TONAL);
    }
    lv_obj_t *channels = ps_ui_row(parent);
    ps_ui_pad(channels, 0, 0, m3e_space(1));
    ps_ui_label(channels, "Channel", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE_VARIANT);
    for (size_t i = 0; i < 3; i++) {
        lv_obj_t *choice =
            button(channels, names[i], 88, channel_pressed, (void *)names[i], M3E_BUTTON_TONAL);
        if (selected[0] == (char)('0' + i))
            lv_obj_add_state(choice, LV_STATE_CHECKED);
    }
    if (managed)
        return;
    if (model->self_install_phase == PS_UI_INSTALL_PREPARING)
        snprintf(detail, sizeof(detail), "Preparing a verified update...");
    else if (model->self_install_phase == PS_UI_INSTALL_CONFIRMING)
        snprintf(detail, sizeof(detail), "Rechecking printer state and release identity...");
    else if (model->self_install_phase == PS_UI_INSTALL_LAUNCHING)
        snprintf(detail, sizeof(detail), "Starting the verified installer...");
    else if (model->self_install_phase == PS_UI_INSTALL_ACCEPTED)
        snprintf(detail, sizeof(detail), "Update accepted. Waiting for restart health check.");
    else if (model->self_install_phase == PS_UI_INSTALL_FAILED)
        snprintf(detail, sizeof(detail), "Update failed: %s. Rollback remains available.",
                 error_text(model->self_install_error));
    else if (model->self_update_status == PS_OK && model->self_update_available_version[0]) {
        const char *installed = model->self_update_installed_version;
        if (installed[0])
            snprintf(detail, sizeof(detail), "Installed %s | Available %s", installed,
                     model->self_update_available_version);
        else
            snprintf(detail, sizeof(detail), "Available %s | Installed version unknown",
                     model->self_update_available_version);
    } else if (model->self_update_status != PS_OK && model->self_update_status != PS_ERR_STALE &&
               model->self_update_status != PS_ERR_INCOMPLETE)
        snprintf(detail, sizeof(detail), "Update check: %s. Check again before installing.",
                 error_text(model->self_update_status));
    else
        snprintf(detail, sizeof(detail),
                 "Channel selection is saved. Check for an available version.");
    ps_sys_note(parent, detail);
}

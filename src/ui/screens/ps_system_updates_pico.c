/* See ps_system_updates_pico.h for the contract. */
#include "ui/screens/ps_system_updates_pico.h"

#include <stdio.h>
#include <string.h>

#include "config/ps_policy.h"
#include "core/ps_err.h"
#include "net/ps_self_update.h"
#include "ps_build_config.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_system_pages_int.h"
#include "ui/screens/ps_system_updates.h"
#include "ui/widgets/ps_ui_widgets.h"

static const ps_tr_key channel_keys[] = {PS_TR_channel_stable, PS_TR_channel_beta,
                                         PS_TR_channel_nightly};

static uint32_t selected_channel(void) {
    char value[16] = "0";
    (void)ps_ui_cfg_get("updates.channel", value, sizeof(value));
    return value[0] == '1' ? 1u : value[0] == '2' ? 2u : 0u;
}

static void channel_pressed(lv_event_t *event) {
    static const char *const values[] = {"0", "1", "2"};
    uint32_t index = (uint32_t)(uintptr_t)lv_event_get_user_data(event);
    if (index >= sizeof(values) / sizeof(values[0]) || !ps_policy_allow_updates_ui() ||
        !ps_policy_setting_key_allowed("updates.channel"))
        return;
    if (!ps_ui_cfg_set("updates.channel", values[index]))
        ps_ui_toast_show(PS_UI_TR(channel_change_unavailable), 1800, true);
    ps_sys_refresh_async();
}

void ps_updates_build_channel_control(lv_obj_t *parent) {
    uint32_t selected = selected_channel();
    int32_t language = ps_ui_model_get()->language;
    const char *channels[3] = {ps_tr(channel_keys[0], language), ps_tr(channel_keys[1], language),
                               ps_tr(channel_keys[2], language)};
    if (!ps_policy_setting_key_allowed("updates.channel")) {
        char status[64];
        snprintf(status, sizeof(status), PS_UI_TR(channel_locked_format), channels[selected]);
        ps_sys_note(parent, status);
        return;
    }
    lv_obj_t *segment = ps_ui_segment_compact(parent, channels, 3, selected, channel_pressed);
    if (!segment)
        return;
    ps_ui_segment_fill(segment);
    for (uint32_t i = 0; i < lv_obj_get_child_count(segment); i++) {
        lv_obj_t *choice = lv_obj_get_child(segment, (int32_t)i);
        lv_obj_set_height(choice, ps_ui_m3_scale_px(28));
    }
}

int ps_system_updates_managed(const ps_update_status *updates) {
    if (!updates->enabled || !updates->available)
        return -1;
    for (uint8_t i = 0; i < updates->count && i < PS_UPDATE_COMPONENT_MAX; i++) {
        if (strcmp(updates->components[i].name, "picoscreen") == 0)
            return i;
    }
    return -1;
}

bool ps_system_updates_stable_selected(void) {
    return selected_channel() == 0;
}

static const char *installed_version(const ps_ui_model *model) {
    return model->self_update_installed_version[0] ? model->self_update_installed_version
                                                   : PS_VERSION;
}

static bool newer(const ps_ui_model *model) {
    const char *remote = model->self_update_available_version;
    const char *installed = installed_version(model);
    if (!remote || !remote[0])
        return false;
    installed += (*installed == 'v' || *installed == 'V');
    remote += (*remote == 'v' || *remote == 'V');
    return model->self_update_status == PS_OK &&
           (ps_update_version_compare(installed, remote) < 0 ||
            ps_update_identity_changed(installed, model->self_update_installed_commit, remote,
                                       model->self_update_available_commit));
}

uint8_t ps_system_updates_count(const ps_ui_model *model) {
    int managed = ps_system_updates_managed(&model->updates);
    uint8_t count = managed < 0 && newer(model) ? 1 : 0;
    for (uint8_t i = 0; i < model->updates.count && i < PS_UPDATE_COMPONENT_MAX; i++) {
        const ps_update_component *component = &model->updates.components[i];
        if (i != managed && strcmp(component->name, "picoscreen") == 0)
            continue;
        count += component->state == PS_UPDATE_AVAILABLE || component->state == PS_UPDATE_DIRTY ||
                 component->state == PS_UPDATE_INVALID;
    }
    return count;
}

static void install_prepare_pressed(lv_event_t *event) {
    const ps_ui_model *model = ps_ui_model_get();
    (void)event;
    if (!model || !model->self_install_can_request)
        return;
    if (!ps_ui_request_action(PS_UI_ACTION_INSTALL_PREPARE, model->self_install_offer_id))
        ps_ui_toast_show(PS_UI_TR(update_not_ready), 2200, true);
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
    if (!model || ps_print_state_is_active(model->snap.state))
        return;
    int32_t id = model->self_install_offer_id;
    if (model->self_install_phase == PS_UI_INSTALL_CONFIRM_READY) {
        if (model->self_install_allow_unknown) {
            ps_ui_m3_confirm_dialog(ps_ui_layer(), PS_UI_TR(unknown_build_title),
                                    PS_UI_TR(unknown_build_body), PS_UI_TR(trust_and_install),
                                    PS_UI_TR(cancel), install_confirm_unknown,
                                    (void *)(intptr_t)id);
        } else {
            ps_ui_m3_confirm_dialog(ps_ui_layer(), PS_UI_TR(install_update_title),
                                    PS_UI_TR(install_update_body), PS_UI_TR(install_action),
                                    PS_UI_TR(cancel), install_confirm, (void *)(intptr_t)id);
        }
        return;
    }
    /* Post-launch uncertainty only retries the readiness check; it is never
     * consent to install an unverified build. */
    if (!model->self_install_can_request)
        return;
    install_prepare_pressed(event);
}

void ps_system_updates_build_pico(lv_obj_t *parent, const ps_ui_model *model) {
    char detail[64];
    const char *installed = installed_version(model);
    const char *remote = model->self_update_available_version;
    bool available = newer(model);
    const ps_ui_model *ui_model = ps_ui_model_get();
    int32_t language = ui_model ? ui_model->language : 0;
    const char *channel = ps_tr(channel_keys[selected_channel()], language);
    bool unverified = model->self_update_status == PS_OK && !model->self_update_installed_commit[0];
    const char *identity = unverified ? PS_UI_TR(suffix_unverified) : "";
    if (available)
        snprintf(detail, sizeof(detail), "v%s%s -> v%s",
                 installed + (*installed == 'v' || *installed == 'V'), identity,
                 remote + (*remote == 'v' || *remote == 'V'));
    else
        snprintf(detail, sizeof(detail), "v%s%s (%s)",
                 installed + (*installed == 'v' || *installed == 'V'), identity, channel);
    lv_obj_t *row = ps_system_updates_row(parent, "picoscreen", detail);
    const char *status = PS_UI_TR(update_status_not_checked);
    bool current = false;
    switch (model->self_install_phase) {
    case PS_UI_INSTALL_PREPARING:
        status = PS_UI_TR(update_status_preparing);
        break;
    case PS_UI_INSTALL_CONFIRMING:
    case PS_UI_INSTALL_LAUNCHING:
    case PS_UI_INSTALL_ACCEPTED:
        status = PS_UI_TR(update_status_updating);
        break;
    default:
        if (model->self_install_phase == PS_UI_INSTALL_CONFIRM_READY ||
            (available &&
             (model->self_install_can_request || ps_print_state_is_active(model->snap.state)) &&
             model->self_install_phase != PS_UI_INSTALL_FAILED)) {
            lv_obj_t *button = ps_system_updates_action(
                row, PS_UI_TR(update), 76, PS_UI_M3_BUTTON_FILLED, install_action_pressed, NULL);
            lv_obj_set_state(button, LV_STATE_DISABLED,
                             ps_print_state_is_active(model->snap.state));
            return;
        }
        if (model->self_update_status == PS_ERR_INCOMPLETE)
            status = PS_UI_TR(update_status_checking);
        else if (model->self_install_phase == PS_UI_INSTALL_FAILED)
            status = PS_UI_TR(update_status_failed);
        else if (available)
            status = PS_UI_TR(update_status_available);
        else if (model->self_update_status == PS_OK && remote[0]) {
            status = unverified ? PS_UI_TR(update_status_unverified) : PS_UI_TR(up_to_date);
            current = !unverified;
        } else if (model->self_update_status != PS_OK && model->self_update_status != PS_ERR_STALE)
            status = model->self_update_status == PS_ERR_UNSUPPORTED
                         ? PS_UI_TR(unavailable)
                         : PS_UI_TR(update_status_check_failed);
        break;
    }
    ps_system_updates_status(row, status, current);
}

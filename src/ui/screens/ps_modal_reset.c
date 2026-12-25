/*
 * Purpose: Hold-to-confirm reset confirmation for settings buttons and segments.
 * Ownership: Static bounded bindings by button; one active confirm dialog on layer.
 * Thread/reentrancy: Single UI thread only; callbacks are LVGL event driven.
 * Allocation/lifetime: No heap; delete callbacks clear bindings; dialog self-deletes.
 * Related: ui/ps_ui.h, ui/ps_ui_intent.h, ui/widgets/ps_ui_button.h, ui/widgets/ps_ui_modal.h.
 */
#include "ui/screens/ps_modal_reset.h"

#include <stdio.h>

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/widgets/ps_ui_widgets.h"

#define RESET_MAX_BINDINGS 96
#define RESET_TEXT_CAP 64

typedef struct {
    lv_obj_t *button;
    const char *name;
    const char *key;
    lv_event_cb_t on_applied;
} reset_binding_t;

static reset_binding_t s_bindings[RESET_MAX_BINDINGS];
static lv_obj_t *s_dialog;
static char s_name[RESET_TEXT_CAP];
static char s_key[RESET_TEXT_CAP];
static lv_event_cb_t s_on_applied;

static void reset_refresh_async(void *unused) {
    (void)unused;
    ps_ui_refresh_screen();
}

static reset_binding_t *find_binding(lv_obj_t *button) {
    for (uint32_t i = 0; i < RESET_MAX_BINDINGS; i++)
        if (s_bindings[i].button == button)
            return &s_bindings[i];
    return NULL;
}

static void reset_confirm_cb(void *user_data) {
    (void)user_data;
    lv_event_cb_t on_applied = s_on_applied;
    bool ok = ps_ui_cfg_reset(s_key);
    if (ok) {
        (void)ps_ui_request_action(PS_UI_ACTION_SAVE_CONFIG, 0);
        ps_ui_toast_show(PS_UI_TR(modal_reset_ok_toast), 2400, false);
        if (on_applied)
            on_applied(NULL);
        else
            lv_async_call(reset_refresh_async, NULL);
    } else {
        ps_ui_toast_show(PS_UI_TR(modal_reset_fail_toast), 2400, true);
    }
    s_on_applied = NULL;
    s_name[0] = '\0';
    s_key[0] = '\0';
}

static void reset_dialog_delete_cb(lv_event_t *e) {
    if (lv_event_get_target(e) == s_dialog)
        s_dialog = NULL;
}

static void reset_hold_cb(lv_event_t *e) {
    lv_obj_t *button = lv_event_get_target(e);
    if (!button || s_dialog)
        return;
    reset_binding_t *binding = find_binding(button);
    if (!binding || !binding->key)
        return;
    lv_obj_t *layer = ps_ui_layer();
    if (!layer)
        return;
    snprintf(s_name, sizeof(s_name), "%s",
             binding->name ? binding->name : PS_UI_TR(modal_reset_setting_fallback));
    snprintf(s_key, sizeof(s_key), "%s", binding->key);
    s_on_applied = binding->on_applied;
    char message[128];
    snprintf(message, sizeof(message), PS_UI_TR(modal_reset_confirm_message), s_name);
    s_dialog = ps_ui_m3_confirm_dialog(layer, PS_UI_TR(modal_reset_confirm_title), message,
                                       PS_UI_TR(modal_reset_action), PS_UI_TR(cancel),
                                       reset_confirm_cb, NULL);
    if (!s_dialog) {
        s_on_applied = NULL;
        s_name[0] = '\0';
        s_key[0] = '\0';
        return;
    }
    ps_ui_m3_modal_set_compact(s_dialog, true);
    lv_obj_add_event_cb(s_dialog, reset_dialog_delete_cb, LV_EVENT_DELETE, NULL);
}

static void reset_binding_delete_cb(lv_event_t *e) {
    reset_binding_t *binding = lv_event_get_user_data(e);
    if (binding)
        binding->button = NULL;
}

void ps_modal_reset_attach(lv_obj_t *button, const char *setting_name, const char *key,
                           lv_event_cb_t on_applied) {
    if (!button || !key)
        return;
    reset_binding_t *binding = find_binding(button);
    if (!binding) {
        for (uint32_t i = 0; i < RESET_MAX_BINDINGS; i++) {
            if (!s_bindings[i].button) {
                binding = &s_bindings[i];
                break;
            }
        }
        if (!binding)
            return;
        binding->button = button;
        lv_obj_add_event_cb(button, reset_binding_delete_cb, LV_EVENT_DELETE, binding);
    }
    binding->name = setting_name ? setting_name : key;
    binding->key = key;
    binding->on_applied = on_applied;
    ps_ui_m3_hold_button_set_cb(button, reset_hold_cb);
}

void ps_modal_reset_attach_segment(lv_obj_t *segment, const char *setting_name, const char *key,
                                   lv_event_cb_t on_applied) {
    if (!segment)
        return;
    uint32_t count = lv_obj_get_child_count(segment);
    for (uint32_t i = 0; i < count; i++)
        ps_modal_reset_attach(lv_obj_get_child(segment, (int32_t)i), setting_name, key, on_applied);
}

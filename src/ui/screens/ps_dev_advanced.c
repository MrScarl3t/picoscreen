/*
 * Purpose: Lazy, paginated editor for advanced performance and tuning settings.
 * Ownership: Modal and controls belong to the LVGL parent tree.
 * Threading: Single UI thread; configuration IO is delegated to the app.
 * Lifetime: One editor at a time; static registry metadata lives for the process.
 * Related: ps_dev.c, ps_ui_config.c, config/settings.def.
 */
#include "ui/screens/ps_dev_int.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config/ps_settings.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_modal.h"
#include "ui/screens/ps_modals.h"

#if !PS_OEM_LOCK_DEV
typedef struct {
    const char *key;
    ps_tr_key label;
    ps_setting_id setting;
    uint8_t group;
    int32_t step;
} advanced_entry;

#define SETTING(group, key, label, setting, step) \
    { key, PS_TR_##label, PS_SET_##setting, group, step }
#define MODULE(key, label) \
    { "modules." key, PS_TR_##label, PS_SET_COUNT, 2, 1 }
static const advanced_entry k_entries[] = {
    SETTING(0, "theme.motion_speed", motion_speed, MOTION_SPEED, 10),
    SETTING(0, "features.bed_mesh_3d", dev_mesh_3d, BED_MESH_3D, 1),
    SETTING(0, "features.low_power_poll", dev_low_poll, LOW_POWER_POLL, 1),
    SETTING(0, "features.gcode_preview", dev_gcode_preview, GCODE_PREVIEW, 1),
    SETTING(0, "features.host_stats", dev_host_stats, HOST_STATS, 1),
    SETTING(0, "features.print_history", dev_print_history, PRINT_HISTORY, 1),
    SETTING(0, "features.console_history", dev_console_history, CONSOLE_HISTORY, 1),
    SETTING(0, "features.screensaver", dev_screensaver, SCREENSAVER, 1),
    SETTING(0, "ui.touch_beep", dev_touch_beep, TOUCH_BEEP, 1),
    SETTING(0, "ui.log_level", log_verbosity, LOG_LEVEL, 1),
    SETTING(0, "connection.auto_reconnect", dev_auto_reconnect, AUTO_RECONNECT, 1),
    SETTING(0, "connection.network_timeout", dev_network_timeout, NETWORK_TIMEOUT, 1),
    SETTING(0, "display.dim_level", dev_dim_level, DIM_LEVEL, 5),
    SETTING(1, "home.light_count", dev_light_count, LIGHT_COUNT, 1),
    SETTING(1, "features.active_sheet", dev_active_sheet, ACTIVE_SHEET, 1),
    SETTING(1, "features.sheet_offset_0", dev_sheet_0, SHEET_OFFSET_0, 5),
    SETTING(1, "features.sheet_offset_1", dev_sheet_1, SHEET_OFFSET_1, 5),
    SETTING(1, "features.sheet_offset_2", dev_sheet_2, SHEET_OFFSET_2, 5),
    SETTING(1, "features.sheet_offset_3", dev_sheet_3, SHEET_OFFSET_3, 5),
    SETTING(1, "ui.touch_lock_hold_ms", touch_lock_hold, TOUCH_LOCK_HOLD_MS, 100),
    SETTING(1, "ui.fault_attention", fault_attention, FAULT_ATTENTION, 1),
    SETTING(1, "maintenance.carbon_filter_hours", dev_carbon_hours, MAINT_CARBON_H, 1),
    SETTING(1, "maintenance.nozzle_inspection_hours", dev_nozzle_hours, MAINT_NOZZLE_H, 1),
    SETTING(1, "maintenance.motion_lubrication_hours", dev_lube_hours, MAINT_LUBE_H, 1),
    MODULE("camera", camera),
    MODULE("spoolman", dev_spoolman),
    MODULE("timelapse", dev_timelapse),
    MODULE("mmu", mmu_settings),
    MODULE("mesh", bed_mesh),
    MODULE("input_shaper", input_shaper),
    MODULE("job_queue", job_queue),
    MODULE("history", history),
};
#undef SETTING
#undef MODULE

static lv_obj_t *s_dialog, *s_editor, *s_stepper;
static uint32_t s_index;
static uint8_t s_group;
static bool s_render_pending;

static bool eligible(uint32_t index) {
    return k_entries[index].group == s_group && ps_policy_setting_key_allowed(k_entries[index].key);
}

static bool seek(int32_t direction) {
    uint32_t count = (uint32_t)(sizeof(k_entries) / sizeof(k_entries[0]));
    for (uint32_t i = 0; i < count; i++) {
        s_index = (s_index + count + direction) % count;
        if (eligible(s_index))
            return true;
    }
    return false;
}

static void render_editor(void);

static void render_async(void *unused) {
    (void)unused;
    s_render_pending = false;
    if (s_dialog && s_editor)
        render_editor();
}

static void schedule_render(void) {
    if (s_render_pending)
        return;
    s_render_pending = lv_async_call(render_async, NULL) == LV_RESULT_OK;
}

static void change_page(lv_event_t *event) {
    if (seek((int32_t)(intptr_t)lv_event_get_user_data(event)))
        schedule_render();
}

static void change_group(lv_event_t *event) {
    s_group = (uint8_t)(uintptr_t)lv_event_get_user_data(event);
    s_index = (uint32_t)(sizeof(k_entries) / sizeof(k_entries[0])) - 1u;
    (void)seek(1);
    schedule_render();
}

static void apply_value(lv_event_t *event) {
    const advanced_entry *entry = &k_entries[s_index];
    const ps_setting_meta *meta = ps_setting_meta_at(entry->setting);
    char text[24];
    if (!meta || meta->type == PS_SETTING_BOOL) {
        bool value = (uintptr_t)lv_event_get_user_data(event) != 0;
        snprintf(text, sizeof(text), "%s", value ? "true" : "false");
    } else {
        snprintf(text, sizeof(text), "%ld", (long)m3e_stepper_get_value(s_stepper));
    }
    bool ok = ps_policy_allow_dev_mode() && ps_policy_allow_config_ui() &&
              ps_ui_cfg_set(entry->key, text);
    ps_ui_toast_show(ok ? PS_UI_TR(applies_saves) : PS_UI_TR(dev_write_failed), 2200, !ok);
    if (s_dialog)
        schedule_render();
}

static void render_editor(void) {
    lv_obj_clean(s_editor);
    s_stepper = NULL;
    if (!eligible(s_index)) {
        ps_dev_note(s_editor, PS_UI_TR(locked_controls));
        return;
    }
    const advanced_entry *entry = &k_entries[s_index];
    ps_dev_heading(s_editor, ps_tr(entry->label, ps_ui_model_get()->language));
    ps_dev_note(s_editor, entry->key);
    char value[PS_SETTING_STRING_MAX];
    if (!ps_ui_cfg_get(entry->key, value, sizeof(value))) {
        ps_dev_note(s_editor, PS_UI_TR(dev_cfg_unavailable));
        return;
    }
    const ps_setting_meta *meta = ps_setting_meta_at(entry->setting);
    if (!meta || meta->type == PS_SETTING_BOOL) {
        const char *const labels[] = {PS_UI_TR(off), PS_UI_TR(on)};
        lv_obj_t *seg = ps_ui_segment(s_editor, labels, 2, strcmp(value, "true") == 0, apply_value);
        ps_ui_segment_fill(seg);
    } else {
        s_stepper = m3e_stepper_create(s_editor, meta->minimum, meta->maximum,
                                       (int32_t)strtol(value, NULL, 10));
        if (s_stepper) {
            m3e_stepper_set_step(s_stepper, entry->step);
            ps_sys_action(s_editor, PS_UI_TR(apply), apply_value, NULL, M3E_BUTTON_FILLED);
        }
    }
    ps_modal_finish(s_dialog);
}

static void close_editor(lv_event_t *event) {
    (void)event;
    if (s_dialog)
        m3e_modal_close(s_dialog);
}

static void delete_editor(lv_event_t *event) {
    (void)event;
    if (s_render_pending)
        lv_async_call_cancel(render_async, NULL);
    s_render_pending = false;
    s_dialog = s_editor = s_stepper = NULL;
}

static void open_advanced(lv_event_t *event) {
    (void)event;
    if (s_dialog || !ps_policy_allow_dev_mode() || !ps_policy_allow_config_ui())
        return;
    s_dialog = ps_modal_open(ps_ui_layer(), PS_UI_TR(dev_advanced));
    if (!s_dialog)
        return;
    lv_obj_add_event_cb(s_dialog, delete_editor, LV_EVENT_DELETE, NULL);
    lv_obj_t *body = m3e_modal_body(s_dialog);
    const char *const groups[] = {PS_UI_TR(dev_profile), PS_UI_TR(dev_tuning),
                                  PS_UI_TR(dev_modules)};
    lv_obj_t *tabs = ps_ui_segment(body, groups, 3, 0, change_group);
    ps_ui_segment_fill(tabs);
    lv_obj_t *pager = ps_ui_row(body);
    lv_obj_set_width(pager, LV_PCT(100));
    ps_sys_action(pager, LV_SYMBOL_LEFT, change_page, (void *)(intptr_t)-1, M3E_BUTTON_TONAL);
    ps_sys_action(pager, LV_SYMBOL_RIGHT, change_page, (void *)(intptr_t)1, M3E_BUTTON_TONAL);
    s_editor = ps_ui_col(body);
    lv_obj_set_width(s_editor, LV_PCT(100));
    s_group = 0;
    s_index = (uint32_t)(sizeof(k_entries) / sizeof(k_entries[0])) - 1u;
    (void)seek(1);
    lv_obj_t *close = ps_modal_footer_button(s_dialog, PS_UI_TR(close), M3E_BUTTON_TEXT);
    if (close)
        lv_obj_add_event_cb(close, close_editor, LV_EVENT_CLICKED, NULL);
    render_editor();
    ps_modal_finish(s_dialog);
}

void ps_dev_build_advanced(lv_obj_t *root) {
    if (!ps_policy_allow_dev_mode() || !ps_policy_allow_config_ui())
        return;
    ps_card_parts card = ps_dev_card_new(root);
    ps_dev_heading(card.body, PS_UI_TR(dev_advanced));
    ps_sys_action(card.body, PS_UI_TR(settings), open_advanced, NULL, M3E_BUTTON_TONAL);
}
#else
void ps_dev_build_advanced(lv_obj_t *root) {
    (void)root;
}
#endif

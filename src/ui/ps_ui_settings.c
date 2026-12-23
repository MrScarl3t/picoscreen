#include "config/ps_policy.h"
#include "ui/ps_subjects.h"
#include "ui/ps_ui_events.h"
#include "ui/ps_ui_internal.h"
#include "ui/ps_ui_policy.h"

static void rebuild_async(void *unused) {
    (void)unused;
    ps_ui_rebuild();
}

static int32_t clamp(int32_t value, int32_t minimum, int32_t maximum) {
    return value < minimum ? minimum : value > maximum ? maximum : value;
}

static bool apply_display_setting(ps_ui_setting_kind kind, int32_t *input) {
    int32_t value = *input;
    switch (kind) {
    case PS_UI_SETTING_BACKLIGHT:
        value = clamp(value, 0, 100);
        s_model.backlight = value;
        break;
    case PS_UI_SETTING_ROTATION:
        if (value != 0 && value != 90 && value != 180 && value != 270)
            return false;
        s_model.rotation = value;
        break;
    case PS_UI_SETTING_SCREEN_DIAGONAL:
        if (value != 0 && value != 35 && value != 43 && value != 50 && value != 70)
            return false;
        s_model.screen_diagonal_tenths = value;
        if (ps_ui_apply_scale(&s_model)) {
            ps_ui_refresh_styles();
            lv_async_call(rebuild_async, NULL);
        }
        break;
    case PS_UI_SETTING_AUTO_SLEEP:
        value = clamp(value, 0, 3600);
        s_model.auto_sleep = value;
        break;
    case PS_UI_SETTING_MOTION_LEVEL:
        value = clamp(value, 0, 2);
        s_model.motion_level = value;
        ps_ui_apply_motion(&s_model);
        break;
    case PS_UI_SETTING_FONT:
        value = clamp(value, 0, 4);
        if (s_model.font != value) {
            s_model.font = value;
            ps_ui_apply_font_family(&s_model);
            lv_async_call(rebuild_async, NULL);
        }
        break;
    case PS_UI_SETTING_MOTION_SPEED:
        value = clamp(value, 50, 200);
        s_model.motion_speed = value;
        ps_ui_apply_motion(&s_model);
        break;
    case PS_UI_SETTING_SLEEP_DURING_PRINT:
        value = value ? 1 : 0;
        s_model.sleep_during_print = value != 0;
        break;
    case PS_UI_SETTING_AMBIENT_MODE:
        value = clamp(value, 0, 2);
        s_model.ambient_mode = value;
        break;
    case PS_UI_SETTING_AMBIENT_BRIGHTNESS:
        value = clamp(value, 10, 100);
        s_model.ambient_brightness = value;
        break;
    case PS_UI_SETTING_AMBIENT_CONTENT:
        value = clamp(value, 0, 1);
        s_model.ambient_content = value;
        break;
    case PS_UI_SETTING_AMBIENT_PIXEL_SHIFT:
        value = value ? 1 : 0;
        s_model.ambient_pixel_shift = value != 0;
        break;
    case PS_UI_SETTING_ESTOP_MODE:
        value = clamp(value, 0, 2);
        s_model.estop_mode = value;
        break;
    default:
        return false;
    }
    *input = value;
    return true;
}

static bool apply_interface_setting(ps_ui_setting_kind kind, int32_t *input) {
    int32_t value = *input;
    switch (kind) {
    case PS_UI_SETTING_FIRST_RUN_COMPLETE:
        value = value ? 1 : 0;
        s_model.first_run_complete = value != 0;
        break;
#if !PS_OEM_LOCK_DEV
    case PS_UI_SETTING_DEV_MODE:
        value = value ? 1 : 0;
        s_model.dev_mode = value != 0;
        break;
#endif
    case PS_UI_SETTING_PROFILE:
        value = clamp(value, 0, 3);
        s_model.profile = value;
        break;
    case PS_UI_SETTING_SHOW_GRAPH:
        value = value ? 1 : 0;
        s_model.show_graph = value != 0;
        break;
    case PS_UI_SETTING_OVERVIEW_MODE:
        value = clamp(value, 0, 3);
        s_model.overview_mode = value;
        break;
    case PS_UI_SETTING_GRAPH_HISTORY_PTS:
        value = clamp(value, 10, 600);
        s_model.graph_history_pts = value;
        break;
    case PS_UI_SETTING_THUMBNAILS:
        value = value ? 1 : 0;
        s_model.thumbnails = value != 0;
        break;
    case PS_UI_SETTING_CONSOLE_DIRECTION:
        value = clamp(value, PS_CONSOLE_TOP_TO_BOTTOM, PS_CONSOLE_BOTTOM_TO_TOP);
        s_model.console_direction = (ps_console_direction)value;
        ps_subjects_publish_console(&s_model);
        break;
    case PS_UI_SETTING_FILE_LAYOUT:
        value = clamp(value, 0, 3);
        s_model.file_layout = (uint8_t)value;
        break;
    case PS_UI_SETTING_ANIMATIONS:
        value = value ? 1 : 0;
        s_model.animations = value != 0;
        break;
    case PS_UI_SETTING_POLL_RATE_HZ:
        value = clamp(value, 1, 30);
        s_model.poll_rate_hz = value;
        break;
    case PS_UI_SETTING_CHANGED_ONLY:
        value = value ? 1 : 0;
        s_model.changed_only = value != 0;
        break;
    case PS_UI_SETTING_CONSOLE_LIMIT:
        value = clamp(value, 0, 1000);
        s_model.console_limit = value;
        break;
    case PS_UI_SETTING_DEBUG_OVERLAY:
        value = value ? 1 : 0;
        s_model.debug_overlay = value != 0;
        break;
    case PS_UI_SETTING_TOUCH_TARGETS:
        value = value ? 1 : 0;
        s_model.touch_targets = value != 0;
        break;
    case PS_UI_SETTING_TOUCH_LOCK_HOLD:
        value = clamp(value, 100, 5000);
        s_model.touch_lock_hold_ms = value;
        break;
    default:
        return false;
    }
    *input = value;
    return true;
}

static bool apply_device_setting(ps_ui_setting_kind kind, int32_t *input) {
    int32_t value = *input;
    switch (kind) {
    case PS_UI_SETTING_ACTIVE_SHEET:
        value = clamp(value, 0, 3);
        s_model.active_sheet = value;
        break;
    case PS_UI_SETTING_SHEET_OFFSET_0:
    case PS_UI_SETTING_SHEET_OFFSET_1:
    case PS_UI_SETTING_SHEET_OFFSET_2:
    case PS_UI_SETTING_SHEET_OFFSET_3: {
        int32_t index = (int32_t)(kind - PS_UI_SETTING_SHEET_OFFSET_0);
        value = clamp(value, -5000, 5000);
        s_model.sheet_offsets_milli[index] = value;
        break;
    }
    case PS_UI_SETTING_MPC_FAN_BREAKPOINTS:
        value = clamp(value, 0, 7);
        s_model.mpc_fan_breakpoints = value;
        break;
    case PS_UI_SETTING_MPC_AMBIENT_SENSOR:
        value = value ? 1 : 0;
        s_model.mpc_ambient_sensor = value != 0;
        break;
    case PS_UI_SETTING_FAULT_ATTENTION:
        value = clamp(value, 0, 3);
        s_model.fault_attention = value;
        break;
    case PS_UI_SETTING_LOG_LEVEL:
        value = clamp(value, 0, 4);
        s_model.log_level = value;
        break;
    case PS_UI_SETTING_LANGUAGE:
        value = clamp(value, 0, 4);
        s_model.language = value;
        break;
    case PS_UI_SETTING_AUTO_RECONNECT:
        value = value ? 1 : 0;
        s_model.auto_reconnect = value != 0;
        break;
    case PS_UI_SETTING_RETRY_DELAY:
        value = clamp(value, 1, 120);
        s_model.network_timeout = value;
        break;
    case PS_UI_SETTING_MARK_SERVICED:
        value = clamp(value, 0, 2);
        if (value == 0)
            s_model.maint_carbon_h = 0;
        else if (value == 1)
            s_model.maint_nozzle_h = 0;
        else
            s_model.maint_lube_h = 0;
        break;
    case PS_UI_SETTING_ACK_EVENTS:
        ps_ui_events_acknowledge_all();
        break;
    case PS_UI_SETTING_USB_REFRESH:
    case PS_UI_SETTING_RECONNECT:
    case PS_UI_SETTING_EXPORT_CONFIG:
    case PS_UI_SETTING_RESTORE_CONFIG:
    case PS_UI_SETTING_RESET_CONFIG:
        break;
    default:
        return false;
    }
    *input = value;
    return true;
}

void ps_ui_notify_setting(ps_ui_setting_kind kind, int32_t value) {
    const char *policy_key = ps_ui_setting_policy_key(kind);
    if (policy_key != NULL && !ps_policy_setting_key_allowed(policy_key))
        return;
    if (kind == PS_UI_SETTING_DEV_MODE && !ps_policy_allow_dev_mode())
        return;
    if ((kind == PS_UI_SETTING_EXPORT_CONFIG || kind == PS_UI_SETTING_RESTORE_CONFIG ||
         kind == PS_UI_SETTING_RESET_CONFIG) &&
        !ps_policy_allow_config_ui())
        return;
    if (kind == PS_UI_SETTING_MARK_SERVICED) {
        int32_t which = value < 0 ? 0 : (value > 2 ? 2 : value);
        const char *key = which == 0   ? "maintenance.carbon_filter_hours"
                          : which == 1 ? "maintenance.nozzle_inspection_hours"
                                       : "maintenance.motion_lubrication_hours";
        if (!ps_policy_setting_key_allowed(key))
            return;
    }
    if (!apply_display_setting(kind, &value) && !apply_interface_setting(kind, &value) &&
        !apply_device_setting(kind, &value))
        return;
    if (s_setting_observer != NULL)
        s_setting_observer(kind, value, s_setting_user);
}

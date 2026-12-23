/*
 * Purpose: Maps UI setting notify kinds to settings.def keys for policy checks.
 * Ownership: Pure static inline mapping; no state or allocation.
 * Threading: Safe from the single UI/app thread; results are string literals.
 * Lifetime: Returned pointers are static strings or NULL.
 * Related: ui/ps_ui.h, config/ps_policy.h, config/settings.def.
 */
#ifndef PS_UI_POLICY_H
#define PS_UI_POLICY_H

#include "ui/ps_ui.h"

static inline const char *ps_ui_setting_policy_key(ps_ui_setting_kind kind) {
    switch (kind) {
    case PS_UI_SETTING_BACKLIGHT:
        return "display.backlight";
    case PS_UI_SETTING_ROTATION:
        return "ui.display_rotate";
    case PS_UI_SETTING_AUTO_SLEEP:
        return "display.auto_sleep";
    case PS_UI_SETTING_MOTION_LEVEL:
        return "theme.motion_level";
    case PS_UI_SETTING_FONT:
        return "theme.font";
    case PS_UI_SETTING_MOTION_SPEED:
        return "theme.motion_speed";
    case PS_UI_SETTING_SLEEP_DURING_PRINT:
        return "display.sleep_during_print";
    case PS_UI_SETTING_AMBIENT_MODE:
        return "display.ambient_mode";
    case PS_UI_SETTING_AMBIENT_BRIGHTNESS:
        return "display.ambient_brightness";
    case PS_UI_SETTING_AMBIENT_CONTENT:
        return "display.ambient_content";
    case PS_UI_SETTING_AMBIENT_PIXEL_SHIFT:
        return "display.ambient_pixel_shift";
    case PS_UI_SETTING_ESTOP_MODE:
        return "ui.estop_mode";
    case PS_UI_SETTING_TOUCH_LOCK_HOLD:
        return "ui.touch_lock_hold_ms";
    case PS_UI_SETTING_FAULT_ATTENTION:
        return "ui.fault_attention";
    case PS_UI_SETTING_LOG_LEVEL:
        return "ui.log_level";
    case PS_UI_SETTING_LANGUAGE:
        return "ui.language";
    case PS_UI_SETTING_AUTO_RECONNECT:
        return "connection.auto_reconnect";
    case PS_UI_SETTING_RETRY_DELAY:
        return "connection.network_timeout";
    case PS_UI_SETTING_FIRST_RUN_COMPLETE:
        return "ui.first_run_complete";
    case PS_UI_SETTING_DEV_MODE:
        return "ui.dev";
    case PS_UI_SETTING_PROFILE:
        return "ui.profile";
    case PS_UI_SETTING_SHOW_GRAPH:
        return "home.show_graph";
    case PS_UI_SETTING_OVERVIEW_MODE:
        return "home.overview_mode";
    case PS_UI_SETTING_GRAPH_HISTORY_PTS:
        return "home.graph_history_pts";
    case PS_UI_SETTING_THUMBNAILS:
        return "features.thumbnails";
    case PS_UI_SETTING_ANIMATIONS:
        return "ui.animations";
    case PS_UI_SETTING_POLL_RATE_HZ:
        return "features.poll_rate_hz";
    case PS_UI_SETTING_CHANGED_ONLY:
        return "performance.changed_only";
    case PS_UI_SETTING_CONSOLE_LIMIT:
        return "performance.console_limit";
    case PS_UI_SETTING_DEBUG_OVERLAY:
        return "performance.debug_overlay";
    case PS_UI_SETTING_TOUCH_TARGETS:
        return "performance.touch_targets";
    case PS_UI_SETTING_ACTIVE_SHEET:
        return "features.active_sheet";
    case PS_UI_SETTING_SHEET_OFFSET_0:
        return "features.sheet_offset_0";
    case PS_UI_SETTING_SHEET_OFFSET_1:
        return "features.sheet_offset_1";
    case PS_UI_SETTING_SHEET_OFFSET_2:
        return "features.sheet_offset_2";
    case PS_UI_SETTING_SHEET_OFFSET_3:
        return "features.sheet_offset_3";
    case PS_UI_SETTING_MPC_FAN_BREAKPOINTS:
        return "features.mpc_fan_breakpoints";
    case PS_UI_SETTING_MPC_AMBIENT_SENSOR:
        return "features.mpc_ambient_sensor";
    case PS_UI_SETTING_CONSOLE_DIRECTION:
        return "ui.console_direction";
    case PS_UI_SETTING_FILE_LAYOUT:
        return "ui.file_layout";
    case PS_UI_SETTING_SCREEN_DIAGONAL:
        return "display.screen_diagonal_in";
    default:
        return NULL;
    }
}

#endif /* PS_UI_POLICY_H */

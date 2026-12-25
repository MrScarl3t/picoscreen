/*
 * Purpose: Implements the UI facade, model copy, layout load, and screen switching.
 * Ownership: Owns one model copy and the loaded layout; widgets belong to LVGL.
 * Threading: Single UI thread only.
 * Lifetime: Static storage; rebuilds delete and recreate children.
 * Related: ui/ps_ui.h, ui/ps_shell.c, layout/ps_layout.h
 */
#include "ui/ps_ui_internal.h"
#include "ui/screens/ps_modal_camera.h"

#include <stdio.h>
#include <string.h>

#include "config/ps_policy.h"
#include "core/ps_budget.h"
#include "ui/ps_overlays.h"
#include "ui/ps_shell.h"
#include "ui/ps_shell_banners.h"
#include "ui/ps_subjects.h"
#include "ui/ps_ui_compare.h"
#include "ui/ps_ui_config_internal.h"
#include "ui/ps_ui_events.h"
#include "ui/ps_ui_history.h"
#include "ui/ps_ui_m3.h"
#include "ui/ps_ui_model_defaults.h"
#include "ui/ps_ui_model_reset.h"
#include "ui/ps_ui_policy.h"
#include "ui/ps_ui_util.h"
#include "ui/ps_usb_banner.h"
#include "ui/screens/ps_system_pages.h"
#include "ui/widgets/ps_ui_widgets.h"

static ps_layout s_layout;
static char s_layout_path[160] = PS_LAYOUT_DEFAULT_PATH;
ps_ui_theme_observer s_theme_observer;
void *s_theme_user;
ps_ui_setting_observer s_setting_observer;
void *s_setting_user;
ps_ui_action_observer s_action_observer;
void *s_action_user;
ps_ui_cfg_preview_cb s_cfg_preview_cb;
void *s_cfg_preview_user;
ps_ui_cfg_get_cb s_cfg_get_cb;
ps_ui_cfg_set_cb s_cfg_set_cb;
void *s_cfg_io_user;
ps_ui_cfg_reset_cb s_cfg_reset_cb;
void *s_cfg_reset_user;
static bool s_built_dev_mode;
static bool s_usb_prev;
static bool s_resize_pending;
static lv_display_t *s_resize_display;
void ps_home_graph_tick(void) __attribute__((weak));
void ps_home_graph_tick(void) {}

static void rebuild(void);

static void resize_rebuild_async(void *user) {
    (void)user;
    s_resize_pending = false;
    lv_display_t *display = lv_display_get_default();
    if (!ps_ui_parent || !display || ps_ui_parent != lv_screen_active())
        return;
    rebuild();
}

static void display_resolution_cb(lv_event_t *event) {
    (void)event;
    if (s_resize_pending)
        return;
    s_resize_pending = true;
    lv_async_call(resize_rebuild_async, NULL);
}

static void display_delete_cb(lv_event_t *event) {
    if (lv_event_get_user_data(event) == &s_resize_display)
        s_resize_display = NULL;
}

static void shell_selected(int32_t selected) {
    /* A re-tap returns to the tab root; switching tabs preserves their scroll. */
    if (selected >= 0 && selected == s_model.active_screen)
        ps_ui_tab_root(selected);
    else
        ps_ui_show_screen(selected);
}

static void rebuild(void) {
    if (!ps_ui_parent)
        return;
    s_model.active_screen = ps_ui_allowed_screen(s_model.active_screen);
    ps_ui_nav_prepare_rebuild();
    ps_usb_banner_detach();
    lv_obj_clean(ps_ui_parent);
    ps_ui_context.bp = ps_ui_resolve_breakpoint();
    ps_shell_build(ps_ui_parent, &s_model, ps_ui_context.bp, shell_selected);
    s_built_dev_mode = s_model.dev_mode;
    ps_ui_show_screen(s_model.active_screen);
    ps_shell_banners_update(&s_model);
    ps_usb_banner_attach();
    ps_overlays_update(&s_model);
}

void ps_ui_set_layout_path(const char *path) {
    if (path == NULL || path[0] == '\0') {
        path = PS_LAYOUT_DEFAULT_PATH;
    }
    snprintf(s_layout_path, sizeof(s_layout_path), "%s", path);
}

/* Model reset helpers live in ps_ui_model_defaults.c. */
void ps_ui_init(void) {
    ps_system_network_reset();
    ps_ui_set_display_dark(false);
    ps_ui_set_panel_diagonal(0);
    ps_subjects_init();
    ps_ui_m3_motion_set_speed(100);
    const ps_tier_budget *tier = ps_tier_current();
    if (tier) {
        if (tier->motion == PS_MOTION_OFF)
            ps_ui_m3_motion_set_mode(PS_UI_M3_MOTION_OFF);
        else if (tier->motion == PS_MOTION_ESSENTIAL)
            ps_ui_m3_motion_set_mode(PS_UI_M3_MOTION_ESSENTIAL);
        else
            ps_ui_m3_motion_set_mode(PS_UI_M3_MOTION_EXPRESSIVE);
    }
    ps_ui_model_defaults_reset(&s_model);
    ps_ui_nav_init_memory();
    s_usb_prev = false;
    ps_ui_m3_tokens_set_font_family(PS_UI_M3_FONT_SANS);
    ps_layout_load(&s_layout, s_layout_path);
    ps_ui_context.layout = &s_layout;
    ps_ui_context.model = &s_model;
}

static void apply_model(bool shell_reflow, bool page_reflow);

void ps_ui_build(lv_obj_t *parent, const ps_ui_model *model) {
    ps_ui_parent = parent;
    const ps_tier_budget *tier = ps_tier_current();
    lv_display_t *display = parent ? lv_obj_get_display(parent) : lv_display_get_default();
    lv_timer_t *refresh = display ? lv_display_get_refr_timer(display) : NULL;
    uint32_t period = tier && tier->tier < PS_TIER_BALANCED ? 33U : 16U;
    if (refresh)
        lv_timer_set_period(refresh, period);
    lv_timer_t *animation = lv_anim_get_timer();
    if (animation)
        lv_timer_set_period(animation, period);
    if (display && display != s_resize_display) {
        s_resize_display = display;
        lv_display_add_event_cb(display, display_resolution_cb, LV_EVENT_RESOLUTION_CHANGED, NULL);
        lv_display_add_event_cb(display, display_delete_cb, LV_EVENT_DELETE, &s_resize_display);
    }
    ps_ui_nav_clear_rendered();
    if (model)
        s_model = *model;
    s_model.dev_mode = ps_ui_effective_dev_mode(s_model.dev_mode);
    s_model.active_screen = ps_ui_allowed_screen(s_model.active_screen);
    ps_ui_events_observe(&s_model);
    ps_ui_m3_tokens_init(s_model.seed ? s_model.seed : PS_UI_DEFAULT_SEED, s_model.theme);
    ps_ui_m3_init(display ? display : lv_display_get_default());
    (void)ps_ui_apply_scale(&s_model);
    ps_ui_apply_font_family(&s_model);
    ps_ui_apply_motion(&s_model);
    lv_obj_t *screen = lv_screen_active();
    if (parent) {
        lv_obj_remove_local_style_prop(parent, LV_STYLE_BG_COLOR, 0);
        lv_obj_remove_local_style_prop(parent, LV_STYLE_BG_OPA, 0);
        ps_ui_m3_style_apply_fill(parent, PS_UI_M3_ROLE_SURFACE);
    }
    if (screen && screen != parent) {
        lv_obj_remove_local_style_prop(screen, LV_STYLE_BG_COLOR, 0);
        lv_obj_remove_local_style_prop(screen, LV_STYLE_BG_OPA, 0);
        ps_ui_m3_style_apply_fill(screen, PS_UI_M3_ROLE_SURFACE);
    }
    ps_ui_top_layer = lv_layer_top();
    ps_overlays_attach(ps_ui_top_layer);
    ps_usb_banner_reset();
    s_usb_prev = s_model.usb_present;
    ps_ui_refresh_styles();
    ps_ui_nav_start_build();
    apply_model(true, false);
}

void ps_ui_set_model(const ps_ui_model *model) {
    if (!model)
        return;
    int32_t active = s_model.active_screen;
    bool theme_changed = model->theme != s_model.theme;
    bool seed_changed = model->seed != s_model.seed;
    bool font_changed = model->font != s_model.font;
    bool effective_dev = ps_ui_effective_dev_mode(model->dev_mode);
    bool dev_changed = effective_dev != s_model.dev_mode || effective_dev != s_built_dev_mode;
    bool shell_reflow = theme_changed || seed_changed || font_changed || dev_changed ||
                        model->language != s_model.language;
    bool page_reflow = ps_ui_history_take_reset_pending() ||
                       model->caps.flags != s_model.caps.flags ||
                       model->firmware != s_model.firmware ||
                       model->toolheads != s_model.toolheads || model->modules != s_model.modules;
    bool console_commands_changed =
        active == PS_SCREEN_ID_console && (model->caps.object_count != s_model.caps.object_count ||
                                           memcmp(model->caps.objects, s_model.caps.objects,
                                                  LV_MIN(model->caps.object_count, PS_MAX_OBJECTS) *
                                                      sizeof(model->caps.objects[0])) != 0);
    if (active == PS_SCREEN_ID_console)
        page_reflow =
            page_reflow ||
            (console_commands_changed && ps_ui_screen_subtab(PS_SCREEN_ID_console) == 3) ||
            model->link_stale != s_model.link_stale ||
            model->control_enabled != s_model.control_enabled;
    if (active == PS_SCREEN_ID_home || active == PS_SCREEN_ID_print)
        page_reflow =
            page_reflow || model->snap.state != s_model.snap.state || ps_ui_files_differ(model);
    if (active == PS_SCREEN_ID_home)
        page_reflow =
            page_reflow || ps_modal_camera_available(model) != ps_modal_camera_available(&s_model);
    if (active == PS_SCREEN_ID_print)
        page_reflow = page_reflow || model->link_state != s_model.link_state ||
                      model->link_stale != s_model.link_stale ||
                      model->control_enabled != s_model.control_enabled;
    if (active == PS_SCREEN_ID_print && ps_print_state_is_active(model->snap.state))
        page_reflow = page_reflow || model->animations != s_model.animations ||
                      model->motion_level != s_model.motion_level ||
                      strcmp(model->current_thumbnail, s_model.current_thumbnail) != 0;
#if PS_TIER_ID >= 3
    if (active == PS_SCREEN_ID_system && (ps_system_section_current() == PS_SYS_UPDATES ||
                                          ps_system_section_current() == PS_SYS_RELIABILITY))
        page_reflow = page_reflow || model->link_state != s_model.link_state ||
                      model->link_stale != s_model.link_stale ||
                      model->control_enabled != s_model.control_enabled ||
                      model->snap.state != s_model.snap.state;
#endif
    s_model = *model;
    s_model.dev_mode = effective_dev;
    active = ps_ui_allowed_screen(active);
    page_reflow = page_reflow || active != ps_ui_rendered_screen();
    s_model.active_screen = active;
    ps_ui_events_observe(&s_model);
    if (theme_changed || seed_changed) {
        ps_ui_m3_tokens_retheme(s_model.seed ? s_model.seed : PS_UI_DEFAULT_SEED, s_model.theme);
        ps_ui_refresh_styles();
    }
    if (ps_ui_apply_scale(&s_model)) {
        ps_ui_refresh_styles();
        shell_reflow = true;
    }
    if (font_changed)
        ps_ui_apply_font_family(&s_model);
    ps_ui_apply_motion(&s_model);
    apply_model(shell_reflow, page_reflow);
    if (console_commands_changed)
        lv_subject_notify(ps_subj_console_commands);
}

static void apply_model(bool shell_reflow, bool page_reflow) {
    ps_ui_context.guard.caps = s_model.caps.flags;
    ps_ui_context.guard.toolheads = s_model.toolheads ? s_model.toolheads : 1;
    ps_ui_context.guard.firmware = s_model.firmware;
    ps_ui_history_push(&s_model);
    ps_subjects_update(&s_model);
    if (shell_reflow)
        rebuild();
    else {
        ps_shell_banners_update(&s_model);
        ps_overlays_update(&s_model);
    }
    ps_shell_sync_model(&s_model);
    if (s_usb_prev != s_model.usb_present) {
        s_usb_prev = s_model.usb_present;
        ps_usb_banner_update(s_model.usb_present);
    }
    if (!shell_reflow && page_reflow)
        ps_ui_refresh_screen();
    ps_home_graph_tick();
}

void ps_ui_apply(void) {
    apply_model(false, false);
}

void ps_ui_rebuild(void) {
    rebuild();
}

bool ps_ui_request_action(ps_ui_action action, int32_t arg) {
    if (action == PS_UI_ACTION_EXPORT_SETTINGS || action == PS_UI_ACTION_IMPORT_SETTINGS ||
        action == PS_UI_ACTION_RESET_SETTINGS) {
        if (!ps_policy_allow_config_ui())
            return false;
    } else if (action == PS_UI_ACTION_OPEN_SETUP_WIZARD) {
        if (!ps_policy_allow_wizard())
            return false;
    } else if (action == PS_UI_ACTION_PRINTER_SWITCH) {
        if (!ps_policy_allow_printers_edit())
            return false;
    }
    if (s_action_observer == NULL)
        return false;
    return s_action_observer(action, arg, s_action_user);
}

void ps_ui_theme_toggle(void) {
    if (!ps_policy_setting_key_allowed("theme.theme_mode"))
        return;
    s_model.theme = s_model.theme == PS_UI_M3_MODE_DARK ? PS_UI_M3_MODE_LIGHT : PS_UI_M3_MODE_DARK;
    ps_ui_m3_tokens_retheme(s_model.seed ? s_model.seed : PS_UI_DEFAULT_SEED, s_model.theme);
    ps_ui_refresh_styles();
    lv_subject_set_int(ps_subj_theme, (int32_t)s_model.theme);
    if (s_theme_observer != NULL)
        s_theme_observer(s_model.theme, s_model.seed ? s_model.seed : PS_UI_DEFAULT_SEED,
                         s_theme_user);
    ps_ui_rebuild();
}

void ps_ui_set_seed(uint32_t seed) {
    if (!ps_policy_setting_key_allowed("theme.seed_color"))
        return;
    s_model.seed = seed ? seed : PS_UI_DEFAULT_SEED;
    ps_ui_m3_tokens_retheme(s_model.seed, s_model.theme);
    ps_ui_refresh_styles();
    if (s_theme_observer != NULL)
        s_theme_observer(s_model.theme, s_model.seed, s_theme_user);
    ps_ui_rebuild();
}

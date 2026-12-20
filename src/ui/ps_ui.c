/*
 * Purpose: Implements the UI facade, model copy, layout load, and screen switching.
 * Ownership: Owns one model copy and the loaded layout; widgets belong to LVGL.
 * Threading: Single UI thread only.
 * Lifetime: Static storage; rebuilds delete and recreate children.
 * Related: ui/ps_ui.h, ui/ps_shell.c, layout/ps_layout.h
 */
#include "ui/ps_ui.h"

#include <stdio.h>
#include <string.h>

#include "config/ps_policy.h"
#include "core/ps_budget.h"
#include "m3e/m3e_motion.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_overlays.h"
#include "ui/ps_shell.h"
#include "ui/ps_subjects.h"
#include "ui/ps_ui_config_internal.h"
#include "ui/ps_ui_events.h"
#include "ui/ps_ui_model_defaults.h"
#include "ui/ps_ui_model_reset.h"
#include "ui/ps_ui_policy.h"
#include "ui/ps_usb_banner.h"
#include "ui/screens/ps_print_folders.h"
#include "ui/screens/ps_system_pages.h"
#if PS_TIER_ID >= 3
#include "ui/screens/ps_spools_filter.h"
#endif

ps_ui_model s_model;
static ps_layout s_layout;
static ps_ui_ctx s_ctx;
static lv_obj_t *s_parent;
static lv_obj_t *s_layer;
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
static bool s_font_dirty;
static int32_t s_panel_diagonal;

#define PS_UI_DEFAULT_SEED 0x3B82F6u
#define PS_SCROLL_MAX 8
#define PS_UI_NAV_DEPTH 8
#define PS_UI_RETAP_MS 450u

typedef struct ps_scroll_snapshot {
    int32_t y[PS_SCROLL_MAX];
    uint8_t count;
} ps_scroll_snapshot;

typedef struct ps_tab_memory {
    int32_t subtab;
    bool subtab_valid;
    ps_scroll_snapshot scroll;
    bool scroll_valid;
} ps_tab_memory;

typedef struct ps_nav_frame {
    int32_t from_screen;
    int32_t from_subtab;
} ps_nav_frame;

typedef struct ps_retap_state {
    int32_t index;
    uint32_t tick;
    bool valid;
} ps_retap_state;

static ps_tab_memory s_tabs[PS_SCREEN_ID_COUNT];
static ps_nav_frame s_nav[PS_UI_NAV_DEPTH];
static int32_t s_nav_depth;
static bool s_nav_keep_next;
static ps_retap_state s_retap[PS_SCREEN_ID_COUNT];
static ps_scroll_snapshot s_pending_scroll;
static bool s_pending_scroll_valid;
static int32_t s_rendered_screen = -1;
static bool s_reset_scroll_on_rebuild;
static bool s_reset_scroll_on_refresh;
static void show_screen_internal(int32_t index, bool from_back);

static bool effective_dev_mode(bool requested) {
#if PS_OEM_LOCK_DEV
    (void)requested;
    return false;
#else
    return requested && ps_policy_allow_dev_mode();
#endif
}

bool ps_ui_screen_eligible(int32_t index) {
#define PS_SCREEN_GUARD_always true
#define PS_SCREEN_GUARD_terminal ps_policy_allow_terminal()
#define PS_SCREEN_GUARD_dev_mode effective_dev_mode(s_model.dev_mode)
#define PS_SCREEN_TIER_eco 1
#define PS_SCREEN_TIER_balanced 3
    switch (index) {
#define X(id, icon, title, symbol, guard, tier) \
    case PS_SCREEN_ID_##id:                     \
        return PS_TIER_ID >= PS_SCREEN_TIER_##tier && PS_SCREEN_GUARD_##guard;
#include "ui/screens.def"
#undef X
    default:
        return false;
    }
#undef PS_SCREEN_GUARD_always
#undef PS_SCREEN_GUARD_terminal
#undef PS_SCREEN_GUARD_dev_mode
#undef PS_SCREEN_TIER_eco
#undef PS_SCREEN_TIER_balanced
}

static int32_t allowed_screen(int32_t index) {
    if (ps_ui_screen_eligible(index))
        return index;
#if !PS_OEM_LOCK_DEV
    if (index == PS_SCREEN_ID_dev)
        return PS_SCREEN_ID_system;
#endif
    return PS_SCREEN_ID_home;
}

static bool vertical_scrollable(lv_obj_t *obj) {
    if (!obj || !lv_obj_is_scrollable(obj) || lv_obj_get_child_count(obj) == 0)
        return false;
    return (lv_obj_get_scroll_dir(obj) & LV_DIR_VER) != 0;
}

static void capture_scrolls(lv_obj_t *obj, ps_scroll_snapshot *snap) {
    if (!obj || !snap)
        return;
    if (vertical_scrollable(obj) && snap->count < PS_SCROLL_MAX)
        snap->y[snap->count++] = lv_obj_get_scroll_y(obj);
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
        capture_scrolls(lv_obj_get_child(obj, (int32_t)i), snap);
}

static void restore_scrolls(lv_obj_t *obj, const ps_scroll_snapshot *snap, int32_t *index) {
    if (!obj || !snap || !index)
        return;
    if (vertical_scrollable(obj)) {
        if (*index < snap->count && snap->y[*index] != 0)
            lv_obj_scroll_to_y(obj, snap->y[*index], LV_ANIM_OFF);
        (*index)++;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
        restore_scrolls(lv_obj_get_child(obj, (int32_t)i), snap, index);
}

static ps_scroll_snapshot capture_active_scroll(void) {
    ps_scroll_snapshot snap;
    memset(&snap, 0, sizeof(snap));
    lv_obj_t *content = ps_shell_content();
    if (!content)
        return snap;
    lv_obj_update_layout(content);
    capture_scrolls(content, &snap);
    return snap;
}

static int32_t default_subtab(int32_t screen) {
    return screen == PS_SCREEN_ID_system ? (int32_t)PS_SYS_COUNT : 0;
}

int32_t ps_ui_screen_subtab(int32_t screen) {
    if (screen < 0 || screen >= PS_SCREEN_ID_COUNT)
        return 0;
    if (!s_tabs[screen].subtab_valid)
        return default_subtab(screen);
    return s_tabs[screen].subtab;
}

void ps_ui_set_screen_subtab(int32_t screen, int32_t subtab) {
    if (screen < 0 || screen >= PS_SCREEN_ID_COUNT)
        return;
    s_tabs[screen].subtab = subtab;
    s_tabs[screen].subtab_valid = true;
}

static void reset_scroll_memory(void) {
    for (int32_t i = 0; i < PS_SCREEN_ID_COUNT; i++) {
        memset(&s_tabs[i].scroll, 0, sizeof(s_tabs[i].scroll));
        s_tabs[i].scroll_valid = false;
    }
    memset(&s_pending_scroll, 0, sizeof(s_pending_scroll));
    s_pending_scroll_valid = false;
    s_reset_scroll_on_refresh = false;
}

static void reset_retap_memory(void) {
    memset(s_retap, 0, sizeof(s_retap));
}

static void store_scroll(int32_t screen, const ps_scroll_snapshot *snap) {
    if (screen < 0 || screen >= PS_SCREEN_ID_COUNT || !snap)
        return;
    s_tabs[screen].scroll = *snap;
    s_tabs[screen].scroll_valid = snap->count > 0;
}

void ps_ui_nav_reset(void) {
    s_nav_depth = 0;
    s_nav_keep_next = false;
}

void ps_ui_nav_push(int32_t from_screen, int32_t from_subtab) {
    if (from_screen < 0 || from_screen >= PS_SCREEN_ID_COUNT)
        return;
    if (s_nav_depth >= PS_UI_NAV_DEPTH) {
        memmove(&s_nav[0], &s_nav[1], sizeof(s_nav[0]) * (PS_UI_NAV_DEPTH - 1));
        s_nav_depth = PS_UI_NAV_DEPTH - 1;
    }
    s_nav[s_nav_depth].from_screen = from_screen;
    s_nav[s_nav_depth].from_subtab = from_subtab;
    s_nav_depth++;
    s_nav_keep_next = true;
}

void ps_ui_nav_push_current(void) {
    const ps_ui_model *m = ps_ui_model_get();
    int32_t screen = m ? m->active_screen : -1;
    if (screen >= 0 && screen < PS_SCREEN_ID_COUNT)
        ps_ui_nav_push(screen, ps_ui_screen_subtab(screen));
}

int32_t ps_ui_nav_depth(void) {
    return s_nav_depth;
}

bool ps_ui_nav_back(void) {
    ps_nav_frame frame;
    if (s_nav_depth <= 0)
        return false;
    s_nav_depth--;
    frame = s_nav[s_nav_depth];
    s_nav_keep_next = false;
    if (frame.from_screen < 0 || frame.from_screen >= ps_ui_screen_count())
        return false;
    ps_ui_set_screen_subtab(frame.from_screen, frame.from_subtab);
    show_screen_internal(frame.from_screen, true);
    return true;
}

void ps_ui_tab_root(int32_t screen) {
    static const ps_ui_model k_empty_model;
    if (screen < 0 || screen >= ps_ui_screen_count())
        return;
    ps_ui_set_screen_subtab(screen, default_subtab(screen));
    if (screen == PS_SCREEN_ID_print)
        ps_print_folders_sync(&k_empty_model);
#if PS_TIER_ID >= 3
    if (screen == PS_SCREEN_ID_spools)
        ps_spools_filter_reset();
#endif
    memset(&s_tabs[screen].scroll, 0, sizeof(s_tabs[screen].scroll));
    s_tabs[screen].scroll_valid = false;
    s_pending_scroll_valid = false;
    s_retap[screen].valid = false;
    ps_ui_nav_reset();
    if (s_model.active_screen != screen)
        return;
    s_reset_scroll_on_refresh = true;
    show_screen_internal(screen, true);
}

bool ps_ui_subtab_pressed(int32_t screen, int32_t subtab) {
    ps_retap_state *state;
    int32_t current;
    bool repeat;
    if (screen < 0 || screen >= PS_SCREEN_ID_COUNT)
        return false;
    state = &s_retap[screen];
    current = ps_ui_screen_subtab(screen);
    repeat = subtab == current && state->valid && state->index == subtab &&
             lv_tick_elaps(state->tick) <= PS_UI_RETAP_MS;
    if (repeat) {
        state->valid = false;
        ps_ui_tab_root(screen);
        return true;
    }
    state->index = subtab;
    state->tick = lv_tick_get();
    state->valid = true;
    return false;
}

static void refresh_ui_styles(void) {
    lv_obj_report_style_change(NULL);
    lv_obj_t *screen = lv_screen_active();
    if (screen) {
        lv_obj_refresh_style(screen, LV_PART_ANY, LV_STYLE_PROP_ANY);
        lv_obj_invalidate(screen);
    }
    if (s_layer) {
        lv_obj_refresh_style(s_layer, LV_PART_ANY, LV_STYLE_PROP_ANY);
        lv_obj_invalidate(s_layer);
    }
}

static void apply_font_family(const ps_ui_model *m) {
    bool mono = m && m->font == 2;
    m3e_tokens_set_font_family(mono ? M3E_FONT_MONO : M3E_FONT_SANS);
}

void ps_ui_set_panel_diagonal(int32_t tenths) {
    s_panel_diagonal = tenths;
}

static bool apply_scale(const ps_ui_model *m) {
    lv_display_t *disp = lv_display_get_default();
    int32_t w = disp ? lv_display_get_horizontal_resolution(disp) : 0;
    int32_t h = disp ? lv_display_get_vertical_resolution(disp) : 0;
    int32_t diag = m ? m->screen_diagonal_tenths : 0;
    if (diag <= 0)
        diag = s_panel_diagonal;
    int32_t old_pct = m3e_tokens_scale_pct();
    m3e_tokens_set_scale_pct(ps_layout_scale_pct(w, h, diag));
    return old_pct != m3e_tokens_scale_pct();
}

static lv_obj_tree_walk_res_t font_remap_cb(lv_obj_t *obj, void *user) {
    (void)user;
    const lv_font_t *cur = lv_obj_get_style_text_font(obj, LV_PART_MAIN);
    const lv_font_t *mapped = m3e_font_resolve(cur);
    if (mapped != cur)
        lv_obj_set_style_text_font(obj, mapped, 0);
    return LV_OBJ_TREE_WALK_NEXT;
}

/* Safety net for any widget that bypassed ps_ui_text_font/m3e constructors. */
static void apply_font_tree(void) {
    if (!s_parent || m3e_tokens_font_family() == M3E_FONT_SANS)
        return;
    lv_obj_tree_walk(s_parent, font_remap_cb, NULL);
}

static void apply_motion(const ps_ui_model *m) {
    int32_t level = m ? m->motion_level : 0;
    const ps_tier_budget *tier = ps_tier_current();
    int32_t cap = tier ? (int32_t)tier->motion : (int32_t)PS_MOTION_EXPRESSIVE;
    int32_t speed = m ? m->motion_speed : 0;
    if (level < 0)
        level = 0;
    if (level > 2)
        level = 2;
    if (level > cap)
        level = cap;
    if (speed <= 0)
        speed = 100;
    m3e_motion_set_speed((uint32_t)speed);
    switch (level) {
    case 0:
        m3e_motion_set_mode(M3E_MOTION_OFF);
        break;
    case 1:
        m3e_motion_set_mode(M3E_MOTION_ESSENTIAL);
        break;
    default:
        m3e_motion_set_mode(M3E_MOTION_EXPRESSIVE);
        break;
    }
}

static ps_breakpoint resolve_breakpoint(void) {
    lv_display_t *disp = lv_display_get_default();
    if (!disp)
        return s_ctx.bp;
    return ps_breakpoint_resolve(m3e_panel_dp(lv_display_get_horizontal_resolution(disp)),
                                 m3e_panel_dp(lv_display_get_vertical_resolution(disp)));
}

/* Provided by the Home graph screen when present; weak no-op keeps linking. */
void ps_home_graph_tick(void) __attribute__((weak));
void ps_home_graph_tick(void) {}
void ps_home_graph_set_paused(bool paused) __attribute__((weak));
void ps_home_graph_set_paused(bool paused) {
    (void)paused;
}

static bool s_display_dark;

void ps_ui_set_display_dark(bool dark) {
    if (s_display_dark == dark)
        return;
    s_display_dark = dark;
    ps_home_graph_set_paused(dark);
}

#include "ui/ps_ui_compare.h"
#include "ui/ps_ui_history.h"

static lv_obj_t *(*const k_factories[])(lv_obj_t *, const ps_ui_ctx *) = {
#define X(id, icon, title, symbol, guard, tier) ps_screen_##id,
#include "ui/screens.def"
#undef X
};

static void update_status_banner(void) {
    const char *text = "";
    if (s_model.klippy_shutdown)
        text = "Klipper shutdown - tap to open Reliability & Recovery";
    else if (s_model.link_state == PS_LINK_DISCONNECTED || s_model.link_state == PS_LINK_CONNECTING)
        text = "Moonraker disconnected - tap to open Reliability & Recovery";
    else if (s_model.link_state == PS_LINK_STALE)
        text = "Moonraker connection stale - tap to open Reliability & Recovery";
    ps_shell_status_banner(text);
}

static void rebuild(void) {
    if (!s_parent)
        return;
    s_model.active_screen = allowed_screen(s_model.active_screen);
    if (s_reset_scroll_on_rebuild) {
        memset(&s_pending_scroll, 0, sizeof(s_pending_scroll));
        s_pending_scroll_valid = false;
        s_reset_scroll_on_rebuild = false;
        s_rendered_screen = -1;
    } else if (s_rendered_screen >= 0) {
        s_pending_scroll = capture_active_scroll();
        s_pending_scroll_valid = true;
    }
    lv_obj_clean(s_parent);
    s_ctx.bp = resolve_breakpoint();
    ps_shell_build(s_parent, &s_model, s_ctx.bp, ps_ui_show_screen);
    s_built_dev_mode = s_model.dev_mode;
    ps_ui_show_screen(s_model.active_screen);
    update_status_banner();
    ps_usb_banner_attach();
    ps_overlays_update(&s_model);
    apply_font_tree();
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
    s_panel_diagonal = 0;
    ps_subjects_init();
    m3e_motion_set_speed(100);
    const ps_tier_budget *tier = ps_tier_current();
    if (tier) {
        if (tier->motion == PS_MOTION_OFF)
            m3e_motion_set_mode(M3E_MOTION_OFF);
        else if (tier->motion == PS_MOTION_ESSENTIAL)
            m3e_motion_set_mode(M3E_MOTION_ESSENTIAL);
        else
            m3e_motion_set_mode(M3E_MOTION_EXPRESSIVE);
    }
    ps_ui_model_defaults_reset(&s_model);
    memset(s_tabs, 0, sizeof(s_tabs));
    ps_ui_nav_reset();
    reset_scroll_memory();
    reset_retap_memory();
    s_usb_prev = false;
    s_font_dirty = false;
    m3e_tokens_set_font_family(M3E_FONT_SANS);
    ps_layout_load(&s_layout, s_layout_path);
    s_ctx.layout = &s_layout;
    s_ctx.model = &s_model;
}

void ps_ui_build(lv_obj_t *parent, const ps_ui_model *model) {
    s_parent = parent;
    s_rendered_screen = -1;
    if (model)
        s_model = *model;
    s_model.dev_mode = effective_dev_mode(s_model.dev_mode);
    s_model.active_screen = allowed_screen(s_model.active_screen);
    ps_ui_events_observe(&s_model);
    m3e_tokens_init(s_model.seed ? s_model.seed : PS_UI_DEFAULT_SEED, s_model.theme);
    (void)apply_scale(&s_model);
    apply_font_family(&s_model);
    s_font_dirty = false;
    apply_motion(&s_model);
    lv_obj_t *screen = lv_screen_active();
    if (parent) {
        lv_obj_remove_local_style_prop(parent, LV_STYLE_BG_COLOR, 0);
        lv_obj_remove_local_style_prop(parent, LV_STYLE_BG_OPA, 0);
        m3e_style_apply_fill(parent, M3E_ROLE_SURFACE);
    }
    if (screen && screen != parent) {
        lv_obj_remove_local_style_prop(screen, LV_STYLE_BG_COLOR, 0);
        lv_obj_remove_local_style_prop(screen, LV_STYLE_BG_OPA, 0);
        m3e_style_apply_fill(screen, M3E_ROLE_SURFACE);
    }
    s_layer = lv_layer_top();
    ps_overlays_attach(s_layer);
    ps_usb_banner_reset();
    s_usb_prev = s_model.usb_present;
    refresh_ui_styles();
    ps_ui_apply();
    ps_ui_nav_reset();
    reset_scroll_memory();
    reset_retap_memory();
    s_reset_scroll_on_rebuild = true;
    rebuild();
    ps_overlays_update(&s_model);
}

void ps_ui_set_model(const ps_ui_model *model) {
    if (!model)
        return;
    int32_t active = s_model.active_screen;
    bool theme_changed = model->theme != s_model.theme;
    bool seed_changed = model->seed != s_model.seed;
    bool font_changed = model->font != s_model.font || s_font_dirty;
    bool effective_dev = effective_dev_mode(model->dev_mode);
    bool dev_changed = effective_dev != s_model.dev_mode || effective_dev != s_built_dev_mode;
    bool reflow = ps_ui_history_take_reset_pending() || theme_changed || seed_changed ||
                  font_changed || dev_changed || model->snap.state != s_model.snap.state ||
                  model->caps.flags != s_model.caps.flags || model->firmware != s_model.firmware ||
                  model->toolheads != s_model.toolheads || model->modules != s_model.modules ||
                  model->screen_diagonal_tenths != s_model.screen_diagonal_tenths ||
                  ps_ui_files_differ(model);
    s_model = *model;
    s_model.dev_mode = effective_dev;
    active = allowed_screen(active);
    reflow = reflow || active != s_rendered_screen;
    s_model.active_screen = active;
    ps_ui_events_observe(&s_model);
    if (theme_changed || seed_changed) {
        m3e_tokens_retheme(s_model.seed ? s_model.seed : PS_UI_DEFAULT_SEED, s_model.theme);
        refresh_ui_styles();
    }
    if (apply_scale(&s_model)) {
        refresh_ui_styles();
        reflow = true;
    }
    if (font_changed) {
        apply_font_family(&s_model);
        s_font_dirty = false;
    }
    apply_motion(&s_model);
    ps_ui_apply();
    if (reflow)
        rebuild();
}

void ps_ui_apply(void) {
    s_ctx.guard.caps = s_model.caps.flags;
    s_ctx.guard.toolheads = s_model.toolheads ? s_model.toolheads : 1;
    s_ctx.guard.firmware = s_model.firmware;
    ps_ui_history_push(&s_model);
    ps_subjects_update(&s_model);
    update_status_banner();
    ps_shell_sync_model(&s_model);
    if (s_usb_prev != s_model.usb_present) {
        s_usb_prev = s_model.usb_present;
        ps_usb_banner_update(s_model.usb_present);
    }
    ps_overlays_update(&s_model);
    ps_home_graph_tick();
}

static void show_screen_internal(int32_t index, bool from_back) {
    if (!s_parent || index < 0 || index >= ps_ui_screen_count())
        return;
    index = allowed_screen(index);
    int32_t previous = s_rendered_screen;
    bool same = index == previous;
    if (!same && !from_back && !s_nav_keep_next)
        ps_ui_nav_reset();
    s_nav_keep_next = false;
    ps_scroll_snapshot saved;
    memset(&saved, 0, sizeof(saved));
    if (s_pending_scroll_valid) {
        store_scroll(previous, &s_pending_scroll);
        if (s_tabs[index].scroll_valid)
            saved = s_tabs[index].scroll;
        s_pending_scroll_valid = false;
    } else if (same) {
        if (!s_reset_scroll_on_refresh) {
            saved = capture_active_scroll();
            store_scroll(previous, &saved);
        }
        s_reset_scroll_on_refresh = false;
    } else {
        if (previous >= 0) {
            ps_scroll_snapshot leaving = capture_active_scroll();
            store_scroll(previous, &leaving);
        }
        if (index >= 0 && index < PS_SCREEN_ID_COUNT && s_tabs[index].scroll_valid)
            saved = s_tabs[index].scroll;
    }
    s_model.active_screen = index;
    lv_subject_set_int(ps_subj_screen, index);
    ps_shell_set_selected(index);
    lv_obj_t *content = ps_shell_content();
    if (!content)
        return;
    /* Keep status/transient at 0..1 and the optional USB strip slot at 2. */
    uint32_t fixed = ps_shell_usb_slot() ? 3u : 2u;
    while (lv_obj_get_child_count(content) > fixed) {
        lv_obj_t *child = lv_obj_get_child(content, (int32_t)fixed);
        lv_obj_delete(child);
    }
    lv_obj_t *page = k_factories[index](content, &s_ctx);
    s_rendered_screen = index;
    if (page) {
        lv_obj_set_width(page, LV_PCT(100));
        lv_obj_set_flex_grow(page, 1);
    }
    if (saved.count > 0) {
        lv_obj_update_layout(content);
        int32_t scroll_index = 0;
        restore_scrolls(content, &saved, &scroll_index);
    }
    apply_font_tree();
}

void ps_ui_show_screen(int32_t index) {
    show_screen_internal(index, false);
}

void ps_ui_rebuild(void) {
    rebuild();
}

void ps_ui_refresh_screen(void) {
    /* Re-runs only the active screen inside the shell content. Shell, nav rail,
     * banner and E-STOP stay alive, so tab/page switches cost one screen build
     * instead of a full tree teardown. */
    s_ctx.bp = resolve_breakpoint();
    show_screen_internal(s_model.active_screen, true);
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
    s_action_observer(action, arg, s_action_user);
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
    switch (kind) {
    case PS_UI_SETTING_BACKLIGHT:
        if (value < 0)
            value = 0;
        if (value > 100)
            value = 100;
        s_model.backlight = value;
        break;
    case PS_UI_SETTING_ROTATION:
        if (value != 0 && value != 90 && value != 180 && value != 270)
            return;
        s_model.rotation = value;
        break;
    case PS_UI_SETTING_SCREEN_DIAGONAL:
        if (value != 0 && value != 35 && value != 43 && value != 50 && value != 70)
            return;
        s_model.screen_diagonal_tenths = value;
        if (apply_scale(&s_model))
            refresh_ui_styles();
        break;
    case PS_UI_SETTING_AUTO_SLEEP:
        if (value < 0)
            value = 0;
        if (value > 3600)
            value = 3600;
        s_model.auto_sleep = value;
        break;
    case PS_UI_SETTING_MOTION_LEVEL:
        if (value < 0)
            value = 0;
        if (value > 2)
            value = 2;
        s_model.motion_level = value;
        apply_motion(&s_model);
        break;
    case PS_UI_SETTING_FONT:
        if (value < 0)
            value = 0;
        if (value > 4)
            value = 4;
        if (s_model.font != value) {
            s_model.font = value;
            s_font_dirty = true;
        }
        break;
    case PS_UI_SETTING_MOTION_SPEED:
        if (value < 50)
            value = 50;
        if (value > 200)
            value = 200;
        s_model.motion_speed = value;
        apply_motion(&s_model);
        break;
    case PS_UI_SETTING_SLEEP_DURING_PRINT:
        value = value ? 1 : 0;
        s_model.sleep_during_print = value != 0;
        break;
    case PS_UI_SETTING_AMBIENT_MODE:
        if (value < 0)
            value = 0;
        if (value > 2)
            value = 2;
        s_model.ambient_mode = value;
        break;
    case PS_UI_SETTING_AMBIENT_BRIGHTNESS:
        if (value < 10)
            value = 10;
        if (value > 100)
            value = 100;
        s_model.ambient_brightness = value;
        break;
    case PS_UI_SETTING_AMBIENT_CONTENT:
        if (value < 0)
            value = 0;
        if (value > 1)
            value = 1;
        s_model.ambient_content = value;
        break;
    case PS_UI_SETTING_AMBIENT_PIXEL_SHIFT:
        value = value ? 1 : 0;
        s_model.ambient_pixel_shift = value != 0;
        break;
    case PS_UI_SETTING_ESTOP_MODE:
        if (value < 0)
            value = 0;
        if (value > 2)
            value = 2;
        s_model.estop_mode = value;
        break;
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
        if (value < 0)
            value = 0;
        if (value > 3)
            value = 3;
        s_model.profile = value;
        break;
    case PS_UI_SETTING_SHOW_GRAPH:
        value = value ? 1 : 0;
        s_model.show_graph = value != 0;
        break;
    case PS_UI_SETTING_OVERVIEW_MODE:
        if (value < 0)
            value = 0;
        if (value > 3)
            value = 3;
        s_model.overview_mode = value;
        break;
    case PS_UI_SETTING_GRAPH_HISTORY_PTS:
        if (value < 10)
            value = 10;
        if (value > 600)
            value = 600;
        s_model.graph_history_pts = value;
        break;
    case PS_UI_SETTING_THUMBNAILS:
        value = value ? 1 : 0;
        s_model.thumbnails = value != 0;
        break;
    case PS_UI_SETTING_FILE_LAYOUT:
        if (value < 0)
            value = 0;
        if (value > 3)
            value = 3;
        s_model.file_layout = (uint8_t)value;
        break;
    case PS_UI_SETTING_ANIMATIONS:
        value = value ? 1 : 0;
        s_model.animations = value != 0;
        break;
    case PS_UI_SETTING_POLL_RATE_HZ:
        if (value < 1)
            value = 1;
        if (value > 30)
            value = 30;
        s_model.poll_rate_hz = value;
        break;
    case PS_UI_SETTING_CHANGED_ONLY:
        value = value ? 1 : 0;
        s_model.changed_only = value != 0;
        break;
    case PS_UI_SETTING_CONSOLE_LIMIT:
        if (value < 0)
            value = 0;
        if (value > 1000)
            value = 1000;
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
        if (value < 100)
            value = 100;
        if (value > 5000)
            value = 5000;
        s_model.touch_lock_hold_ms = value;
        break;
    case PS_UI_SETTING_ACTIVE_SHEET:
        if (value < 0)
            value = 0;
        if (value > 3)
            value = 3;
        s_model.active_sheet = value;
        break;
    case PS_UI_SETTING_SHEET_OFFSET_0:
    case PS_UI_SETTING_SHEET_OFFSET_1:
    case PS_UI_SETTING_SHEET_OFFSET_2:
    case PS_UI_SETTING_SHEET_OFFSET_3: {
        int32_t index = (int32_t)(kind - PS_UI_SETTING_SHEET_OFFSET_0);
        if (value < -5000)
            value = -5000;
        if (value > 5000)
            value = 5000;
        s_model.sheet_offsets_milli[index] = value;
        break;
    }
    case PS_UI_SETTING_MPC_FAN_BREAKPOINTS:
        if (value < 0)
            value = 0;
        if (value > 7)
            value = 7;
        s_model.mpc_fan_breakpoints = value;
        break;
    case PS_UI_SETTING_MPC_AMBIENT_SENSOR:
        value = value ? 1 : 0;
        s_model.mpc_ambient_sensor = value != 0;
        break;
    case PS_UI_SETTING_FAULT_ATTENTION:
        if (value < 0)
            value = 0;
        if (value > 3)
            value = 3;
        s_model.fault_attention = value;
        break;
    case PS_UI_SETTING_LOG_LEVEL:
        if (value < 0)
            value = 0;
        if (value > 4)
            value = 4;
        s_model.log_level = value;
        break;
    case PS_UI_SETTING_LANGUAGE:
        if (value < 0)
            value = 0;
        if (value > 4)
            value = 4;
        s_model.language = value;
        break;
    case PS_UI_SETTING_AUTO_RECONNECT:
        value = value ? 1 : 0;
        s_model.auto_reconnect = value != 0;
        break;
    case PS_UI_SETTING_RETRY_DELAY:
        if (value < 1)
            value = 1;
        if (value > 120)
            value = 120;
        s_model.network_timeout = value;
        break;
    case PS_UI_SETTING_MARK_SERVICED:
        if (value < 0)
            value = 0;
        if (value > 2)
            value = 2;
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
    case PS_UI_SETTING_RECONNECT:
    case PS_UI_SETTING_EXPORT_CONFIG:
    case PS_UI_SETTING_RESTORE_CONFIG:
    case PS_UI_SETTING_RESET_CONFIG:
        break;
    default:
        return;
    }
    if (s_setting_observer != NULL)
        s_setting_observer(kind, value, s_setting_user);
}

void ps_ui_theme_toggle(void) {
    if (!ps_policy_setting_key_allowed("theme.theme_mode"))
        return;
    s_model.theme = s_model.theme == M3E_MODE_DARK ? M3E_MODE_LIGHT : M3E_MODE_DARK;
    m3e_tokens_retheme(s_model.seed ? s_model.seed : PS_UI_DEFAULT_SEED, s_model.theme);
    refresh_ui_styles();
    lv_subject_set_int(ps_subj_theme, (int32_t)s_model.theme);
    if (s_theme_observer != NULL)
        s_theme_observer(s_model.theme, s_model.seed ? s_model.seed : PS_UI_DEFAULT_SEED,
                         s_theme_user);
    rebuild();
}

void ps_ui_set_seed(uint32_t seed) {
    if (!ps_policy_setting_key_allowed("theme.seed_color"))
        return;
    s_model.seed = seed ? seed : PS_UI_DEFAULT_SEED;
    m3e_tokens_retheme(s_model.seed, s_model.theme);
    refresh_ui_styles();
    if (s_theme_observer != NULL)
        s_theme_observer(s_model.theme, s_model.seed, s_theme_user);
    rebuild();
}

int32_t ps_ui_screen_count(void) {
    return PS_SCREEN_ID_COUNT;
}

const ps_ui_model *ps_ui_model_get(void) {
    return &s_model;
}

ps_breakpoint ps_ui_breakpoint(void) {
    return s_ctx.bp;
}

lv_obj_t *ps_ui_layer(void) {
    return s_layer ? s_layer : lv_layer_top();
}

const ps_ui_ctx *ps_ui_ctx_get(void) {
    return &s_ctx;
}

/* Purpose: Material 3 top app bar with pinned navigation and actions.
 * Ownership: The caller owns the state, context, and callback data.
 * Threading: Create, sync, and destroy on the LVGL thread.
 * Lifetime: Keep state and context alive until the bar or its parent is deleted.
 * Related: m3_theme, m3_type, m3_motion, and m3_ripple. */
#ifndef M3_TPL_TOP_APP_BAR_H
#define M3_TPL_TOP_APP_BAR_H

#include "m3_core.h"

typedef enum {
    M3_TOP_APP_BAR_SMALL,
    M3_TOP_APP_BAR_CENTERED,
    M3_TOP_APP_BAR_MEDIUM,
    M3_TOP_APP_BAR_LARGE,
    M3_TOP_APP_BAR_MEDIUM_FLEXIBLE,
    M3_TOP_APP_BAR_LARGE_FLEXIBLE
} m3_top_app_bar_variant_t;

typedef enum {
    M3_TOP_APP_BAR_ICON_NONE,
    M3_TOP_APP_BAR_ICON_BACK,
    M3_TOP_APP_BAR_ICON_MENU,
    M3_TOP_APP_BAR_ICON_SEARCH,
    M3_TOP_APP_BAR_ICON_MORE
} m3_top_app_bar_icon_t;

enum { M3_TOP_APP_BAR_MAX_ACTIONS = 3 };

typedef struct {
    m3_top_app_bar_icon_t icon;
    void (*activate)(void *user);
    void *user;
} m3_top_app_bar_action_t;

typedef struct {
    m3_top_app_bar_variant_t variant;
    /* Strings are copied into labels by sync. */
    const char *title, *subtitle;
    m3_top_app_bar_action_t navigation;
    m3_top_app_bar_action_t actions[M3_TOP_APP_BAR_MAX_ACTIONS];
    /* 0 is expanded and 1 is collapsed. Scrolled also tints fixed-height bars. */
    float collapse;
    bool scrolled;
} m3_tpl_top_app_bar_cfg_t;

typedef struct {
    lv_obj_t *hit, *glyph;
    const m3_context_t *ctx;
    m3_top_app_bar_action_t action;
    m3_ripple_t ripple;
    lv_timer_t *clock;
    lv_color_t ink;
} m3_top_app_bar_control_t;

typedef struct {
    lv_obj_t *root, *title, *expanded_title, *subtitle;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_top_app_bar_control_t navigation, actions[M3_TOP_APP_BAR_MAX_ACTIONS];
    m3_spring_t collapse, tone;
    uint32_t last_tick;
    int32_t expanded_height;
    m3_type_role_t expanded_role;
    bool centered, has_subtitle, initialized;
} m3_tpl_top_app_bar_state_t;

lv_obj_t *m3_tpl_top_app_bar_create(lv_obj_t *parent, const m3_context_t *ctx,
                                    m3_tpl_top_app_bar_state_t *state,
                                    const m3_tpl_top_app_bar_cfg_t *cfg);
void m3_tpl_top_app_bar_sync(m3_tpl_top_app_bar_state_t *state,
                             const m3_tpl_top_app_bar_cfg_t *cfg);
void m3_tpl_top_app_bar_destroy(m3_tpl_top_app_bar_state_t *state);
void m3_tpl_top_app_bar_demo(lv_obj_t *stage, const m3_context_t *ctx);

#endif

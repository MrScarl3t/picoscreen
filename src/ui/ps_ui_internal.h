/*
 * Purpose: Private contracts between UI facade modules.
 * Ownership: UI modules own all shared state; callers borrow pointers.
 * Threading: Single UI thread only.
 * Lifetime: Static facade state and LVGL-managed objects.
 * Related: ui/ps_ui.c, ui/ps_ui_nav.c, ui/ps_ui_style.c.
 */
#ifndef PS_UI_INTERNAL_H
#define PS_UI_INTERNAL_H
#include "ui/ps_ui.h"
#define PS_UI_DEFAULT_SEED 0x3B82F6u
extern ps_ui_model s_model;
extern ps_ui_theme_observer s_theme_observer;
extern void *s_theme_user;
extern ps_ui_setting_observer s_setting_observer;
extern void *s_setting_user;
extern ps_ui_ctx ps_ui_context;
extern lv_obj_t *ps_ui_parent;
extern lv_obj_t *ps_ui_top_layer;
bool ps_ui_effective_dev_mode(bool requested);
int32_t ps_ui_allowed_screen(int32_t index);
void ps_ui_nav_init_memory(void);
void ps_ui_nav_start_build(void);
void ps_ui_nav_clear_rendered(void);
void ps_ui_nav_prepare_rebuild(void);
int32_t ps_ui_rendered_screen(void);
void ps_home_graph_set_paused(bool paused);
void ps_ui_refresh_styles(void);
void ps_ui_apply_font_family(const ps_ui_model *m);
bool ps_ui_apply_scale(const ps_ui_model *m);
void ps_ui_apply_motion(const ps_ui_model *m);
ps_breakpoint ps_ui_resolve_breakpoint(void);
#endif

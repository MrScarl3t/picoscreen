/*
 * Purpose: Public UI facade: builds the shell, screens, subjects, and theme.
 * Ownership: Module owns the model copy and widget tree under the given parent.
 * Threading: Single UI thread; no I/O, no backend calls.
 * Lifetime: Model is copied; layout is read-only; widgets are LVGL-owned.
 * Related: ui/ps_shell.c, ui/screens, layout/ps_layout.h
 */
#ifndef PS_UI_H
#define PS_UI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "layout/ps_breakpoint.h"
#include "layout/ps_hw_guard.h"
#include "layout/ps_layout.h"
#include "ui/ps_ui_types.h"
#include "ui/screens_ids.h"

#include "lvgl.h"

typedef struct ps_ui_ctx {
    const ps_ui_model *model;
    const ps_layout *layout;
    ps_guard_ctx guard;
    ps_breakpoint bp;
} ps_ui_ctx;

void ps_ui_init(void);
/* Selects the layout file used by ps_ui_init; call before init. */
void ps_ui_set_layout_path(const char *path);
void ps_ui_build(lv_obj_t *parent, const ps_ui_model *model);
void ps_ui_set_model(const ps_ui_model *model);
void ps_ui_apply(void);
void ps_ui_show_screen(int32_t index);
void ps_ui_rebuild(void);
/* Rebuilds only the active screen; keeps shell/nav alive for cheap tab switches. */
void ps_ui_refresh_screen(void);
void ps_ui_theme_toggle(void);
void ps_ui_set_seed(uint32_t seed);
/* Pauses LVGL graph sampling while the display is dark; resumes on wake. */
void ps_ui_set_display_dark(bool dark);

/* Called after a user-driven theme/seed change so the app can keep its
 * authoritative model and settings in sync. Single UI thread only. */
typedef void (*ps_ui_theme_observer)(m3e_mode_t mode, uint32_t seed, void *user);
void ps_ui_set_theme_observer(ps_ui_theme_observer observer, void *user);

/* Settings changed from System screens; the app applies hardware, persists,
 * and updates its authoritative model. Values passed are clamped/validated. */
typedef enum ps_ui_setting_kind {
    PS_UI_SETTING_BACKLIGHT = 0,
    PS_UI_SETTING_ROTATION = 1,
    PS_UI_SETTING_AUTO_SLEEP = 2,
    PS_UI_SETTING_MOTION_LEVEL = 3
} ps_ui_setting_kind;
typedef void (*ps_ui_setting_observer)(ps_ui_setting_kind kind, int32_t value, void *user);
void ps_ui_set_setting_observer(ps_ui_setting_observer observer, void *user);
void ps_ui_notify_setting(ps_ui_setting_kind kind, int32_t value);
int32_t ps_ui_screen_count(void);
const ps_ui_model *ps_ui_model_get(void);
ps_breakpoint ps_ui_breakpoint(void);
lv_obj_t *ps_ui_layer(void);
const ps_ui_ctx *ps_ui_ctx_get(void);

/* Copies the retained hotend/bed/chamber/mcu/host samples oldest-first into out.
 * Returns the number written (at most max and PS_UI_TEMP_HISTORY_MAX).
 * The ring survives screen rebuilds and is fed from each ps_ui_apply(). */
size_t ps_ui_temp_history(ps_temp_sample_t *out, size_t max);

/* Screen factories; one per screens.def entry. */
lv_obj_t *ps_screen_home(lv_obj_t *parent, const ps_ui_ctx *ctx);
lv_obj_t *ps_screen_print(lv_obj_t *parent, const ps_ui_ctx *ctx);
lv_obj_t *ps_screen_console(lv_obj_t *parent, const ps_ui_ctx *ctx);
lv_obj_t *ps_screen_system(lv_obj_t *parent, const ps_ui_ctx *ctx);
#if PS_TIER_ID >= 3
lv_obj_t *ps_screen_spools(lv_obj_t *parent, const ps_ui_ctx *ctx);
#endif

/* Console Tune pane; lives in ps_console_tune.c to keep each file small. */
lv_obj_t *ps_console_tune_pane(lv_obj_t *parent, const ps_ui_ctx *ctx);

/* Selects the Console tab used when the screen is next built (simulator). */
void ps_console_show_tab(int32_t index);

#endif /* PS_UI_H */

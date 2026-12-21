/*
 * Purpose: Internal declarations shared by the Console Calibrate sub-panes.
 * Ownership: Callers own created LVGL widgets; helpers keep module-local state.
 * Threading: Single UI thread only; no locks or worker threads.
 * Lifetime: Returned widgets are LVGL-owned; statics reset on pane rebuild/delete.
 * Related: ui/screens/ps_console_calibrate.c, ps_console_calibrate_*.c
 */
#ifndef PS_CONSOLE_CALIBRATE_INT_H
#define PS_CONSOLE_CALIBRATE_INT_H

#include <stdbool.h>

#include "m3e/m3e_button.h"

#include "core/ps_intent.h"
#include "ui/ps_ui.h"

bool ps_calibrate_available(void);
void ps_calibrate_gate(lv_obj_t *button);

lv_obj_t *ps_calibrate_scroll_col(lv_obj_t *parent);
lv_obj_t *ps_calibrate_action_button(lv_obj_t *parent, const char *label, lv_event_cb_t cb,
                                     void *data, m3e_button_variant_t variant);
void ps_calibrate_ask(const char *title, const char *message, const char *action,
                      ps_command_intent intent);
void ps_calibrate_save_clicked(lv_event_t *e);
lv_obj_t *ps_calibrate_suggestion_card(lv_obj_t *parent, const char *message,
                                       const char *action_label, lv_event_cb_t cb, void *data);
lv_obj_t *ps_calibrate_info_card(lv_obj_t *parent, const char *caption, const char *value);

lv_obj_t *ps_calibrate_shaper_pane(lv_obj_t *parent, const ps_ui_ctx *ctx);
lv_obj_t *ps_calibrate_probe_pane(lv_obj_t *parent, const ps_ui_ctx *ctx);
lv_obj_t *ps_calibrate_pid_pane(lv_obj_t *parent, const ps_ui_ctx *ctx);

bool ps_calibrate_shaper_graph_enabled(void);
lv_obj_t *ps_calibrate_fft_curve_create(lv_obj_t *parent);

bool ps_calibrate_heater_available(const ps_ui_model *model, ps_heater_target target);
void ps_calibrate_heaters_begin(const ps_ui_model *model);
void ps_calibrate_heaters_end(void);
int32_t ps_calibrate_heater_target_value(ps_heater_target target);
bool ps_calibrate_heater_use_mpc(const ps_ui_model *model, ps_heater_target target);
lv_obj_t *ps_calibrate_heater_card(lv_obj_t *parent, ps_heater_target target,
                                   const ps_ui_model *model);
lv_obj_t *ps_calibrate_tune_all_card(lv_obj_t *parent, const ps_ui_model *model);

#endif /* PS_CONSOLE_CALIBRATE_INT_H */

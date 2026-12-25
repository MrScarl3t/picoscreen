/*
 * Purpose: printer data visualisations: bounded multi-series temperature chart, rotary dial,
 *          and chart series legend pill.
 * Ownership: widgets belong to the caller's LVGL tree; chart series and dial state belong to
 *            the returned LVGL object.
 * Thread/reentrancy: single UI thread only; no shared state between widgets.
 * Allocation/lifetime: graph and dial state allocated at create and freed on LV_EVENT_DELETE;
 *                       legend pills use only LVGL objects.
 * Related: ui/ps_ui_m3.h, ui/widgets/ps_ui_viz.c
 */
#ifndef PS_UI_VIZ_H
#define PS_UI_VIZ_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "lvgl.h"
#include "ui/ps_ui_m3.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ps_ui_m3_graph_series ps_ui_m3_graph_series_t;

/* Reference printer series identities; colours are the fixed chart palette. */
typedef enum {
    PS_UI_M3_SERIES_T0 = 0,
    PS_UI_M3_SERIES_T1,
    PS_UI_M3_SERIES_BED,
    PS_UI_M3_SERIES_CHAMBER,
    PS_UI_M3_SERIES_MCU,
    PS_UI_M3_SERIES_HOST,
    PS_UI_M3_SERIES_COUNT
} ps_ui_m3_series_t;

/* Returns the series colour as 24-bit RGB; unknown ids fall back to the outline grey. */
uint32_t ps_ui_m3_series_rgb(ps_ui_m3_series_t series);
lv_obj_t *ps_ui_m3_series_legend_create(lv_obj_t *parent, ps_ui_m3_series_t series,
                                        const char *label);
lv_obj_t *ps_ui_m3_series_legend_label(lv_obj_t *pill);

lv_obj_t *ps_ui_m3_temp_graph_create(lv_obj_t *parent, int32_t min, int32_t max);
void ps_ui_m3_temp_graph_push(lv_obj_t *graph, int32_t value);

/* Fixed range by default (reference 20..230); auto-scale is opt-in per graph. */
void ps_ui_m3_temp_graph_set_auto(lv_obj_t *graph, bool auto_scale);
void ps_ui_m3_temp_graph_set_range(lv_obj_t *graph, int32_t min, int32_t max);

/* Multi-series lines without point markers (up to 6 add-on series per chart). */
ps_ui_m3_graph_series_t *ps_ui_m3_graph_add_series(lv_obj_t *graph, ps_ui_m3_color_role_t role);
ps_ui_m3_graph_series_t *ps_ui_m3_graph_add_series_rgb(lv_obj_t *graph, uint32_t rgb);
void ps_ui_m3_graph_push_series(ps_ui_m3_graph_series_t *series, int32_t value);

/* Per-series visibility: hidden series keep accumulating samples for continuity. */
void ps_ui_m3_graph_set_series_visible(ps_ui_m3_graph_series_t *series, bool visible);
bool ps_ui_m3_graph_series_visible(const ps_ui_m3_graph_series_t *series);
void ps_ui_m3_graph_set_visible_cb(ps_ui_m3_graph_series_t *series,
                                   void (*cb)(void *user, bool visible), void *user);
/* Series currently drawn: the lazy default line (if pushed) plus visible add-ons. */
size_t ps_ui_m3_graph_visible_count(lv_obj_t *graph);

/* Rotary temperature dial: 270-degree arc, integer steps, centre readout. */
typedef void (*ps_ui_m3_dial_changed_cb_t)(void *user, int32_t value);

lv_obj_t *ps_ui_m3_temp_dial_create(lv_obj_t *parent, int32_t min, int32_t max);
/* Forces a 96/120 px square; the caller's container should reserve the same size. */
void ps_ui_m3_temp_dial_set_size(lv_obj_t *dial, int32_t size);
void ps_ui_m3_temp_dial_set_value(lv_obj_t *dial, int32_t value);
int32_t ps_ui_m3_temp_dial_get_value(lv_obj_t *dial);
void ps_ui_m3_temp_dial_set_range(lv_obj_t *dial, int32_t min, int32_t max);
/* Adds delta (1-degree granularity), clamps, and returns the new value. */
int32_t ps_ui_m3_temp_dial_step(lv_obj_t *dial, int32_t delta);
/* Fires only for user drag/click/key changes, never for programmatic set_value. */
void ps_ui_m3_temp_dial_set_changed_cb(lv_obj_t *dial, ps_ui_m3_dial_changed_cb_t cb, void *user);

#ifdef __cplusplus
}
#endif

#endif /* PS_UI_VIZ_H */

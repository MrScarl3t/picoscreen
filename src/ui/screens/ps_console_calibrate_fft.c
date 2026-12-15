/*
 * Purpose: Compact FFT resonance preview curve and shaper-graph setting gate.
 * Ownership: Creates a private LVGL object under caller's parent; no state.
 * Threading: Single UI thread; drawing happens during LVGL render.
 * Lifetime: Widgets and supplied point arrays are static/LVGL-owned.
 * Related: ui/screens/ps_console_calibrate_shaper.c, libs/m3e/m3e_viz.h
 */
#include "ui/screens/ps_console_calibrate_int.h"

#include <string.h>

#include "m3e/m3e_tokens.h"
#include "m3e/m3e_viz.h"

#include "ui/ps_ui_util.h"

typedef struct fft_point {
    int16_t x;
    int16_t y;
} fft_point;

static const fft_point X_CURVE[] = {{0, 82},   {40, 80},  {90, 74}, {135, 14},
                                    {165, 72}, {220, 79}, {320, 82}};
static const fft_point Y_CURVE[] = {{0, 84},   {35, 82},  {70, 76}, {105, 22},
                                    {140, 75}, {200, 81}, {320, 84}};

static void draw_curve(lv_layer_t *layer, lv_color_t color, const fft_point *pts, size_t count,
                       int32_t ox, int32_t oy, int32_t w, int32_t h) {
    if (count < 2 || w <= 0 || h <= 0)
        return;
    lv_draw_line_dsc_t dsc;
    lv_draw_line_dsc_init(&dsc);
    dsc.color = color;
    dsc.opa = LV_OPA_COVER;
    dsc.width = 2;
    dsc.round_start = 1;
    dsc.round_end = 1;
    for (size_t i = 0; i + 1 < count; i++) {
        dsc.p1.x = ox + (int32_t)pts[i].x * w / 320;
        dsc.p1.y = oy + (int32_t)pts[i].y * h / 90;
        dsc.p2.x = ox + (int32_t)pts[i + 1].x * w / 320;
        dsc.p2.y = oy + (int32_t)pts[i + 1].y * h / 90;
        lv_draw_line(layer, &dsc);
    }
}

static void fft_draw(lv_event_t *e) {
    lv_obj_t *obj = lv_event_get_current_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    int32_t w = lv_area_get_width(&area) - 8;
    int32_t h = lv_area_get_height(&area) - 8;
    if (w < 16 || h < 16)
        return;
    int32_t ox = area.x1 + 4;
    int32_t oy = area.y1 + 4;
    draw_curve(layer, lv_color_hex(m3e_series_rgb(M3E_SERIES_BED)), X_CURVE,
               sizeof(X_CURVE) / sizeof(X_CURVE[0]), ox, oy, w, h);
    draw_curve(layer, lv_color_hex(m3e_series_rgb(M3E_SERIES_T1)), Y_CURVE,
               sizeof(Y_CURVE) / sizeof(Y_CURVE[0]), ox, oy, w, h);
}

bool ps_calibrate_shaper_graph_enabled(void) {
    char value[24];
    if (!ps_ui_cfg_get("features.shaper_graph", value, sizeof(value)))
        return true;
    return strcmp(value, "false") != 0 && strcmp(value, "0") != 0;
}

lv_obj_t *ps_calibrate_fft_curve_create(lv_obj_t *parent) {
    lv_obj_t *curve = lv_obj_create(parent);
    if (!curve)
        return NULL;
    lv_obj_set_size(curve, LV_PCT(100), 60);
    lv_obj_set_scrollable(curve, false);
    lv_obj_set_clickable(curve, false);
    ps_ui_pad(curve, 0, 0, 0);
    m3e_style_apply_fill(curve, M3E_ROLE_SURFACE_LOW);
    m3e_style_apply_outline(curve, M3E_ROLE_OUTLINE_VARIANT);
    m3e_style_apply_shape(curve, M3E_SHAPE_MD);
    lv_obj_add_event_cb(curve, fft_draw, LV_EVENT_DRAW_MAIN, NULL);
    return curve;
}

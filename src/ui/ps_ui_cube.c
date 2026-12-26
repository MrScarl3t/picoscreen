/*
 * Purpose: Shared isometric cube glyph used for gcode thumbnails.
 * Ownership: Creates a private LVGL object under the caller's parent.
 * Threading: UI thread only; draws during LVGL render, no state.
 * Lifetime: LVGL owns the object; no heap allocation beyond LVGL.
 * Related: ui/ps_ui_util.h, ui/screens/ps_home_library.c, ui/screens/ps_print_files.c
 */
#include "ui/ps_ui_util.h"

static void cube_draw(lv_event_t *e) {
    static const uint8_t edges[][2] = {
        {0, 1}, {1, 2}, {2, 3}, {3, 0}, {1, 4}, {2, 5}, {3, 6}, {4, 5}, {5, 6},
    };
    lv_obj_t *obj = lv_event_get_current_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    int32_t size = lv_area_get_width(&a);
    if (size < 8)
        return;

    int32_t max_span = ps_ui_m3_scale_px(64);
    int32_t span = LV_MIN(size * 3 / 4, max_span);
    int32_t cx = a.x1 + size / 2;
    int32_t top = a.y1 + (size - span) / 2;
    int32_t left = cx - span / 2;
    int32_t right = cx + span / 2;
    int32_t upper = top + span / 4;
    int32_t lower = top + span * 3 / 4;
    const lv_point_precise_t points[] = {
        {cx, top},      {right, upper},   {cx, top + span / 2}, {left, upper},
        {right, lower}, {cx, top + span}, {left, lower},
    };

    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = ps_ui_m3_role_color(PS_UI_M3_ROLE_PRIMARY);
    line.width = LV_MAX(1, span / 24);
    line.round_start = 1;
    line.round_end = 1;
    for (size_t i = 0; i < sizeof(edges) / sizeof(edges[0]); i++) {
        line.p1 = points[edges[i][0]];
        line.p2 = points[edges[i][1]];
        lv_draw_line(layer, &line);
    }
}

lv_obj_t *ps_ui_cube(lv_obj_t *parent, int32_t size) {
    if (!parent || size <= 0)
        return NULL;
    lv_obj_t *cube = lv_obj_create(parent);
    if (!cube)
        return NULL;
    lv_obj_set_size(cube, size, size);
    lv_obj_set_scrollable(cube, false);
    ps_ui_transparent(cube);
    lv_obj_add_event_cb(cube, cube_draw, LV_EVENT_DRAW_MAIN, NULL);
    return cube;
}

/*
 * Purpose: Shared isometric cube glyph used for gcode thumbnails.
 * Ownership: Creates a private LVGL object under the caller's parent.
 * Threading: UI thread only; draws during LVGL render, no state.
 * Lifetime: LVGL owns the object; no heap allocation beyond LVGL.
 * Related: ui/ps_ui_util.h, ui/screens/ps_home_library.c, ui/screens/ps_print_files.c
 */
#include "ui/ps_ui_util.h"

#include "ui/widgets/ps_ui_widgets.h"
static void cube_tri(lv_layer_t *layer, lv_color_t color, lv_opa_t opa, int x1, int y1, int x2,
                     int y2, int x3, int y3) {
    lv_draw_triangle_dsc_t dsc;
    lv_draw_triangle_dsc_init(&dsc);
    dsc.base.layer = layer;
    dsc.color = color;
    dsc.opa = opa;
    dsc.p[0].x = x1;
    dsc.p[0].y = y1;
    dsc.p[1].x = x2;
    dsc.p[1].y = y2;
    dsc.p[2].x = x3;
    dsc.p[2].y = y3;
    lv_draw_triangle(layer, &dsc);
}

static void cube_draw(lv_event_t *e) {
    lv_obj_t *obj = lv_event_get_current_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    int x = a.x1;
    int y = a.y1;
    int w = lv_area_get_width(&a);
    int h = lv_area_get_height(&a);
    int cx = x + w / 2;
    int top = y + 1;
    int mid = y + h * 3 / 10;
    int mid2 = y + h * 55 / 100;
    int low = y + h * 8 / 10;
    int bot = y + h - 1;
    lv_color_t c = ps_ui_m3_role_color(PS_UI_M3_ROLE_PRIMARY);
    cube_tri(layer, c, LV_OPA_50, cx, top, x + w - 2, mid, cx, mid2);
    cube_tri(layer, c, LV_OPA_50, cx, top, cx, mid2, x + 2, mid);
    cube_tri(layer, c, LV_OPA_30, x + 2, mid, cx, mid2, cx, bot);
    cube_tri(layer, c, LV_OPA_30, x + 2, mid, cx, bot, x + 2, low);
    cube_tri(layer, c, LV_OPA_70, x + w - 2, mid, cx, mid2, cx, bot);
    cube_tri(layer, c, LV_OPA_70, x + w - 2, mid, cx, bot, x + w - 2, low);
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

/*
 * Purpose: Monochrome vector navigation icons drawn with LVGL draw primitives.
 * Ownership: Creates children of the caller's parent; no module state.
 * Threading: Single UI thread only.
 * Lifetime: Returned objects belong to the LVGL tree.
 * Related: m3e/m3e_icon.h, m3e_nav.c, m3e_tokens.h
 */
#include "m3e/m3e_icon.h"

typedef struct {
    int32_t x;
    int32_t y;
    int32_t scale;
} icon_grid;

static int32_t gx(const icon_grid *g, int32_t v) {
    return g->x + v * g->scale;
}

static int32_t gy(const icon_grid *g, int32_t v) {
    return g->y + v * g->scale;
}

static void seg(lv_layer_t *layer, lv_color_t color, lv_opa_t opa, int32_t width, int32_t x1,
                int32_t y1, int32_t x2, int32_t y2) {
    lv_draw_line_dsc_t dsc;
    lv_draw_line_dsc_init(&dsc);
    dsc.color = color;
    dsc.opa = opa;
    dsc.width = width;
    dsc.round_start = 1;
    dsc.round_end = 1;
    dsc.p1.x = x1;
    dsc.p1.y = y1;
    dsc.p2.x = x2;
    dsc.p2.y = y2;
    lv_draw_line(layer, &dsc);
}

static void ring(lv_layer_t *layer, lv_color_t color, lv_opa_t opa, int32_t width, int32_t cx,
                 int32_t cy, int32_t radius) {
    lv_draw_arc_dsc_t dsc;
    lv_draw_arc_dsc_init(&dsc);
    dsc.color = color;
    dsc.opa = opa;
    dsc.width = width;
    dsc.center.x = cx;
    dsc.center.y = cy;
    dsc.radius = (uint16_t)radius;
    dsc.start_angle = 0;
    dsc.end_angle = 360;
    dsc.rounded = 1;
    lv_draw_arc(layer, &dsc);
}

static void dot(lv_layer_t *layer, lv_color_t color, lv_opa_t opa, int32_t cx, int32_t cy,
                int32_t radius) {
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = color;
    dsc.bg_opa = opa;
    dsc.radius = LV_RADIUS_CIRCLE;
    lv_area_t area;
    area.x1 = cx - radius;
    area.y1 = cy - radius;
    area.x2 = cx + radius;
    area.y2 = cy + radius;
    lv_draw_rect(layer, &dsc, &area);
}

static void draw_path(lv_layer_t *layer, lv_color_t color, lv_opa_t opa, int32_t width,
                      const icon_grid *g, const int32_t *pts, int32_t count, bool close) {
    for (int32_t i = 0; i + 1 < count; i++)
        seg(layer, color, opa, width, gx(g, pts[i * 2]), gy(g, pts[i * 2 + 1]),
            gx(g, pts[(i + 1) * 2]), gy(g, pts[(i + 1) * 2 + 1]));
    if (close && count > 2)
        seg(layer, color, opa, width, gx(g, pts[(count - 1) * 2]), gy(g, pts[(count - 1) * 2 + 1]),
            gx(g, pts[0]), gy(g, pts[1]));
}

static void draw_home(lv_layer_t *layer, lv_color_t c, lv_opa_t opa, int32_t w,
                      const icon_grid *g) {
    static const int32_t roof[] = {3, 11, 12, 3, 21, 11};
    static const int32_t walls[] = {5, 10, 5, 21, 19, 21, 19, 10};
    draw_path(layer, c, opa, w, g, roof, 3, false);
    draw_path(layer, c, opa, w, g, walls, 4, false);
    seg(layer, c, opa, w, gx(g, 10), gy(g, 21), gx(g, 10), gy(g, 15));
    seg(layer, c, opa, w, gx(g, 14), gy(g, 21), gx(g, 14), gy(g, 15));
    seg(layer, c, opa, w, gx(g, 10), gy(g, 15), gx(g, 14), gy(g, 15));
}

static void draw_spool(lv_layer_t *layer, lv_color_t c, lv_opa_t opa, int32_t w,
                       const icon_grid *g) {
    int32_t cx = gx(g, 12);
    int32_t cy = gy(g, 12);
    int32_t u = g->scale;
    ring(layer, c, opa, w, cx, cy, 9 * u);
    ring(layer, c, opa, w, cx, cy, 3 * u);
}

static void draw_print(lv_layer_t *layer, lv_color_t c, lv_opa_t opa, int32_t w,
                       const icon_grid *g) {
    static const int32_t lid[] = {6, 9, 6, 4, 18, 4, 18, 9};
    static const int32_t body[] = {4, 9, 20, 9, 20, 18, 4, 18};
    static const int32_t tray[] = {8, 18, 8, 21, 16, 21, 16, 18};
    draw_path(layer, c, opa, w, g, lid, 4, false);
    draw_path(layer, c, opa, w, g, body, 4, false);
    draw_path(layer, c, opa, w, g, tray, 4, false);
}

static void draw_terminal(lv_layer_t *layer, lv_color_t c, lv_opa_t opa, int32_t w,
                          const icon_grid *g) {
    static const int32_t chevron[] = {4, 7, 10, 12, 4, 17};
    draw_path(layer, c, opa, w, g, chevron, 3, false);
    seg(layer, c, opa, w, gx(g, 12), gy(g, 17), gx(g, 20), gy(g, 17));
}

static void draw_code(lv_layer_t *layer, lv_color_t c, lv_opa_t opa, int32_t w,
                      const icon_grid *g) {
    static const int32_t left[] = {8, 6, 3, 12, 8, 18};
    static const int32_t right[] = {16, 6, 21, 12, 16, 18};
    static const int32_t slash[] = {14, 5, 10, 19};
    draw_path(layer, c, opa, w, g, left, 3, false);
    draw_path(layer, c, opa, w, g, right, 3, false);
    draw_path(layer, c, opa, w, g, slash, 2, false);
}

static void draw_gear(lv_layer_t *layer, lv_color_t c, lv_opa_t opa, int32_t w,
                      const icon_grid *g) {
    static const int32_t dirs[8][2] = {{1000, 0},  {707, 707},   {0, 1000},  {-707, 707},
                                       {-1000, 0}, {-707, -707}, {0, -1000}, {707, -707}};
    int32_t cx = gx(g, 12);
    int32_t cy = gy(g, 12);
    int32_t u = g->scale;
    ring(layer, c, opa, w, cx, cy, 7 * u);
    for (int32_t i = 0; i < 8; i++) {
        int32_t dx = dirs[i][0];
        int32_t dy = dirs[i][1];
        seg(layer, c, opa, w, cx + (7 * u * dx) / 1000, cy + (7 * u * dy) / 1000,
            cx + (10 * u * dx) / 1000, cy + (10 * u * dy) / 1000);
    }
    dot(layer, c, opa, cx, cy, 2 * u);
}

static void icon_draw(lv_event_t *e) {
    lv_obj_t *obj = lv_event_get_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    if (obj == NULL || layer == NULL)
        return;
    m3e_icon_id_t id = (m3e_icon_id_t)(uintptr_t)lv_obj_get_user_data(obj);
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    int32_t size = area.x2 - area.x1 + 1;
    if (size <= 2)
        return;
    int32_t stroke = size / 10;
    if (stroke < 2)
        stroke = 2;
    lv_color_t color = lv_obj_get_style_text_color(obj, LV_PART_MAIN);
    lv_opa_t opa = lv_obj_get_style_text_opa(obj, LV_PART_MAIN);
    icon_grid g;
    g.scale = (size - stroke - 2) / 20;
    if (g.scale < 1)
        g.scale = 1;
    g.x = area.x1 + (size - 20 * g.scale) / 2 - 2 * g.scale;
    g.y = area.y1 + (size - 20 * g.scale) / 2 - 2 * g.scale;

    switch (id) {
    case M3E_ICON_HOME:
        draw_home(layer, color, opa, stroke, &g);
        break;
    case M3E_ICON_SPOOL:
        draw_spool(layer, color, opa, stroke, &g);
        break;
    case M3E_ICON_PRINT:
        draw_print(layer, color, opa, stroke, &g);
        break;
    case M3E_ICON_TERMINAL:
        draw_terminal(layer, color, opa, stroke, &g);
        break;
    case M3E_ICON_GEAR:
        draw_gear(layer, color, opa, stroke, &g);
        break;
    case M3E_ICON_CODE:
        draw_code(layer, color, opa, stroke, &g);
        break;
    case M3E_ICON_PULSE: {
        static const int32_t pulse[] = {2, 12, 7, 12, 10, 5, 14, 19, 17, 12, 22, 12};
        draw_path(layer, color, opa, stroke, &g, pulse, 6, false);
        break;
    }
    case M3E_ICON_INFO:
        ring(layer, color, opa, stroke, gx(&g, 12), gy(&g, 12), 9 * g.scale);
        dot(layer, color, opa, gx(&g, 12), gy(&g, 8), g.scale);
        seg(layer, color, opa, stroke, gx(&g, 12), gy(&g, 12), gx(&g, 12), gy(&g, 17));
        break;
    case M3E_ICON_LOCK: {
        static const int32_t body[] = {5, 11, 19, 11, 19, 21, 5, 21};
        static const int32_t shackle[] = {8, 11, 8, 6, 10, 4, 14, 4, 16, 6, 16, 11};
        draw_path(layer, color, opa, stroke, &g, body, 4, true);
        draw_path(layer, color, opa, stroke, &g, shackle, 6, false);
        dot(layer, color, opa, gx(&g, 12), gy(&g, 16), g.scale);
        break;
    }
    case M3E_ICON_CHAMBER: {
        static const int32_t enclosure[] = {4, 4, 20, 4, 20, 20, 4, 20};
        static const int32_t thermometer[] = {12, 8, 12, 15};
        draw_path(layer, color, opa, stroke, &g, enclosure, 4, true);
        draw_path(layer, color, opa, stroke, &g, thermometer, 2, false);
        dot(layer, color, opa, gx(&g, 12), gy(&g, 15), 2 * g.scale);
        break;
    }
    default:
        break;
    }
}

lv_obj_t *m3e_icon_create(lv_obj_t *parent, m3e_icon_id_t id, int32_t size, m3e_role_t role) {
    if (parent == NULL)
        return NULL;
    if (size < 8)
        size = 8;
    lv_obj_t *icon = lv_obj_create(parent);
    lv_obj_set_clickable(icon, false);
    lv_obj_set_scrollable(icon, false);
    lv_obj_set_size(icon, size, size);
    lv_obj_set_style_bg_opa(icon, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(icon, 0, 0);
    lv_obj_set_style_pad_all(icon, 0, 0);
    m3e_style_apply_fg(icon, role);
    lv_obj_set_user_data(icon, (void *)(uintptr_t)id);
    lv_obj_add_event_cb(icon, icon_draw, LV_EVENT_DRAW_MAIN, NULL);
    return icon;
}

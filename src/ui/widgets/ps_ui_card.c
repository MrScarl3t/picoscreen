/*
 * Purpose: builds cards, vector icons, tonal badges, overlays, and snackbars.
 * Ownership: widget objects belong to the caller's LVGL tree; snackbar owns its state.
 * Threading: single UI thread only; LVGL object helpers are not reentrant.
 * Allocation/lifetime: LVGL-owned; snackbar state and timer freed on delete.
 * Related: ui/widgets/ps_ui_card.h, ui/ps_ui_m3.h, core/ps_ui_palette.h
 */
#include "ui/widgets/ps_ui_card.h"

#include "core/ps_ui_palette.h"
#include "ui/ps_ui_m3.h"

#include <stdint.h>

/* -------------------------------------------------------------------------- */
/* Card                                                                       */
/* -------------------------------------------------------------------------- */

void ps_ui_m3_allow_child_shadows(lv_obj_t *obj, int32_t ext_px) {
    if (!obj)
        return;
    lv_obj_set_overflow_visible(obj, true);
    lv_obj_set_ext_draw_size(obj, ext_px);
    lv_obj_refresh_ext_draw_size(obj);
}

static void pad_all(lv_obj_t *obj, int32_t pad) {
    ps_ui_m3_num(obj, LV_STYLE_PAD_LEFT, pad, 0);
    ps_ui_m3_num(obj, LV_STYLE_PAD_RIGHT, pad, 0);
    ps_ui_m3_num(obj, LV_STYLE_PAD_TOP, pad, 0);
    ps_ui_m3_num(obj, LV_STYLE_PAD_BOTTOM, pad, 0);
}

static lv_obj_t *card_slot_create(lv_obj_t *card, int32_t height, bool grow) {
    lv_obj_t *slot = lv_obj_create(card);
    if (!slot)
        return NULL;
    lv_obj_set_scrollable(slot, false);
    lv_obj_set_width(slot, LV_PCT(100));
    lv_obj_set_height(slot, height);
    ps_ui_m3_num(slot, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    ps_ui_m3_num(slot, LV_STYLE_BORDER_WIDTH, 0, 0);
    pad_all(slot, 0);
    lv_obj_set_flex_flow(slot, LV_FLEX_FLOW_COLUMN);
    ps_ui_m3_num(slot, LV_STYLE_PAD_ROW, ps_ui_m3_space(1), 0);
    if (grow)
        lv_obj_set_flex_grow(slot, 1);
    return slot;
}

lv_obj_t *ps_ui_m3_card_create(lv_obj_t *parent, ps_ui_m3_card_variant_t variant) {
    if (!parent)
        return NULL;
    lv_obj_t *card = lv_obj_create(parent);
    if (!card)
        return NULL;
    lv_obj_set_scrollable(card, false);
    lv_obj_set_size(card, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    int32_t compact = ps_ui_m3_compact() ? 1 : 0;
    pad_all(card, ps_ui_m3_space(compact ? 2 : 3));
    ps_ui_m3_num(card, LV_STYLE_PAD_ROW, ps_ui_m3_space(2), 0);
    if (variant == PS_UI_M3_CARD_OUTLINED) {
        ps_ui_m3_apply_bg(card, PS_UI_M3_ROLE_SURFACE);
    } else if (variant == PS_UI_M3_CARD_ELEVATED) {
        ps_ui_m3_apply_bg(card, PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH);
        ps_ui_m3_num(card, LV_STYLE_SHADOW_WIDTH, ps_ui_m3_scale_px(16), 0);
        ps_ui_m3_num(card, LV_STYLE_SHADOW_OPA, LV_OPA_20, 0);
        ps_ui_m3_num(card, LV_STYLE_SHADOW_OFFSET_Y, ps_ui_m3_scale_px(4), 0);
        ps_ui_m3_role(card, LV_STYLE_SHADOW_COLOR, PS_UI_M3_ROLE_SHADOW, 0);
    } else {
        ps_ui_m3_apply_bg(card, PS_UI_M3_ROLE_SURFACE_CONTAINER);
    }
    if (variant != PS_UI_M3_CARD_ELEVATED)
        ps_ui_m3_num(card, LV_STYLE_SHADOW_WIDTH, 0, 0);
    if (variant == PS_UI_M3_CARD_OUTLINED) {
        ps_ui_m3_apply_outline(card, PS_UI_M3_ROLE_OUTLINE_VARIANT);
        ps_ui_m3_num(card, LV_STYLE_BORDER_WIDTH, 1, 0);
        ps_ui_m3_num(card, LV_STYLE_BORDER_OPA, LV_OPA_COVER, 0);
        ps_ui_m3_role(card, LV_STYLE_BORDER_COLOR, PS_UI_M3_ROLE_OUTLINE_VARIANT, 0);
    } else {
        ps_ui_m3_num(card, LV_STYLE_BORDER_WIDTH, 0, 0);
    }
    ps_ui_m3_num(card, LV_STYLE_RADIUS, ps_ui_m3_scale_px(compact ? 18 : 22), 0);
    ps_ui_m3_num(card, LV_STYLE_CLIP_CORNER, 0, 0);
    if (!card_slot_create(card, LV_SIZE_CONTENT, false)) {
        lv_obj_delete(card);
        return NULL;
    }
    lv_obj_t *body = card_slot_create(card, LV_SIZE_CONTENT, true);
    if (!body) {
        lv_obj_delete(card);
        return NULL;
    }
    if (!card_slot_create(card, LV_SIZE_CONTENT, false)) {
        lv_obj_delete(card);
        return NULL;
    }
    ps_ui_m3_allow_child_shadows(body, ps_ui_m3_scale_px(18));
    return card;
}

lv_obj_t *ps_ui_m3_card_header(lv_obj_t *card) {
    return card ? lv_obj_get_child(card, 0) : NULL;
}

lv_obj_t *ps_ui_m3_card_body(lv_obj_t *card) {
    return card ? lv_obj_get_child(card, 1) : NULL;
}

lv_obj_t *ps_ui_m3_card_footer(lv_obj_t *card) {
    return card ? lv_obj_get_child(card, 2) : NULL;
}

lv_obj_t *ps_ui_m3_card_set_title(lv_obj_t *card, const char *title) {
    lv_obj_t *header = ps_ui_m3_card_header(card);
    if (!header)
        return NULL;
    lv_obj_t *label = lv_obj_get_child(header, 0);
    if (label) {
        lv_label_set_text(label, title ? title : "");
        return label;
    }
    return ps_ui_m3_label_create(header, title, PS_UI_M3_TEXT_TITLE, PS_UI_M3_ROLE_ON_SURFACE);
}

/* -------------------------------------------------------------------------- */
/* Icon                                                                       */
/* -------------------------------------------------------------------------- */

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
    ps_ui_m3_icon_id_t id = (ps_ui_m3_icon_id_t)(uintptr_t)lv_obj_get_user_data(obj);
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
    case PS_UI_M3_ICON_HOME:
        draw_home(layer, color, opa, stroke, &g);
        break;
    case PS_UI_M3_ICON_SPOOL:
        draw_spool(layer, color, opa, stroke, &g);
        break;
    case PS_UI_M3_ICON_PRINT:
        draw_print(layer, color, opa, stroke, &g);
        break;
    case PS_UI_M3_ICON_TERMINAL:
        draw_terminal(layer, color, opa, stroke, &g);
        break;
    case PS_UI_M3_ICON_GEAR:
        draw_gear(layer, color, opa, stroke, &g);
        break;
    case PS_UI_M3_ICON_CODE:
        draw_code(layer, color, opa, stroke, &g);
        break;
    case PS_UI_M3_ICON_PULSE: {
        static const int32_t pulse[] = {2, 12, 7, 12, 10, 5, 14, 19, 17, 12, 22, 12};
        draw_path(layer, color, opa, stroke, &g, pulse, 6, false);
        break;
    }
    case PS_UI_M3_ICON_INFO:
        ring(layer, color, opa, stroke, gx(&g, 12), gy(&g, 12), 9 * g.scale);
        dot(layer, color, opa, gx(&g, 12), gy(&g, 8), g.scale);
        seg(layer, color, opa, stroke, gx(&g, 12), gy(&g, 12), gx(&g, 12), gy(&g, 17));
        break;
    case PS_UI_M3_ICON_LOCK: {
        static const int32_t body[] = {5, 11, 19, 11, 19, 21, 5, 21};
        static const int32_t shackle[] = {8, 11, 8, 6, 10, 4, 14, 4, 16, 6, 16, 11};
        draw_path(layer, color, opa, stroke, &g, body, 4, true);
        draw_path(layer, color, opa, stroke, &g, shackle, 6, false);
        dot(layer, color, opa, gx(&g, 12), gy(&g, 16), g.scale);
        break;
    }
    case PS_UI_M3_ICON_CHAMBER: {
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

lv_obj_t *ps_ui_m3_icon_create(lv_obj_t *parent, ps_ui_m3_icon_id_t id, int32_t size,
                               ps_ui_m3_color_role_t role) {
    if (parent == NULL)
        return NULL;
    if (size < 8)
        size = 8;
    lv_obj_t *icon = lv_obj_create(parent);
    if (!icon)
        return NULL;
    lv_obj_set_clickable(icon, false);
    lv_obj_set_scrollable(icon, false);
    lv_obj_set_size(icon, size, size);
    ps_ui_m3_num(icon, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    ps_ui_m3_num(icon, LV_STYLE_BORDER_WIDTH, 0, 0);
    pad_all(icon, 0);
    ps_ui_m3_apply_fg(icon, role);
    lv_obj_set_user_data(icon, (void *)(uintptr_t)id);
    if (!lv_obj_add_event_cb(icon, icon_draw, LV_EVENT_DRAW_MAIN, NULL)) {
        lv_obj_delete(icon);
        return NULL;
    }
    return icon;
}

/* -------------------------------------------------------------------------- */
/* Icon badge                                                                 */
/* -------------------------------------------------------------------------- */

static const lv_font_t *badge_glyph_font(int32_t size) {
    if (size >= 34)
        return ps_ui_m3_font_base(16);
    if (size >= 24)
        return ps_ui_m3_font_base(14);
    return ps_ui_m3_font_base(12);
}

/* Badges are pure decoration: they must never swallow the tile's tap. */
static lv_obj_t *badge_base(lv_obj_t *parent, int32_t size) {
    if (!parent)
        return NULL;
    lv_obj_t *badge = lv_obj_create(parent);
    if (!badge)
        return NULL;
    lv_obj_set_scrollable(badge, false);
    lv_obj_set_clickable(badge, false);
    lv_obj_set_event_bubble(badge, true);
    lv_obj_set_size(badge, size, size);
    lv_obj_set_flex_flow(badge, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(badge, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    pad_all(badge, 0);
    ps_ui_m3_num(badge, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_m3_role(badge, LV_STYLE_BG_COLOR, PS_UI_M3_ROLE_PRIMARY_CONTAINER, 0);
    ps_ui_m3_num(badge, LV_STYLE_BG_OPA, LV_OPA_COVER, 0);
    ps_ui_m3_num(badge, LV_STYLE_RADIUS, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_user_data(badge, (void *)(intptr_t)size);
    return badge;
}

static int32_t badge_requested_size(lv_obj_t *badge) {
    int32_t stored = (int32_t)(intptr_t)lv_obj_get_user_data(badge);
    if (stored > 0)
        return stored;
    return lv_obj_get_width(badge);
}

lv_obj_t *ps_ui_m3_icon_badge_create(lv_obj_t *parent, int32_t size) {
    return badge_base(parent, size);
}

lv_obj_t *ps_ui_m3_icon_badge_glyph(lv_obj_t *parent, const char *symbol, int32_t size) {
    lv_obj_t *badge = badge_base(parent, size);
    if (!badge || !symbol)
        return badge;
    lv_obj_t *label = lv_label_create(badge);
    if (!label)
        return badge;
    lv_label_set_text(label, symbol);
    ps_ui_m3_role(label, LV_STYLE_TEXT_COLOR, PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER, 0);
    const lv_font_t *font = ps_ui_m3_font_resolve(badge_glyph_font(size));
    if (font)
        ps_ui_m3_ptr(label, LV_STYLE_TEXT_FONT, font, 0);
    lv_obj_set_clickable(label, false);
    lv_obj_set_event_bubble(label, true);
    return badge;
}

lv_obj_t *ps_ui_m3_icon_badge_icon(lv_obj_t *parent, ps_ui_m3_icon_id_t icon, int32_t size) {
    lv_obj_t *badge = badge_base(parent, size);
    if (!badge || icon == PS_UI_M3_ICON_NONE)
        return badge;
    /* Leave room for the 1x vector grid and its stroke on compact badges. */
    int32_t inner = LV_MAX(size - 12, LV_MIN(size, 24));
    lv_obj_t *glyph = ps_ui_m3_icon_create(badge, icon, inner, PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER);
    if (glyph) {
        lv_obj_set_clickable(glyph, false);
        lv_obj_set_event_bubble(glyph, true);
    }
    return badge;
}

lv_obj_t *ps_ui_m3_icon_badge_swatch(lv_obj_t *parent, uint32_t rgb, int32_t size) {
    lv_obj_t *badge = badge_base(parent, size);
    if (!badge)
        return NULL;
    ps_ui_m3_rgb(badge, LV_STYLE_BG_COLOR, rgb, 0);
    return badge;
}

void ps_ui_m3_icon_badge_set_shape(lv_obj_t *badge, ps_ui_m3_badge_shape_t shape) {
    if (!badge)
        return;
    int32_t size = badge_requested_size(badge);
    if (shape == PS_UI_M3_BADGE_CIRCLE || size <= 0) {
        ps_ui_m3_num(badge, LV_STYLE_RADIUS, LV_RADIUS_CIRCLE, 0);
        return;
    }
    ps_ui_m3_num(badge, LV_STYLE_RADIUS, size * 44 / 100, 0);
}

/* -------------------------------------------------------------------------- */
/* Overlay                                                                    */
/* -------------------------------------------------------------------------- */

lv_obj_t *ps_ui_m3_overlay_create(lv_obj_t *parent, ps_ui_m3_color_role_t bg_role,
                                  ps_ui_m3_shape_t shape, lv_opa_t opacity) {
    if (!parent)
        return NULL;
    lv_obj_t *obj = lv_obj_create(parent);
    if (!obj)
        return NULL;
    int32_t gap = ps_ui_m3_space(1);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_event_bubble(obj, true);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    pad_all(obj, gap);
    ps_ui_m3_num(obj, LV_STYLE_PAD_ROW, gap, 0);
    ps_ui_m3_num(obj, LV_STYLE_PAD_COLUMN, gap, 0);
    ps_ui_m3_num(obj, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_m3_apply_fill(obj, bg_role);
    ps_ui_m3_num(obj, LV_STYLE_BG_OPA, opacity, 0);
    ps_ui_m3_num(obj, LV_STYLE_RADIUS, ps_ui_m3_shape_radius(shape), 0);
    return obj;
}

lv_obj_t *ps_ui_m3_overlay_pill_create(lv_obj_t *parent) {
    return ps_ui_m3_overlay_create(parent, PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH,
                                   PS_UI_M3_SHAPE_FULL, LV_OPA_80);
}

lv_obj_t *ps_ui_m3_overlay_scrim_create(lv_obj_t *parent) {
    return ps_ui_m3_overlay_create(parent, PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH, PS_UI_M3_SHAPE_MD,
                                   LV_OPA_80);
}

/* -------------------------------------------------------------------------- */
/* Snackbar and toast                                                         */
/* -------------------------------------------------------------------------- */

typedef struct {
    lv_timer_t *timer;
    ps_ui_m3_confirm_cb_t action;
    void *user_data;
} snackbar_state_t;

static void snackbar_slide_exec(void *var, int32_t y) {
    ps_ui_m3_num((lv_obj_t *)var, LV_STYLE_TRANSLATE_Y, y, 0);
}

static void snackbar_slide(lv_obj_t *bar, int32_t from, int32_t to, uint32_t ms) {
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, bar);
    lv_anim_set_exec_cb(&anim, snackbar_slide_exec);
    lv_anim_set_values(&anim, from, to);
    lv_anim_set_duration(&anim, ms);
    lv_anim_set_path_cb(&anim, ps_ui_m3_motion_path(PS_UI_M3_SPRING_EFFECTS));
    lv_anim_start(&anim);
}

static int32_t snackbar_slide_distance(lv_obj_t *bar) {
    return lv_obj_get_height(bar) + ps_ui_m3_scale_px(16);
}

static void snackbar_delete_cb(lv_event_t *event) {
    lv_obj_t *bar = lv_event_get_target(event);
    snackbar_state_t *state = lv_event_get_user_data(event);
    if (bar)
        lv_obj_set_user_data(bar, NULL);
    if (!state)
        return;
    if (state->timer)
        lv_timer_delete(state->timer);
    lv_free(state);
}

static void snackbar_delete_elapsed(lv_timer_t *timer) {
    lv_obj_t *bar = lv_timer_get_user_data(timer);
    snackbar_state_t *state = bar ? lv_obj_get_user_data(bar) : NULL;
    if (!bar)
        return;
    if (state)
        state->timer = NULL;
    lv_obj_delete(bar);
}

static void snackbar_dismiss_elapsed(lv_timer_t *timer) {
    lv_obj_t *bar = lv_timer_get_user_data(timer);
    snackbar_state_t *state = bar ? lv_obj_get_user_data(bar) : NULL;
    if (!bar || !state)
        return;
    state->timer = NULL;
    uint32_t exit_ms = ps_ui_m3_motion_duration(PS_UI_M3_SPRING_EFFECTS, 180);
    if (exit_ms)
        state->timer = lv_timer_create(snackbar_delete_elapsed, exit_ms, bar);
    if (!state->timer) {
        lv_obj_delete(bar);
        return;
    }
    lv_timer_set_repeat_count(state->timer, 1);
    /* Keep dismissal independent of the animation list being cleared. */
    snackbar_slide(bar, lv_obj_get_style_translate_y(bar, 0), snackbar_slide_distance(bar),
                   exit_ms);
}

static void snackbar_action_clicked(lv_event_t *event) {
    lv_obj_t *bar = lv_event_get_user_data(event);
    snackbar_state_t *state = bar ? lv_obj_get_user_data(bar) : NULL;
    if (!state)
        return;
    ps_ui_m3_confirm_cb_t callback = state->action;
    void *user_data = state->user_data;
    lv_obj_delete(bar);
    if (callback)
        callback(user_data);
}

static uint32_t snackbar_blend(uint32_t base, uint32_t tint, uint32_t percent) {
    uint32_t rgb = 0;
    for (unsigned shift = 0; shift <= 16; shift += 8) {
        uint32_t from = (base >> shift) & 255U;
        uint32_t to = (tint >> shift) & 255U;
        rgb |= ((from * (100U - percent) + to * percent) / 100U) << shift;
    }
    return rgb;
}

static lv_obj_t *snackbar_button_create(lv_obj_t *parent, const char *label, uint32_t accent,
                                        bool compact) {
    lv_obj_t *btn = lv_button_create(parent);
    if (!btn)
        return NULL;
    lv_obj_set_scrollable(btn, false);
    ps_ui_m3_num(btn, LV_STYLE_MIN_HEIGHT, ps_ui_m3_scale_px(compact ? 32 : 44), 0);
    ps_ui_m3_num(btn, LV_STYLE_MIN_WIDTH, ps_ui_m3_scale_px(compact ? 40 : 64), 0);
    int32_t pad_h = ps_ui_m3_scale_px(compact ? 8 : 16);
    int32_t pad_v = ps_ui_m3_scale_px(compact ? 4 : 8);
    ps_ui_m3_num(btn, LV_STYLE_PAD_LEFT, pad_h, 0);
    ps_ui_m3_num(btn, LV_STYLE_PAD_RIGHT, pad_h, 0);
    ps_ui_m3_num(btn, LV_STYLE_PAD_TOP, pad_v, 0);
    ps_ui_m3_num(btn, LV_STYLE_PAD_BOTTOM, pad_v, 0);
    ps_ui_m3_num(btn, LV_STYLE_SHADOW_WIDTH, 0, 0);
    ps_ui_m3_num(btn, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_m3_num(btn, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    ps_ui_m3_num(btn, LV_STYLE_RADIUS, ps_ui_m3_scale_px(12), 0);
    ps_ui_m3_num(btn, LV_STYLE_OUTLINE_WIDTH, 0, LV_STATE_FOCUSED);
    ps_ui_m3_num(btn, LV_STYLE_OUTLINE_WIDTH, 0, LV_STATE_FOCUS_KEY);
    ps_ui_m3_num(btn, LV_STYLE_OUTLINE_OPA, LV_OPA_TRANSP, LV_STATE_FOCUSED);
    ps_ui_m3_num(btn, LV_STYLE_OUTLINE_OPA, LV_OPA_TRANSP, LV_STATE_FOCUS_KEY);
    ps_ui_m3_num(btn, LV_STYLE_SHADOW_WIDTH, 0, LV_STATE_FOCUSED);
    ps_ui_m3_num(btn, LV_STYLE_SHADOW_WIDTH, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_ext_click_area(btn, ps_ui_m3_scale_px(compact ? 8 : 6));
    lv_obj_t *text = ps_ui_m3_label_create(btn, label ? label : "", PS_UI_M3_TEXT_LABEL,
                                           PS_UI_M3_ROLE_ON_SURFACE);
    if (!text) {
        lv_obj_delete(btn);
        return NULL;
    }
    ps_ui_m3_rgb(text, LV_STYLE_TEXT_COLOR, accent, 0);
    if (compact) {
        const lv_font_t *font = ps_ui_m3_tokens_font_resolve(ps_ui_m3_font_base(10));
        if (font)
            ps_ui_m3_ptr(text, LV_STYLE_TEXT_FONT, font, 0);
    }
    lv_obj_center(text);
    return btn;
}

static void snackbar_align_action(lv_obj_t *bar, lv_obj_t *label, lv_obj_t *button) {
    lv_obj_t *button_label = lv_obj_get_child(button, 0);
    if (!button_label)
        return;
    lv_obj_update_layout(bar);
    lv_area_t message_area, action_area;
    lv_obj_get_coords(label, &message_area);
    lv_obj_get_coords(button_label, &action_area);
    int32_t center_delta = (message_area.y1 + message_area.y2) - (action_area.y1 + action_area.y2);
    ps_ui_m3_num(button, LV_STYLE_TRANSLATE_Y, center_delta / 2, 0);
}

lv_obj_t *ps_ui_m3_snackbar_create(lv_obj_t *parent, const char *text, uint32_t duration_ms,
                                   const char *action_label, ps_ui_m3_confirm_cb_t action,
                                   void *user_data) {
    if (!parent)
        return NULL;
    snackbar_state_t *state = lv_malloc_zeroed(sizeof(*state));
    if (!state)
        return NULL;
    lv_obj_t *bar = lv_obj_create(parent);
    if (!bar) {
        lv_free(state);
        return NULL;
    }
    state->action = action;
    state->user_data = user_data;
    lv_obj_set_user_data(bar, state);
    if (!lv_obj_add_event_cb(bar, snackbar_delete_cb, LV_EVENT_DELETE, state)) {
        lv_obj_set_user_data(bar, NULL);
        lv_obj_delete(bar);
        lv_free(state);
        return NULL;
    }

    bool dark = ps_ui_m3_dark();
    uint32_t seed = ps_ui_m3_tokens_seed();
    uint32_t bg_base =
        dark ? ((230u << 16) | (225u << 8) | 229u) : ((49u << 16) | (48u << 8) | 51u);
    uint32_t bg = snackbar_blend(bg_base, seed, dark ? 14U : 18U);
    uint32_t fg = dark ? ((27u << 16) | (27u << 8) | 31u) : ((245u << 16) | (243u << 8) | 247u);
    uint32_t white = (255u << 16) | (255u << 8) | 255u;
    uint32_t accent = dark ? ps_ui_m3_role_rgb(PS_UI_M3_ROLE_PRIMARY_CONTAINER)
                           : snackbar_blend(seed, white, 42U);
    accent = ps_ui_color_ensure_contrast(accent, bg, 4.5);

    lv_obj_set_scrollable(bar, false);
    lv_obj_set_ignore_layout(bar, true);
    lv_obj_set_size(bar, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    ps_ui_m3_num(bar, LV_STYLE_MAX_WIDTH, LV_PCT(94), 0);
    ps_ui_m3_rgb(bar, LV_STYLE_BG_COLOR, bg, 0);
    ps_ui_m3_num(bar, LV_STYLE_BG_OPA, LV_OPA_COVER, 0);
    ps_ui_m3_num(bar, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_m3_num(bar, LV_STYLE_RADIUS, ps_ui_m3_scale_px(10), 0);
    int32_t pad_h = ps_ui_m3_scale_px(16);
    int32_t pad_v = ps_ui_m3_scale_px(10);
    ps_ui_m3_num(bar, LV_STYLE_PAD_LEFT, pad_h, 0);
    ps_ui_m3_num(bar, LV_STYLE_PAD_RIGHT, pad_h, 0);
    ps_ui_m3_num(bar, LV_STYLE_PAD_TOP, pad_v, 0);
    ps_ui_m3_num(bar, LV_STYLE_PAD_BOTTOM, pad_v, 0);
    ps_ui_m3_num(bar, LV_STYLE_PAD_COLUMN, ps_ui_m3_space(2), 0);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_align(bar, LV_ALIGN_BOTTOM_MID, 0, -ps_ui_m3_scale_px(16));

    lv_obj_t *label = ps_ui_m3_label_create(bar, text ? text : "", PS_UI_M3_TEXT_CAPTION,
                                            PS_UI_M3_ROLE_ON_SURFACE);
    if (!label) {
        lv_obj_delete(bar);
        return NULL;
    }
    int32_t label_max = lv_display_get_horizontal_resolution(lv_obj_get_display(bar)) * 6 / 10;
    ps_ui_m3_num(label, LV_STYLE_MAX_WIDTH, label_max, 0);
    ps_ui_m3_rgb(label, LV_STYLE_TEXT_COLOR, fg, 0);
    if (action_label) {
        bool compact = ps_ui_m3_compact();
        lv_obj_t *button = snackbar_button_create(bar, action_label, accent, compact);
        if (button) {
            snackbar_align_action(bar, label, button);
            if (!lv_obj_add_event_cb(button, snackbar_action_clicked, LV_EVENT_CLICKED, bar))
                lv_obj_delete(button);
        }
    }

    uint32_t enter_ms = ps_ui_m3_motion_duration(PS_UI_M3_SPRING_EFFECTS, 240);
    if (duration_ms) {
        uint32_t wait_ms =
            duration_ms > UINT32_MAX - enter_ms ? UINT32_MAX : duration_ms + enter_ms;
        state->timer = lv_timer_create(snackbar_dismiss_elapsed, wait_ms, bar);
        if (!state->timer) {
            lv_obj_delete(bar);
            return NULL;
        }
        lv_timer_set_repeat_count(state->timer, 1);
    }
    if (enter_ms) {
        lv_obj_update_layout(bar);
        snackbar_slide(bar, snackbar_slide_distance(bar), 0, enter_ms);
    }
    return bar;
}

lv_obj_t *ps_ui_m3_toast_create(lv_obj_t *parent, const char *text, uint32_t duration_ms) {
    return ps_ui_m3_snackbar_create(parent, text, duration_ms, "OK", NULL, NULL);
}

#include "m3_tpl_button.h"
#include <math.h>

typedef struct {
    float height, padding, icon, gap, pressed_corner;
    m3_type_role_t type;
} button_size_t;

static const button_size_t sizes[] = {
    {32, 16, 18, 8, 8, M3_LABEL_LARGE},       {40, 16, 18, 8, 8, M3_LABEL_LARGE},
    {56, 24, 24, 8, 12, M3_TITLE_MEDIUM},     {96, 48, 32, 12, 16, M3_HEADLINE_SMALL},
    {136, 64, 40, 16, 16, M3_HEADLINE_LARGE},
};

static const button_size_t *button_size(const m3_tpl_button_state_t *s) {
    return &sizes[(unsigned)s->cfg.size <= M3_BUTTON_XL ? s->cfg.size : M3_BUTTON_S];
}

static bool blocked(const m3_tpl_button_state_t *s) {
    return s->cfg.disabled || s->cfg.loading;
}

static void refresh_color(m3_tpl_button_state_t *s) {
    const m3_colors_t *c = &s->ctx->colors;
    const m3_button_variant_t variant = s->cfg.variant;
    lv_color_t fill = c->primary;
    s->ink = c->on_primary;
    if (variant == M3_BUTTON_TONAL) {
        fill = c->secondary_container;
        s->ink = c->on_secondary_container;
    } else if (variant != M3_BUTTON_FILLED) {
        fill = c->surface_container_low;
        s->ink = c->primary;
    }
    bool filled = variant != M3_BUTTON_TEXT && variant != M3_BUTTON_OUTLINED;
    lv_opa_t opacity = filled ? LV_OPA_COVER : LV_OPA_TRANSP;
    if (s->cfg.disabled) {
        fill = c->on_surface;
        s->ink = c->on_surface;
        opacity = filled ? M3_DISABLED_CONTAINER : LV_OPA_TRANSP;
    } else if (!s->cfg.loading && (s->hover || s->focused)) {
        lv_opa_t layer = m3_state_alpha(s->focused ? M3_FOCUS : M3_HOVER);
        fill = filled ? lv_color_mix(s->ink, fill, layer) : s->ink;
        opacity = filled ? LV_OPA_COVER : layer;
    }
    m3_density_t d = s->ctx->density;
    lv_obj_set_style_bg_color(s->face, fill, 0);
    lv_obj_set_style_bg_opa(s->face, opacity, 0);
    lv_obj_set_style_border_width(s->face, variant == M3_BUTTON_OUTLINED ? m3_dp(d, 1) : 0, 0);
    lv_obj_set_style_border_color(s->face, s->cfg.disabled ? c->on_surface : c->outline, 0);
    lv_obj_set_style_border_opa(s->face, s->cfg.disabled ? M3_DISABLED_CONTAINER : LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_width(
        s->face, variant == M3_BUTTON_ELEVATED && !s->cfg.disabled ? m3_dp(d, 1) : 0, 0);
    lv_obj_set_style_shadow_offset_y(s->face, m3_dp(d, 1), 0);
    lv_obj_set_style_shadow_opa(s->face, LV_OPA_20, 0);
    lv_obj_set_style_shadow_color(s->face, c->shadow, 0);
    lv_obj_set_style_text_color(s->label, s->ink, 0);
    lv_obj_set_style_text_color(s->icon, s->ink, 0);
    lv_obj_set_style_image_recolor(s->icon, s->ink, 0);
    lv_obj_set_style_image_recolor_opa(s->icon, LV_OPA_COVER, 0);
    lv_obj_set_style_opa(s->row, s->cfg.disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER, 0);
    m3_focus_ring(s->face, d, c->primary, s->focused && !blocked(s));
}

static void draw_loading(lv_event_t *event) {
    m3_tpl_button_state_t *s = lv_event_get_user_data(event);
    if (!s->cfg.loading)
        return;
    lv_area_t bounds;
    lv_obj_get_coords(s->slot, &bounds);
    const int32_t width = lv_area_get_width(&bounds);
    const int32_t height = lv_area_get_height(&bounds);
    const m3_density_t density = s->ctx->density;
    const int32_t margin = m3_dp(density, 1);
    const int32_t left = bounds.x1 + margin;
    const int32_t right = bounds.x2 - margin;
    const int32_t middle = bounds.y1 + height / 2;
    if (width <= 2 * margin || right <= left)
        return;
    const float amplitude = (float)m3_dp(density, 2.5f);
    const float span = (float)(right - left);
    const float phase = (float)s->phase * 0.01745329252f;
    const float step = 12.0f;
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = s->ink;
    line.width = m3_dp(density, 2);
    line.round_start = 1;
    line.round_end = 1;
    lv_layer_t *layer = lv_event_get_layer(event);
    for (int i = 0; i < 12; ++i) {
        const float first = (float)i / step;
        const float second = (float)(i + 1) / step;
        const float angle_a = phase + first * 6.28318530718f * 1.5f;
        const float angle_b = phase + second * 6.28318530718f * 1.5f;
        line.p1.x = (lv_value_precise_t)(left + (int32_t)(span * first));
        line.p1.y = (lv_value_precise_t)(middle + (int32_t)lroundf(sinf(angle_a) * amplitude));
        line.p2.x = (lv_value_precise_t)(left + (int32_t)(span * second));
        line.p2.y = (lv_value_precise_t)(middle + (int32_t)lroundf(sinf(angle_b) * amplitude));
        lv_draw_line(layer, &line);
    }
}

static void update_radius(m3_tpl_button_state_t *s, float progress) {
    const button_size_t *size = button_size(s);
    float radius = m3_lerp(size->height * 0.5F, size->pressed_corner, progress);
    lv_obj_set_style_radius(s->face, m3_dp(s->ctx->density, radius), 0);
}

static void animate(lv_timer_t *timer) {
    m3_tpl_button_state_t *s = lv_timer_get_user_data(timer);
    uint32_t now = lv_tick_get();
    bool spring = m3_spring_step(&s->corner, (float)(now - s->last_tick) / 1000);
    s->last_tick = now;
    update_radius(s, s->corner.position);
    bool ripple = m3_ripple_tick(&s->ripple, now, s->ink, s->ctx->motion == M3_REDUCED);
    bool spinning = s->cfg.loading && s->ctx->motion != M3_REDUCED;
    if (spinning) {
        s->phase = (now % 1200U) * 360U / 1200U;
        lv_obj_invalidate(s->slot);
    }
    if (!spring && !ripple && !spinning)
        lv_timer_pause(timer);
}

static void wake(m3_tpl_button_state_t *s) {
    s->last_tick = lv_tick_get();
    lv_timer_resume(s->clock);
    lv_timer_ready(s->clock);
}

static void press(m3_tpl_button_state_t *s, bool active) {
    if (s->pressed == active)
        return;
    s->pressed = active;
    m3_spring_target(&s->corner, active ? 1 : 0, s->ctx->motion, M3_FAST_SPATIAL);
    if (active)
        m3_ripple_press(&s->ripple, lv_tick_get());
    else
        m3_ripple_release(&s->ripple, lv_tick_get());
    wake(s);
}

static void handle(lv_event_t *event) {
    m3_tpl_button_state_t *s = lv_event_get_user_data(event);
    switch (lv_event_get_code(event)) {
    case LV_EVENT_DELETE:
        lv_timer_delete(s->clock);
        s->clock = NULL;
        s->root = NULL;
        break;
    case LV_EVENT_PRESSED:
        if (!blocked(s))
            press(s, true);
        break;
    case LV_EVENT_PRESS_LOST:
    case LV_EVENT_RELEASED:
        press(s, false);
        break;
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        s->focused = lv_event_get_code(event) == LV_EVENT_FOCUSED;
        refresh_color(s);
        break;
    case LV_EVENT_HOVER_OVER:
    case LV_EVENT_HOVER_LEAVE:
        s->hover = lv_event_get_code(event) == LV_EVENT_HOVER_OVER;
        refresh_color(s);
        break;
    case LV_EVENT_CLICKED:
        if (!blocked(s) && s->cfg.activate)
            s->cfg.activate(s->cfg.user);
        break;
    default:
        break;
    }
}

lv_obj_t *m3_tpl_button_create(lv_obj_t *parent, const m3_context_t *ctx, m3_tpl_button_state_t *s,
                               const m3_tpl_button_cfg_t *cfg) {
    *s = (m3_tpl_button_state_t){.ctx = ctx};
    s->root = m3_box(parent);
    s->face = m3_box(s->root);
    m3_ripple_init(&s->ripple, s->face);
    s->row = m3_box(s->face);
    s->slot = m3_box(s->row);
    s->icon = lv_image_create(s->slot);
    s->label = lv_label_create(s->row);
    lv_obj_center(s->icon);
    lv_obj_set_size(s->row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_center(s->row);
    lv_obj_set_flex_flow(s->row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(s->row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_center(s->face);
    lv_obj_set_overflow_visible(s->root, true);
    lv_obj_add_event_cb(s->slot, draw_loading, LV_EVENT_DRAW_MAIN, s);
    lv_obj_add_event_cb(s->root, handle, LV_EVENT_ALL, s);
    s->clock = lv_timer_create(animate, 16, s);
    m3_tpl_button_sync(s, cfg);
    return s->root;
}

void m3_tpl_button_sync(m3_tpl_button_state_t *s, const m3_tpl_button_cfg_t *cfg) {
    if (!s->root)
        return;
    s->cfg = *cfg;
    if (blocked(s)) {
        press(s, false);
        lv_obj_add_state(s->root, LV_STATE_DISABLED);
    } else {
        lv_obj_remove_state(s->root, LV_STATE_DISABLED);
    }
    const button_size_t *size = button_size(s);
    const m3_density_t d = s->ctx->density;
    lv_obj_set_clickable(s->root, !blocked(s));
    lv_obj_set_click_focusable(s->root, !blocked(s));
    lv_obj_set_style_min_width(s->root, m3_dp(d, 48), 0);
    lv_obj_set_size(s->root, LV_SIZE_CONTENT, m3_dp(d, fmaxf(48, size->height)));
    lv_obj_set_size(s->face, LV_SIZE_CONTENT, m3_dp(d, size->height));
    lv_obj_set_style_pad_hor(s->face, m3_dp(d, size->padding), 0);
    lv_obj_set_style_pad_column(s->row, m3_dp(d, size->gap), 0);
    lv_obj_set_size(s->slot, m3_dp(d, cfg->loading ? 24.0f : size->icon), m3_dp(d, size->icon));
    lv_obj_center(s->icon);
    lv_obj_set_hidden(s->slot, !cfg->icon && !cfg->loading);
    lv_obj_set_hidden(s->icon, !cfg->icon || cfg->loading);
    if (cfg->icon)
        lv_image_set_src(s->icon, cfg->icon);
    lv_label_set_text(s->label, cfg->label ? cfg->label : "");
    lv_obj_set_hidden(s->label, cfg->loading);
    m3_type_apply(s->label, d, size->type, false);
    refresh_color(s);
    update_radius(s, s->corner.position);
    wake(s);
}

void m3_tpl_button_destroy(m3_tpl_button_state_t *s) {
    if (s->root)
        lv_obj_delete(s->root);
}

static void free_demo(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

typedef struct {
    const char *label;
    m3_button_variant_t variant;
    m3_button_size_t size;
    bool check, disabled, loading;
} button_demo_item_t;

void m3_tpl_button_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const button_demo_item_t items[] = {
        {"Filled", M3_BUTTON_FILLED, M3_BUTTON_M, false, false, false},
        {"Tonal", M3_BUTTON_TONAL, M3_BUTTON_S, true, false, false},
        {"Outlined", M3_BUTTON_OUTLINED, M3_BUTTON_S, false, false, false},
        {"Elevated", M3_BUTTON_ELEVATED, M3_BUTTON_S, false, false, false},
        {"Text", M3_BUTTON_TEXT, M3_BUTTON_S, false, false, true},
        {"Disabled", M3_BUTTON_ELEVATED, M3_BUTTON_S, false, true, false},
    };
    lv_obj_t *wrap = m3_box(stage);
    lv_obj_set_width(wrap, lv_pct(100));
    lv_obj_set_height(wrap, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(wrap, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(wrap, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(wrap, m3_dp(ctx->density, 8), 0);
    lv_obj_set_style_pad_row(wrap, m3_dp(ctx->density, 8), 0);
    for (unsigned i = 0; i < sizeof(items) / sizeof(items[0]); ++i) {
        m3_tpl_button_state_t *state = lv_calloc(1, sizeof(*state));
        if (!state)
            return;
        m3_tpl_button_cfg_t cfg = {
            .label = items[i].label,
            .size = items[i].size,
            .variant = items[i].variant,
            .disabled = items[i].disabled,
            .loading = items[i].loading,
        };
        lv_obj_t *button = m3_tpl_button_create(wrap, ctx, state, &cfg);
        if (items[i].check) {
            (void)m3_material_symbol_apply_in_slot(state->icon, M3_MATERIAL_SYMBOL_CHECK,
                                                   ctx->density, state->ink, 18.0f, 18.0f);
            lv_obj_set_hidden(state->slot, false);
            lv_obj_set_hidden(state->icon, false);
        }
        lv_obj_add_event_cb(button, free_demo, LV_EVENT_DELETE, state);
    }
}

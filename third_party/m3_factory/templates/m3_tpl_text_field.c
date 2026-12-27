#include "m3_tpl_text_field.h"

#include <string.h>

static int32_t max_i32(int32_t a, int32_t b) {
    return a > b ? a : b;
}

static float fraction(float value) {
    return value < 0.f ? 0.f : value > 1.f ? 1.f : value;
}

static bool outlined(const m3_tpl_text_field_state_t *state) {
    return state->cfg.variant == M3_TEXT_FIELD_OUTLINED;
}

const char *m3_tpl_text_field_get_text(const m3_tpl_text_field_state_t *state) {
    return state->text ? state->text : "";
}

static bool continuation(char byte) {
    unsigned char value = (unsigned char)byte;
    return value >= 128 && value < 192;
}

static uint32_t boundary(const m3_tpl_text_field_state_t *state, uint32_t offset) {
    const char *text = m3_tpl_text_field_get_text(state);
    if (offset >= state->length)
        return state->length;
    while (offset > 0 && continuation(text[offset]))
        offset--;
    return offset;
}

static uint32_t next_boundary(const m3_tpl_text_field_state_t *state, uint32_t offset) {
    const char *text = m3_tpl_text_field_get_text(state);
    if (offset == state->length)
        return offset;
    do {
        offset++;
    } while (offset < state->length && continuation(text[offset]));
    return offset;
}

static int32_t cursor_x(const m3_tpl_text_field_state_t *state, uint32_t offset) {
    uint32_t character = 0;
    for (uint32_t byte = 0; byte < offset; byte = next_boundary(state, byte)) {
        ++character;
    }
    lv_point_t position;
    lv_label_get_letter_pos(state->value, character, &position);
    return position.x;
}

static void position_editor(m3_tpl_text_field_state_t *state) {
    m3_density_t d = state->ctx->density;
    int32_t caret_width = max_i32(1, m3_dp(d, 1));
    int32_t width = lv_obj_get_content_width(state->viewport);
    int32_t x = cursor_x(state, state->cursor);
    int32_t anchor_x = cursor_x(state, state->anchor);
    int32_t text_end = cursor_x(state, state->length);
    int32_t visible = max_i32(0, width - caret_width);
    state->scroll_x = max_i32(0, state->scroll_x);
    if (x < state->scroll_x)
        state->scroll_x = x;
    if (x - state->scroll_x > visible)
        state->scroll_x = x - visible;
    if (state->scroll_x > max_i32(0, text_end - visible))
        state->scroll_x = max_i32(0, text_end - visible);

    const lv_font_t *font = lv_obj_get_style_text_font(state->value, LV_PART_MAIN);
    int32_t height = lv_font_get_line_height(font);
    int32_t y = (lv_obj_get_content_height(state->viewport) - height) / 2;
    lv_obj_set_pos(state->value, -state->scroll_x, y);
    lv_obj_set_pos(state->caret, x - state->scroll_x, y);
    lv_obj_set_size(state->caret, caret_width, height);
    lv_obj_set_pos(state->selection, (x < anchor_x ? x : anchor_x) - state->scroll_x, y);
    lv_obj_set_size(state->selection, x < anchor_x ? anchor_x - x : x - anchor_x, height);
    lv_obj_set_hidden(state->selection, !state->focused || state->cfg.disabled || x == anchor_x);
    lv_obj_set_hidden(state->caret, !state->focused || state->cfg.disabled ||
                                        state->cfg.read_only || state->anchor != state->cursor);
}

void m3_tpl_text_field_select(m3_tpl_text_field_state_t *state, uint32_t anchor, uint32_t cursor) {
    if (!state->root)
        return;
    state->anchor = boundary(state, anchor);
    state->cursor = boundary(state, cursor);
    position_editor(state);
}

static void editor_resized(lv_event_t *event) {
    m3_tpl_text_field_state_t *state = lv_event_get_user_data(event);
    position_editor(state);
}

static int32_t resting_inset(const m3_tpl_text_field_state_t *state) {
    m3_density_t d = state->ctx->density;
    return m3_dp(d, 16) + (state->cfg.leading_icon ? m3_dp(d, 24) + m3_dp(d, 8) : 0);
}

static void place_label(m3_tpl_text_field_state_t *state) {
    m3_density_t d = state->ctx->density;
    float amount = fraction(state->spatial.position);
    int32_t large = lv_font_get_line_height(lv_obj_get_style_text_font(state->label, LV_PART_MAIN));
    int32_t small =
        lv_font_get_line_height(lv_obj_get_style_text_font(state->floating, LV_PART_MAIN));
    int32_t start_x = resting_inset(state);
    int32_t end_x = outlined(state) ? m3_dp(d, 16) : start_x;
    int32_t end_y = outlined(state) ? 0 : m3_dp(d, 6) + small / 2;
    int32_t x = (int32_t)m3_lerp((float)start_x, (float)end_x, amount);
    int32_t y = (int32_t)m3_lerp((float)(state->field_height / 2), (float)end_y, amount);
    lv_opa_t alpha = state->cfg.disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER;

    {
        const int32_t label_position_y = y - large / 2;
        lv_obj_set_pos(state->label, x, label_position_y);
    }
    {
        const int32_t floating_position_y = y - small / 2;
        lv_obj_set_pos(state->floating, x, floating_position_y);
    }
    lv_obj_set_style_text_opa(state->label, (lv_opa_t)((1.f - amount) * (float)alpha), 0);
    lv_obj_set_style_text_opa(state->floating, (lv_opa_t)(amount * (float)alpha), 0);
    lv_obj_invalidate(state->plate);
}

static lv_color_t accent(const m3_tpl_text_field_state_t *state) {
    return m3_field_accent(&state->ctx->colors, state->cfg.error, true, false);
}

static void apply_effects(m3_tpl_text_field_state_t *state) {
    const m3_colors_t *colors = &state->ctx->colors;
    lv_opa_t intensity = (lv_opa_t)(fraction(state->effects.position) * (float)LV_OPA_COVER);
    lv_color_t idle =
        state->cfg.error && !state->cfg.disabled ? colors->error : colors->on_surface_variant;
    lv_color_t ink = lv_color_mix(accent(state), idle, intensity);
    if (state->cfg.disabled)
        ink = colors->on_surface;
    lv_obj_set_style_text_color(state->label, ink, 0);
    lv_obj_set_style_text_color(state->floating, ink, 0);
    lv_obj_set_style_bg_opa(state->caret, intensity, 0);
    lv_obj_invalidate(state->plate);
}

static void draw_fill(lv_event_t *event) {
    m3_tpl_text_field_state_t *state = lv_event_get_user_data(event);
    if (outlined(state))
        return;
    const m3_density_t d = state->ctx->density;
    const m3_colors_t *colors = &state->ctx->colors;
    lv_area_t area;
    lv_obj_get_coords(state->plate, &area);
    if (lv_area_get_width(&area) <= 0 || lv_area_get_height(&area) <= 0)
        return;
    m3_field_paint_t paint = {
        .variant = M3_FIELD_FILLED,
        .fill = state->cfg.disabled ? colors->on_surface : colors->surface_container_highest,
        .surface = colors->surface,
        .fill_opa = state->cfg.disabled ? M3_DISABLED_CONTAINER : LV_OPA_COVER,
        .show_underline = false,
    };
    m3_field_draw(lv_event_get_layer(event), &area, d, &paint);
}

static void draw_outline(lv_event_t *event) {
    m3_tpl_text_field_state_t *state = lv_event_get_user_data(event);
    if (!outlined(state))
        return;

    lv_area_t area;
    lv_obj_get_coords(state->plate, &area);
    if (lv_area_get_width(&area) <= 0 || lv_area_get_height(&area) <= 0)
        return;
    m3_density_t d = state->ctx->density;
    const m3_colors_t *colors = &state->ctx->colors;
    float amount = fraction(state->spatial.position);
    lv_opa_t intensity = (lv_opa_t)(fraction(state->effects.position) * (float)LV_OPA_COVER);
    lv_color_t idle = state->cfg.error ? colors->error : colors->outline;
    lv_color_t target = m3_field_accent(colors, state->cfg.error, true, state->cfg.disabled);
    m3_field_paint_t paint = {
        .variant = M3_FIELD_OUTLINED,
        .stroke = state->cfg.disabled ? colors->on_surface : lv_color_mix(target, idle, intensity),
        .stroke_opa = state->cfg.disabled ? M3_DISABLED_CONTAINER : LV_OPA_COVER,
        .stroke_dp = state->focused && !state->cfg.disabled ? M3_FIELD_STROKE_FOCUS_DP
                                                            : M3_FIELD_STROKE_IDLE_DP,
        .show_underline = false,
    };
    m3_field_notch_from_label(state->floating, &area, d, amount > 0.f, &paint.notch_left,
                              &paint.notch_right);
    m3_field_draw(lv_event_get_layer(event), &area, d, &paint);
}

static void wake_clock(m3_tpl_text_field_state_t *state) {
    if (state->ticking)
        return;
    state->ticking = true;
    state->last_tick = lv_tick_get();
    lv_timer_reset(state->clock);
    lv_timer_resume(state->clock);
}

static void tick(lv_timer_t *timer) {
    m3_tpl_text_field_state_t *state = lv_timer_get_user_data(timer);
    uint32_t now = lv_tick_get();
    uint32_t elapsed = now - state->last_tick;
    state->last_tick = now;
    float seconds = (float)(elapsed > 50 ? 50 : elapsed) / 1000.f;
    m3_spring_step(&state->spatial, seconds);
    m3_spring_step(&state->effects, seconds);
    place_label(state);
    apply_effects(state);
    if (state->ripple.active)
        m3_ripple_tick(&state->ripple, now, accent(state), state->ctx->motion == M3_REDUCED);

    if (state->spatial.position == state->spatial.target &&
        state->effects.position == state->effects.target && !state->ripple.active) {
        state->ticking = false;
        lv_timer_pause(timer);
    }
}

static void refresh(m3_tpl_text_field_state_t *state) {
    m3_density_t d = state->ctx->density;
    bool active = state->focused && !state->cfg.disabled;
    bool raised = active || state->length > 0;
    float floating_target = raised ? 1.f : 0.f;
    float effects_target = active ? 1.f : 0.f;
    if (state->spatial.target != floating_target)
        m3_spring_target(&state->spatial, floating_target, state->ctx->motion, M3_FAST_SPATIAL);
    if (state->effects.target != effects_target)
        m3_spring_target(&state->effects, effects_target, state->ctx->motion, M3_FAST_EFFECTS);
    if (state->ctx->motion == M3_REDUCED) {
        state->spatial.position = floating_target;
        state->effects.position = effects_target;
    }
    if (state->spatial.position != floating_target || state->effects.position != effects_target)
        wake_clock(state);

    lv_obj_set_hidden(state->prefix, !raised || !state->cfg.prefix || !*state->cfg.prefix);
    lv_obj_set_hidden(state->suffix, !raised || !state->cfg.suffix || !*state->cfg.suffix);
    m3_focus_ring(state->plate, d, accent(state), active && !outlined(state));
    place_label(state);
    apply_effects(state);
    position_editor(state);
}

static bool replace_range(m3_tpl_text_field_state_t *state, uint32_t first, uint32_t last,
                          const char *insert) {
    size_t count = strlen(insert);
    uint32_t retained = state->length - (last - first);
    if (count > UINT32_MAX - 1U - retained || strpbrk(insert, "\r\n\t"))
        return false;
    const char *old = m3_tpl_text_field_get_text(state);
    uint32_t length = retained + (uint32_t)count;
    char *text = lv_malloc((size_t)length + 1U);
    if (!text)
        return false;
    memcpy(text, old, first);
    memcpy(text + first, insert, count);
    memcpy(text + first + count, old + last, (size_t)(state->length - last) + 1U);
    lv_free(state->text);
    state->text = text;
    state->length = length;
    state->anchor = first + (uint32_t)count;
    state->cursor = state->anchor;
    lv_label_set_text(state->value, text);
    refresh(state);
    return true;
}

bool m3_tpl_text_field_replace_selection(m3_tpl_text_field_state_t *state, const char *text) {
    if (!state->root || !text || state->cfg.disabled || state->cfg.read_only)
        return false;
    uint32_t a = state->anchor;
    uint32_t b = state->cursor;
    if (a == b && !*text)
        return false;
    if (!replace_range(state, a < b ? a : b, a < b ? b : a, text))
        return false;
    if (state->cfg.changed)
        state->cfg.changed(state->text, state->cfg.user);
    return true;
}

static void handle_key(m3_tpl_text_field_state_t *state, uint32_t key) {
    uint32_t a = state->anchor;
    uint32_t b = state->cursor;
    uint32_t first = a < b ? a : b;
    uint32_t last = a < b ? b : a;
    if (key == LV_KEY_LEFT || key == LV_KEY_RIGHT || key == LV_KEY_HOME || key == LV_KEY_END) {
        uint32_t offset = first;
        if (key == LV_KEY_HOME)
            offset = 0;
        if (key == LV_KEY_END)
            offset = state->length;
        if (key == LV_KEY_RIGHT)
            offset = first == last ? next_boundary(state, last) : last;
        if (key == LV_KEY_LEFT && first == last && first > 0)
            offset = boundary(state, first - 1U);
        m3_tpl_text_field_select(state, offset, offset);
        return;
    }
    if (state->cfg.read_only)
        return;
    if (key == LV_KEY_BACKSPACE || key == LV_KEY_DEL) {
        if (first == last && key == LV_KEY_BACKSPACE && first > 0)
            first = boundary(state, first - 1U);
        if (first == last && key == LV_KEY_DEL)
            last = next_boundary(state, last);
        state->anchor = first;
        state->cursor = last;
        m3_tpl_text_field_replace_selection(state, "");
    } else if (key >= 32 && key <= 126) {
        char text[] = {(char)key, '\0'};
        m3_tpl_text_field_replace_selection(state, text);
    }
}

static bool pointer_offset(m3_tpl_text_field_state_t *state, uint32_t *offset) {
    lv_indev_t *indev = lv_indev_active();
    if (!indev || lv_indev_get_type(indev) != LV_INDEV_TYPE_POINTER)
        return false;
    lv_point_t point;
    lv_area_t viewport;
    lv_indev_get_point(indev, &point);
    lv_obj_get_coords(state->viewport, &viewport);
    int32_t x = point.x - viewport.x1 + state->scroll_x;
    uint32_t at = 0;
    int32_t left = 0;
    while (at < state->length) {
        uint32_t next = next_boundary(state, at);
        int32_t right = cursor_x(state, next);
        if (x <= left + (right - left) / 2)
            break;
        at = next;
        left = right;
    }
    *offset = at;
    return true;
}

static void field_event(lv_event_t *event) {
    m3_tpl_text_field_state_t *state = lv_event_get_user_data(event);
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_DELETE) {
        lv_obj_remove_event_cb(state->viewport, editor_resized);
        lv_obj_remove_event_cb(state->plate, draw_fill);
        lv_obj_remove_event_cb(state->plate, draw_outline);
        lv_obj_remove_event_cb(state->root, field_event);
        lv_timer_delete(state->clock);
        lv_free(state->text);
        *state = (m3_tpl_text_field_state_t){0};
        return;
    }
    if (code == LV_EVENT_DEFOCUSED) {
        state->focused = false;
        state->dragging = false;
        if (state->ripple.active)
            m3_ripple_release(&state->ripple, lv_tick_get());
        refresh(state);
    }
    if (state->cfg.disabled)
        return;
    uint32_t offset;
    switch (code) {
    case LV_EVENT_FOCUSED:
        state->focused = true;
        refresh(state);
        break;
    case LV_EVENT_PRESSED:
        state->dragging = pointer_offset(state, &offset);
        if (state->dragging)
            m3_tpl_text_field_select(state, offset, offset);
        m3_ripple_press(&state->ripple, lv_tick_get());
        wake_clock(state);
        break;
    case LV_EVENT_PRESSING:
        if (state->dragging && pointer_offset(state, &offset))
            m3_tpl_text_field_select(state, state->anchor, offset);
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        state->dragging = false;
        if (state->ripple.active)
            m3_ripple_release(&state->ripple, lv_tick_get());
        break;
    case LV_EVENT_KEY:
        handle_key(state, lv_event_get_key(event));
        break;
    default:
        break;
    }
}

static lv_obj_t *box(lv_obj_t *parent) {
    lv_obj_t *obj = m3_box(parent);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_click_focusable(obj, false);
    lv_obj_set_scrollable(obj, false);
    return obj;
}

static lv_obj_t *label(lv_obj_t *parent, m3_density_t d, m3_type_role_t role) {
    lv_obj_t *obj = lv_label_create(parent);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_click_focusable(obj, false);
    m3_type_apply(obj, d, role, false);
    return obj;
}

static lv_obj_t *field_label(lv_obj_t *parent, m3_density_t d, bool floating) {
    lv_obj_t *obj = lv_label_create(parent);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_click_focusable(obj, false);
    m3_field_apply_label(obj, d, floating);
    return obj;
}

static lv_obj_t *icon(lv_obj_t *parent, const m3_context_t *ctx) {
    lv_obj_t *obj = lv_image_create(parent);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_click_focusable(obj, false);
    lv_obj_set_size(obj, m3_dp(ctx->density, 24), m3_dp(ctx->density, 24));
    lv_image_set_inner_align(obj, LV_IMAGE_ALIGN_CONTAIN);
    m3_type_apply(obj, ctx->density, M3_BODY_LARGE, false);
    return obj;
}

static void sync_icon(lv_obj_t *obj, const void *src, lv_color_t ink, lv_opa_t alpha) {
    lv_obj_set_hidden(obj, !src);
    if (src)
        lv_image_set_src(obj, src);
    lv_obj_set_style_image_recolor(obj, ink, 0);
    lv_obj_set_style_image_recolor_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_image_opa(obj, alpha, 0);
    lv_obj_set_style_text_color(obj, ink, 0);
    lv_obj_set_style_text_opa(obj, alpha, 0);
}

lv_obj_t *m3_tpl_text_field_create(lv_obj_t *parent, const m3_context_t *ctx,
                                   m3_tpl_text_field_state_t *state,
                                   const m3_tpl_text_field_cfg_t *cfg) {
    *state = (m3_tpl_text_field_state_t){.ctx = ctx};
    m3_density_t d = ctx->density;
    state->root = box(parent);
    lv_obj_set_width(state->root, lv_pct(100));
    lv_obj_set_style_max_width(state->root, m3_dp(d, 360), 0);
    lv_obj_set_height(state->root, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(state->root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(state->root, m3_dp(d, 4), 0);
    lv_obj_set_overflow_visible(state->root, true);
    state->face = box(state->root);
    lv_obj_set_width(state->face, lv_pct(100));
    m3_field_allow_overflow(state->face);
    state->plate = box(state->face);
    lv_obj_set_size(state->plate, lv_pct(100), lv_pct(100));
    lv_obj_set_style_radius(state->plate, m3_dp(d, 4), 0);
    lv_obj_set_style_clip_corner(state->plate, true, 0);
    m3_ripple_init(&state->ripple, state->plate);
    if (state->ripple.dot)
        lv_obj_set_clickable(state->ripple.dot, false);
    lv_obj_add_event_cb(state->plate, draw_fill, LV_EVENT_DRAW_MAIN_BEGIN, state);
    lv_obj_add_event_cb(state->plate, draw_outline, LV_EVENT_DRAW_POST, state);

    state->row = box(state->face);
    lv_obj_set_size(state->row, lv_pct(100), lv_pct(100));
    lv_obj_set_flex_flow(state->row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(state->row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_hor(state->row, m3_dp(d, 16), 0);
    lv_obj_set_style_pad_column(state->row, m3_dp(d, 8), 0);
    state->leading = icon(state->row, ctx);
    state->prefix = label(state->row, d, M3_BODY_LARGE);
    state->viewport = box(state->row);
    lv_obj_set_flex_grow(state->viewport, 1);
    lv_obj_set_overflow_visible(state->viewport, false);
    state->selection = box(state->viewport);
    lv_obj_set_style_bg_color(state->selection, ctx->colors.primary_container, 0);
    lv_obj_set_style_bg_opa(state->selection, LV_OPA_COVER, 0);
    state->value = label(state->viewport, d, M3_BODY_LARGE);
    lv_label_set_long_mode(state->value, LV_LABEL_LONG_CLIP);
    lv_label_set_text(state->value, "");
    state->caret = box(state->viewport);
    state->suffix = label(state->row, d, M3_BODY_LARGE);
    state->trailing = icon(state->row, ctx);
    state->label = field_label(state->face, d, false);
    state->floating = field_label(state->face, d, true);
    lv_obj_set_style_max_width(state->label, lv_pct(80), 0);
    lv_obj_set_style_max_width(state->floating, lv_pct(80), 0);
    lv_label_set_long_mode(state->label, LV_LABEL_LONG_CLIP);
    lv_label_set_long_mode(state->floating, LV_LABEL_LONG_CLIP);
    state->supporting = label(state->root, d, M3_BODY_SMALL);
    lv_obj_set_width(state->supporting, lv_pct(100));
    lv_obj_set_style_pad_hor(state->supporting, m3_dp(d, 16), 0);
    lv_obj_add_event_cb(state->viewport, editor_resized, LV_EVENT_SIZE_CHANGED, state);

    state->clock = lv_timer_create(tick, 16, state);
    lv_timer_pause(state->clock);
    lv_obj_add_event_cb(state->root, field_event, LV_EVENT_ALL, state);
    state->spatial.position = cfg->text && *cfg->text ? 1.f : 0.f;
    m3_tpl_text_field_sync(state, cfg);
    lv_group_t *group = lv_group_get_default();
    if (group)
        lv_group_add_obj(group, state->root);
    return state->root;
}

void m3_tpl_text_field_sync(m3_tpl_text_field_state_t *state, const m3_tpl_text_field_cfg_t *cfg) {
    if (!state->root)
        return;
    const char *text = cfg->text;
    bool was_disabled = state->cfg.disabled;
    state->cfg = *cfg;
    state->cfg.text = NULL;
    const m3_colors_t *colors = &state->ctx->colors;
    m3_density_t d = state->ctx->density;
    lv_opa_t alpha = cfg->disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER;
    lv_color_t secondary = cfg->disabled ? colors->on_surface : colors->on_surface_variant;
    const char *title = cfg->label ? cfg->label : "";

    lv_obj_set_clickable(state->root, !cfg->disabled);
    lv_obj_set_click_focusable(state->root, !cfg->disabled);
    lv_obj_set_state(state->root, LV_STATE_DISABLED, cfg->disabled);
    if (cfg->disabled) {
        state->focused = false;
        state->dragging = false;
        if (!was_disabled && state->ripple.active)
            m3_ripple_release(&state->ripple, lv_tick_get());
    } else if (was_disabled && lv_obj_has_state(state->root, LV_STATE_FOCUSED)) {
        state->focused = true;
    }
    lv_label_set_text(state->label, title);
    lv_label_set_text(state->floating, title);
    lv_label_set_text(state->prefix, cfg->prefix ? cfg->prefix : "");
    lv_label_set_text(state->suffix, cfg->suffix ? cfg->suffix : "");
    lv_label_set_text(state->supporting, cfg->supporting ? cfg->supporting : "");
    lv_obj_set_hidden(state->supporting, !cfg->supporting || !*cfg->supporting);
    lv_color_t prefix_color = m3_field_prefix_color(colors, cfg->error, cfg->disabled);
    lv_obj_set_style_text_color(state->supporting,
                                cfg->error && !cfg->disabled ? colors->error : secondary, 0);
    lv_obj_set_style_text_color(state->value, colors->on_surface, 0);
    lv_obj_set_style_text_color(state->prefix, prefix_color, 0);
    lv_obj_set_style_text_color(state->suffix, prefix_color, 0);
    lv_obj_set_style_text_opa(state->value, alpha, 0);
    lv_obj_set_style_text_opa(state->prefix, alpha, 0);
    lv_obj_set_style_text_opa(state->suffix, alpha, 0);
    lv_obj_set_style_text_opa(state->supporting, alpha, 0);
    sync_icon(state->leading, cfg->leading_icon, secondary, alpha);
    sync_icon(state->trailing, cfg->trailing_icon, secondary, alpha);
    lv_obj_set_style_bg_opa(state->plate, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_color(state->caret, accent(state), 0);

    const lv_font_t *floating_font = lv_obj_get_style_text_font(state->floating, LV_PART_MAIN);
    int32_t large = lv_font_get_line_height(lv_obj_get_style_text_font(state->value, LV_PART_MAIN));
    int32_t small = lv_font_get_line_height(floating_font);
    int32_t row_height = max_i32(large, m3_dp(d, 24));
    int32_t top = outlined(state) ? 0 : m3_dp(d, 6) + small;
    state->field_height = max_i32(m3_dp(d, 56), top + row_height + m3_dp(d, 6));
    lv_obj_set_height(state->viewport, row_height);
    lv_obj_set_height(state->face, state->field_height);
    int32_t bottom = outlined(state) ? 0 : m3_dp(d, 4);
    lv_obj_set_style_pad_top(state->row, top, 0);
    lv_obj_set_style_pad_bottom(state->row, bottom, 0);
    int32_t icon_offset_y = (bottom - top) / 2;
    lv_obj_set_style_translate_y(state->leading, icon_offset_y, 0);
    lv_obj_set_style_translate_y(state->trailing, icon_offset_y, 0);
    const int32_t top_room = m3_field_top_room(d, floating_font);
    lv_obj_set_style_pad_top(state->root, outlined(state) ? top_room : 0, 0);
    lv_obj_set_ext_draw_size(state->face, top_room + m3_dp(d, 1));
    lv_obj_refresh_ext_draw_size(state->face);
    m3_field_allow_overflow(state->face);

    if (text && strcmp(text, m3_tpl_text_field_get_text(state)) != 0 &&
        replace_range(state, 0, state->length, text))
        return;
    refresh(state);
}

void m3_tpl_text_field_destroy(m3_tpl_text_field_state_t *state) {
    if (state->root)
        lv_obj_delete(state->root);
}

static void free_demo_state(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

void m3_tpl_text_field_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const m3_tpl_text_field_cfg_t examples[] = {
        {.label = "Search materials",
         .leading_icon = LV_SYMBOL_DUMMY,
         .supporting = "Search by name or brand."},
        {.variant = M3_TEXT_FIELD_OUTLINED,
         .label = "Spool weight",
         .text = "250",
         .suffix = "g",
         .supporting = "Weight remaining"},
        {.variant = M3_TEXT_FIELD_OUTLINED,
         .label = "Price",
         .text = "0",
         .prefix = "$",
         .supporting = "Enter a price greater than zero.",
         .error = true},
        {.label = "Material", .text = "PETG", .read_only = true},
        {.label = "Profile", .text = "Default", .disabled = true},
        {.variant = M3_TEXT_FIELD_OUTLINED,
         .label = "Nozzle",
         .text = "0.4 mm",
         .trailing_icon = LV_SYMBOL_DUMMY,
         .supporting = "Hardened steel"},
    };
    const m3_density_t d = ctx->density;
    lv_obj_t *grid = m3_box(stage);
    lv_obj_set_width(grid, lv_pct(100));
    lv_obj_set_height(grid, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(grid, m3_dp(d, 8), 0);
    lv_obj_set_style_pad_column(grid, m3_dp(d, 12), 0);
    lv_obj_set_overflow_visible(grid, true);
    for (size_t i = 0; i < sizeof(examples) / sizeof(examples[0]); i++) {
        m3_tpl_text_field_state_t *state = lv_malloc(sizeof(*state));
        if (!state)
            return;
        lv_obj_t *root = m3_tpl_text_field_create(grid, ctx, state, &examples[i]);
        lv_obj_set_width(root, lv_pct(47));
        lv_obj_add_event_cb(root, free_demo_state, LV_EVENT_DELETE, state);
        if (i == 0) {
            m3_material_symbol_apply(state->leading, M3_MATERIAL_SYMBOL_SEARCH, ctx->density,
                                     ctx->colors.on_surface_variant);
        }
        if (i == 5) {
            m3_material_symbol_apply(state->trailing, M3_MATERIAL_SYMBOL_ARROW_DROP_DOWN,
                                     ctx->density, ctx->colors.on_surface_variant);
            lv_obj_send_event(root, LV_EVENT_FOCUSED, NULL);
            m3_tpl_text_field_select(state, state->length, state->length);
        }
    }
}

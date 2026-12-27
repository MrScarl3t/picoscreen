#include "m3_tpl_multiline_text_field.h"

#include <math.h>
#include <string.h>

const char *m3_tpl_multiline_text_field_get_text(const m3_tpl_multiline_text_field_state_t *state) {
    return state->text ? state->text : "";
}

static int32_t max_i32(int32_t a, int32_t b) {
    return a > b ? a : b;
}

static void draw_box(lv_event_t *event) {
    m3_tpl_multiline_text_field_state_t *state = lv_event_get_user_data(event);
    lv_layer_t *layer = lv_event_get_layer(event);
    const m3_density_t d = state->ctx->density;
    const m3_colors_t *colors = &state->ctx->colors;
    lv_area_t area;
    lv_obj_get_coords(state->plate, &area);
    if (lv_area_get_width(&area) <= 0 || lv_area_get_height(&area) <= 0)
        return;

    const bool disabled = state->cfg.disabled;
    const bool focused = state->focused && !disabled;
    const lv_color_t accent = m3_field_accent(colors, state->cfg.error, focused, disabled);
    if (state->cfg.variant != M3_MULTILINE_TEXT_FIELD_OUTLINED) {
        const lv_opa_t tint =
            disabled ? LV_OPA_TRANSP
                     : (lv_opa_t)lroundf(LV_CLAMP(0.0f, state->effects.position, 1.0f) *
                                         (float)m3_state_alpha(M3_FOCUS));
        const lv_color_t fill = disabled
                                    ? colors->on_surface
                                    : lv_color_mix(accent, colors->surface_container_highest, tint);
        m3_field_paint_t paint = {
            .variant = M3_FIELD_FILLED,
            .fill = fill,
            .surface = colors->surface,
            .fill_opa = disabled ? M3_DISABLED_CONTAINER : LV_OPA_COVER,
            .show_underline = false,
        };
        m3_field_draw(layer, &area, d, &paint);
        return;
    }

    m3_field_paint_t paint = {
        .variant = M3_FIELD_OUTLINED,
        .stroke = accent,
        .stroke_opa = disabled ? M3_DISABLED_CONTAINER : LV_OPA_COVER,
        .stroke_dp = focused ? M3_FIELD_STROKE_FOCUS_DP : M3_FIELD_STROKE_IDLE_DP,
        .show_underline = false,
    };
    m3_field_notch_from_label(state->label, &area, d, !lv_obj_is_hidden(state->label),
                              &paint.notch_left, &paint.notch_right);
    m3_field_draw(layer, &area, d, &paint);
}

static bool continuation(char byte) {
    const unsigned char value = (unsigned char)byte;
    return value >= 128 && value < 192;
}

static uint32_t boundary(const m3_tpl_multiline_text_field_state_t *state, uint32_t offset) {
    if (offset >= state->length)
        return state->length;
    while (offset > 0 && continuation(state->text[offset]))
        --offset;
    return offset;
}

static uint32_t next_boundary(const m3_tpl_multiline_text_field_state_t *state, uint32_t offset) {
    if (offset < state->length) {
        do {
            ++offset;
        } while (offset < state->length && continuation(state->text[offset]));
    }
    return offset;
}

static uint32_t character_index(const m3_tpl_multiline_text_field_state_t *state, uint32_t offset) {
    uint32_t index = 0;
    for (uint32_t byte = 0; byte < offset; byte = next_boundary(state, byte))
        ++index;
    return index;
}

static int32_t font_height(const lv_obj_t *label) {
    return lv_font_get_line_height(lv_obj_get_style_text_font(label, LV_PART_MAIN));
}

static int32_t line_step(const lv_obj_t *label) {
    return font_height(label) + lv_obj_get_style_text_line_space(label, LV_PART_MAIN);
}

static lv_point_t letter_position(const m3_tpl_multiline_text_field_state_t *state,
                                  uint32_t offset) {
    lv_point_t point = {0, 0};
    lv_label_get_letter_pos(state->value, character_index(state, offset), &point);
    return point;
}

static uint32_t offset_at(const m3_tpl_multiline_text_field_state_t *state, lv_point_t point) {
    uint32_t index = lv_label_get_letter_on(state->value, &point, false);
    uint32_t byte = 0;
    while (index > 0 && byte < state->length) {
        byte = next_boundary(state, byte);
        --index;
    }
    if (byte < state->length) {
        const uint32_t next = next_boundary(state, byte);
        const lv_point_t left = letter_position(state, byte);
        const lv_point_t right = letter_position(state, next);
        if (right.y == left.y && point.x > left.x + (right.x - left.x) / 2)
            byte = next;
    }
    return byte;
}

static void position_editor(m3_tpl_multiline_text_field_state_t *state, bool follow_cursor) {
    const int32_t width = lv_obj_get_content_width(state->viewport);
    const int32_t height = lv_obj_get_content_height(state->viewport);
    if (width <= 0 || height <= 0)
        return;

    const int32_t stroke = m3_dp(state->ctx->density, 1);
    const int32_t glyph_height = font_height(state->value);
    const lv_point_t cursor = letter_position(state, state->cursor);
    const int32_t bottom = letter_position(state, state->length).y + glyph_height;
    const int32_t max_scroll = LV_MAX(0, bottom - height);
    if (follow_cursor) {
        if (cursor.y < state->scroll_y)
            state->scroll_y = cursor.y;
        if (cursor.y + glyph_height > state->scroll_y + height)
            state->scroll_y = cursor.y + glyph_height - height;
    }
    state->scroll_y = LV_CLAMP(0, state->scroll_y, max_scroll);
    lv_obj_set_y(state->value, -state->scroll_y);
    lv_obj_set_pos(state->caret, LV_CLAMP(0, cursor.x, LV_MAX(0, width - stroke)),
                   cursor.y - state->scroll_y);
    lv_obj_set_size(state->caret, stroke, glyph_height);

    const bool active = state->focused && !state->cfg.disabled;
    const bool selected = active && state->anchor != state->cursor;
    uint32_t first = LV_LABEL_TEXT_SELECTION_OFF;
    uint32_t last = LV_LABEL_TEXT_SELECTION_OFF;
    if (selected) {
        first = character_index(state, LV_MIN(state->anchor, state->cursor));
        last = character_index(state, LV_MAX(state->anchor, state->cursor));
    }
    lv_label_set_text_selection_start(state->value, first);
    lv_label_set_text_selection_end(state->value, last);
    lv_obj_set_hidden(state->caret, !active || selected);
}

static void value_resized(lv_event_t *event) {
    m3_tpl_multiline_text_field_state_t *state = lv_event_get_user_data(event);
    state->moving_vertically = false;
    position_editor(state, state->focused);
}

void m3_tpl_multiline_text_field_select(m3_tpl_multiline_text_field_state_t *state, uint32_t anchor,
                                        uint32_t cursor) {
    if (!state->root || state->cfg.disabled)
        return;
    state->anchor = boundary(state, anchor);
    state->cursor = boundary(state, cursor);
    state->moving_vertically = false;
    lv_obj_update_layout(state->root);
    position_editor(state, true);
}

static void refresh(m3_tpl_multiline_text_field_state_t *state) {
    const m3_colors_t *colors = &state->ctx->colors;
    const m3_density_t d = state->ctx->density;
    const bool disabled = state->cfg.disabled;
    const bool focused = state->focused && !disabled;
    const bool raised = focused || state->length > 0;
    const bool outlined = state->cfg.variant == M3_MULTILINE_TEXT_FIELD_OUTLINED;
    const lv_color_t accent = state->cfg.error ? colors->error : colors->primary;
    const lv_color_t secondary = disabled ? colors->on_surface : colors->on_surface_variant;
    const lv_color_t caption = !disabled && (focused || state->cfg.error) ? accent : secondary;
    const lv_opa_t alpha = disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER;

    lv_obj_set_hidden(state->label, !raised);
    lv_obj_set_hidden(state->hint, raised);
    lv_obj_set_style_text_color(state->label, caption, 0);
    lv_obj_set_style_text_color(state->hint, caption, 0);
    lv_obj_set_style_text_color(state->supporting,
                                !disabled && state->cfg.error ? accent : secondary, 0);
    lv_obj_set_style_text_opa(state->label, alpha, 0);
    lv_obj_set_style_text_opa(state->hint, alpha, 0);
    lv_obj_set_style_text_opa(state->supporting, alpha, 0);
    lv_obj_set_style_text_opa(state->value, alpha, 0);
    lv_obj_set_style_bg_color(state->caret, accent, 0);

    lv_obj_set_style_bg_opa(state->plate, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(state->plate, outlined ? m3_dp(d, focused ? 2 : 1) : 0, 0);
    lv_obj_set_style_border_opa(state->plate, LV_OPA_TRANSP, 0);
    lv_obj_invalidate(state->plate);
    m3_focus_ring(state->plate, d, accent, focused && !outlined);
    lv_obj_update_layout(state->root);
    position_editor(state, focused);
}

static bool replace_range(m3_tpl_multiline_text_field_state_t *state, uint32_t first, uint32_t last,
                          const char *insert) {
    const uint32_t retained = state->length - (last - first);
    const size_t count = strlen(insert);
    if (count > UINT32_MAX - 1U - retained)
        return false;
    char *text = lv_malloc(retained + count + 1U);
    if (!text)
        return false;

    const char *old = m3_tpl_multiline_text_field_get_text(state);
    memcpy(text, old, first);
    uint32_t end = first;
    for (size_t i = 0; i < count; ++i) {
        if (insert[i] == '\r') {
            text[end++] = '\n';
            if (insert[i + 1] == '\n')
                ++i;
        } else {
            text[end++] = insert[i];
        }
    }
    memcpy(text + end, old + last, (size_t)(state->length - last) + 1U);
    char *previous = state->text;
    state->text = text;
    state->length = end + (state->length - last);
    state->anchor = end;
    state->cursor = end;
    state->moving_vertically = false;
    lv_label_set_text_static(state->value, text);
    lv_free(previous);
    return true;
}

static bool edit_range(m3_tpl_multiline_text_field_state_t *state, uint32_t first, uint32_t last,
                       const char *text) {
    if ((first == last && !*text) || !replace_range(state, first, last, text))
        return false;
    refresh(state);
    if (state->cfg.changed)
        state->cfg.changed(state->text, state->cfg.user);
    return true;
}

bool m3_tpl_multiline_text_field_replace_selection(m3_tpl_multiline_text_field_state_t *state,
                                                   const char *text) {
    if (!state->root || !text || state->cfg.disabled || state->cfg.read_only)
        return false;
    return edit_range(state, LV_MIN(state->anchor, state->cursor),
                      LV_MAX(state->anchor, state->cursor), text);
}

static void move_vertical(m3_tpl_multiline_text_field_state_t *state, bool down) {
    lv_obj_update_layout(state->root);
    if (lv_obj_get_content_width(state->viewport) <= 0)
        return;
    const lv_point_t current = letter_position(state, state->cursor);
    if (!state->moving_vertically)
        state->column_x = current.x;
    const int32_t step = line_step(state->value);
    const int32_t target_y = current.y + (down ? step : -step);
    if (target_y < 0 || target_y > letter_position(state, state->length).y)
        return;
    lv_point_t target = {state->column_x, target_y + font_height(state->value) / 2};
    state->cursor = offset_at(state, target);
    state->anchor = state->cursor;
    state->moving_vertically = true;
    position_editor(state, true);
}

static uint32_t line_end(const m3_tpl_multiline_text_field_state_t *state, bool end) {
    const char *text = m3_tpl_multiline_text_field_get_text(state);
    uint32_t offset = state->cursor;
    if (end) {
        while (offset < state->length && text[offset] != '\n')
            ++offset;
    } else {
        while (offset > 0 && text[offset - 1] != '\n')
            --offset;
    }
    return offset;
}

static void handle_key(m3_tpl_multiline_text_field_state_t *state, uint32_t key) {
    uint32_t first = LV_MIN(state->anchor, state->cursor);
    uint32_t last = LV_MAX(state->anchor, state->cursor);
    uint32_t offset;
    switch (key) {
    case LV_KEY_LEFT:
        offset = first == last && first > 0 ? boundary(state, first - 1U) : first;
        break;
    case LV_KEY_RIGHT:
        offset = first == last ? next_boundary(state, last) : last;
        break;
    case LV_KEY_HOME:
    case LV_KEY_END:
        offset = line_end(state, key == LV_KEY_END);
        break;
    case LV_KEY_UP:
    case LV_KEY_DOWN:
        move_vertical(state, key == LV_KEY_DOWN);
        return;
    default:
        if (state->cfg.read_only)
            return;
        if (key == LV_KEY_BACKSPACE || key == LV_KEY_DEL) {
            if (first == last && key == LV_KEY_BACKSPACE && first > 0)
                first = boundary(state, first - 1U);
            if (first == last && key == LV_KEY_DEL)
                last = next_boundary(state, last);
            edit_range(state, first, last, "");
        } else if (key == LV_KEY_ENTER || key == '\n') {
            edit_range(state, first, last, "\n");
        } else if (key >= 32 && key <= 126) {
            const char text[] = {(char)key, '\0'};
            edit_range(state, first, last, text);
        }
        return;
    }
    m3_tpl_multiline_text_field_select(state, offset, offset);
}

static void select_at_pointer(m3_tpl_multiline_text_field_state_t *state, lv_event_t *event,
                              bool extend) {
    lv_indev_t *indev = lv_event_get_indev(event);
    if (!indev || lv_indev_get_type(indev) != LV_INDEV_TYPE_POINTER)
        return;
    lv_obj_update_layout(state->root);
    if (lv_obj_get_content_width(state->viewport) <= 0)
        return;
    lv_point_t point;
    lv_area_t bounds;
    lv_indev_get_point(indev, &point);
    if (!extend) {
        lv_obj_get_coords(state->viewport, &bounds);
        if (point.x < bounds.x1 || point.x > bounds.x2 || point.y < bounds.y1 ||
            point.y > bounds.y2)
            return;
        state->dragging = true;
        lv_obj_set_press_lock(state->root, true);
        lv_obj_set_scroll_chain_hor(state->root, false);
        lv_obj_set_scroll_chain_ver(state->root, false);
    }
    lv_obj_get_coords(state->value, &bounds);
    point.x -= bounds.x1;
    point.y -= bounds.y1;
    const uint32_t offset = offset_at(state, point);
    m3_tpl_multiline_text_field_select(state, extend ? state->anchor : offset, offset);
}

static void end_drag(m3_tpl_multiline_text_field_state_t *state) {
    state->dragging = false;
    lv_obj_set_press_lock(state->root, false);
    lv_obj_set_scroll_chain_hor(state->root, true);
    lv_obj_set_scroll_chain_ver(state->root, true);
}

static void wake_clock(m3_tpl_multiline_text_field_state_t *state) {
    if (state->clock && !state->ticking) {
        state->last_tick = lv_tick_get();
        state->ticking = true;
        lv_timer_reset(state->clock);
        lv_timer_resume(state->clock);
    }
}

static void tick(lv_timer_t *timer) {
    m3_tpl_multiline_text_field_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float seconds = fminf((float)(now - state->last_tick) * 0.001f, 0.05f);
    state->last_tick = now;
    (void)m3_spring_step(&state->effects, seconds);
    const bool settled = fabsf(state->effects.position - state->effects.target) < 0.001f &&
                         fabsf(state->effects.velocity) < 0.01f;
    if (settled) {
        state->effects.position = state->effects.target;
        state->effects.velocity = 0.0f;
    }
    const lv_color_t ink =
        m3_field_accent(&state->ctx->colors, state->cfg.error,
                        state->focused && !state->cfg.disabled, state->cfg.disabled);
    if (state->ripple.active) {
        (void)m3_ripple_tick(&state->ripple, now, ink, state->ctx->motion == M3_REDUCED);
    }
    lv_obj_invalidate(state->plate);
    if (settled && !state->ripple.active) {
        state->ticking = false;
        lv_timer_pause(timer);
    }
}

static void field_event(lv_event_t *event) {
    m3_tpl_multiline_text_field_state_t *state = lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_DELETE) {
        lv_obj_remove_event_cb(state->value, value_resized);
        lv_obj_remove_event_cb(state->plate, draw_box);
        lv_obj_remove_event_cb(state->root, field_event);
        if (state->clock) {
            lv_timer_delete(state->clock);
        }
        lv_free(state->text);
        *state = (m3_tpl_multiline_text_field_state_t){0};
        return;
    }
    if (state->cfg.disabled)
        return;
    switch (code) {
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        state->focused = code == LV_EVENT_FOCUSED;
        if (!state->focused)
            end_drag(state);
        state->moving_vertically = false;
        m3_spring_target(&state->effects, state->focused ? 1.0f : 0.0f, state->ctx->motion,
                         M3_FAST_EFFECTS);
        if (state->ctx->motion != M3_REDUCED) {
            wake_clock(state);
        }
        refresh(state);
        break;
    case LV_EVENT_PRESSED:
        m3_ripple_press(&state->ripple, lv_tick_get());
        wake_clock(state);
        select_at_pointer(state, event, false);
        break;
    case LV_EVENT_PRESSING:
        if (state->dragging)
            select_at_pointer(state, event, true);
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (state->ripple.active && !state->ripple.lifting) {
            m3_ripple_release(&state->ripple, lv_tick_get());
            wake_clock(state);
        }
        end_drag(state);
        break;
    case LV_EVENT_KEY:
        handle_key(state, lv_event_get_key(event));
        break;
    default:
        break;
    }
}

static lv_obj_t *make_label(lv_obj_t *parent, m3_density_t d, m3_type_role_t role) {
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_clickable(label, false);
    lv_obj_set_click_focusable(label, false);
    lv_obj_set_width(label, lv_pct(100));
    m3_type_apply(label, d, role, false);
    return label;
}

static lv_obj_t *field_label(lv_obj_t *parent, m3_density_t d, bool floating) {
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_clickable(label, false);
    lv_obj_set_click_focusable(label, false);
    m3_field_apply_label(label, d, floating);
    return label;
}

lv_obj_t *m3_tpl_multiline_text_field_create(lv_obj_t *parent, const m3_context_t *ctx,
                                             m3_tpl_multiline_text_field_state_t *state,
                                             const m3_tpl_multiline_text_field_cfg_t *cfg) {
    *state = (m3_tpl_multiline_text_field_state_t){.ctx = ctx};
    const m3_density_t d = ctx->density;
    state->root = m3_box(parent);
    lv_obj_set_width(state->root, lv_pct(100));
    lv_obj_set_style_max_width(state->root, m3_dp(d, 360), 0);
    lv_obj_set_height(state->root, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(state->root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(state->root, m3_dp(d, 4), 0);
    lv_obj_set_overflow_visible(state->root, true);

    state->face = m3_box(state->root);
    lv_obj_set_width(state->face, lv_pct(100));
    lv_obj_set_click_focusable(state->face, false);
    m3_field_allow_overflow(state->face);
    state->plate = m3_box(state->face);
    lv_obj_set_size(state->plate, lv_pct(100), lv_pct(100));
    lv_obj_set_style_radius(state->plate, m3_dp(d, 4), 0);
    lv_obj_set_style_clip_corner(state->plate, true, 0);
    lv_obj_set_click_focusable(state->plate, false);
    m3_ripple_init(&state->ripple, state->plate);
    lv_obj_add_event_cb(state->plate, draw_box, LV_EVENT_DRAW_MAIN_BEGIN, state);

    lv_obj_t *body = m3_box(state->face);
    lv_obj_set_size(body, lv_pct(100), lv_pct(100));
    lv_obj_set_style_pad_hor(body, m3_dp(d, 16), 0);
    lv_obj_set_click_focusable(body, false);
    state->label = field_label(state->face, d, true);
    lv_obj_set_width(state->label, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(state->label, lv_pct(80), 0);
    lv_label_set_long_mode(state->label, LV_LABEL_LONG_MODE_CLIP);

    state->viewport = m3_box(body);
    lv_obj_set_width(state->viewport, lv_pct(100));
    lv_obj_set_click_focusable(state->viewport, false);
    lv_obj_set_overflow_visible(state->viewport, false);
    state->value = make_label(state->viewport, d, M3_BODY_LARGE);
    lv_label_set_long_mode(state->value, LV_LABEL_LONG_MODE_WRAP);
    lv_label_set_text_static(state->value, "");
    lv_obj_set_style_text_color(state->value, ctx->colors.on_surface, 0);
    lv_obj_set_style_bg_color(state->value, ctx->colors.primary_container, LV_PART_SELECTED);
    lv_obj_set_style_text_color(state->value, ctx->colors.on_primary_container, LV_PART_SELECTED);
    state->caret = m3_box(state->viewport);
    lv_obj_set_click_focusable(state->caret, false);
    lv_obj_set_style_bg_opa(state->caret, LV_OPA_COVER, 0);
    lv_obj_set_hidden(state->caret, true);
    state->hint = field_label(state->viewport, d, false);
    lv_obj_set_width(state->hint, lv_pct(100));
    lv_label_set_long_mode(state->hint, LV_LABEL_LONG_MODE_CLIP);

    state->supporting = make_label(state->root, d, M3_BODY_SMALL);
    lv_obj_set_style_pad_hor(state->supporting, m3_dp(d, 16), 0);
    lv_obj_add_event_cb(state->value, value_resized, LV_EVENT_SIZE_CHANGED, state);
    lv_obj_add_event_cb(state->root, field_event, LV_EVENT_ALL, state);
    state->clock = lv_timer_create(tick, 16, state);
    if (state->clock)
        lv_timer_pause(state->clock);
    m3_tpl_multiline_text_field_sync(state, cfg);
    lv_group_t *group = lv_group_get_default();
    if (group)
        lv_group_add_obj(group, state->root);
    return state->root;
}

void m3_tpl_multiline_text_field_sync(m3_tpl_multiline_text_field_state_t *state,
                                      const m3_tpl_multiline_text_field_cfg_t *cfg) {
    if (!state->root)
        return;
    const char *text = cfg->text;
    const char *label = cfg->label ? cfg->label : "";
    const char *support = cfg->supporting ? cfg->supporting : "";
    const m3_density_t d = state->ctx->density;
    const int32_t lines = cfg->visible_lines ? cfg->visible_lines : 3;
    const int32_t viewport_height =
        font_height(state->value) + (lines - 1) * line_step(state->value);
    const bool outlined = cfg->variant == M3_MULTILINE_TEXT_FIELD_OUTLINED;
    const int32_t small = font_height(state->label);
    const int32_t top = outlined ? m3_dp(d, 16) : m3_dp(d, 8) + line_step(state->label);
    const int32_t bottom_pad = outlined ? m3_dp(d, 16) : m3_dp(d, 12);
    state->cfg = *cfg;
    state->cfg.text = NULL;
    state->cfg.label = NULL;
    state->cfg.supporting = NULL;
    lv_obj_set_y(state->viewport, top);
    lv_obj_set_height(state->viewport, viewport_height);
    lv_obj_set_height(state->face, top + viewport_height + bottom_pad);
    const int32_t top_room =
        m3_field_top_room(d, lv_obj_get_style_text_font(state->label, LV_PART_MAIN));
    lv_obj_set_style_pad_top(state->root, outlined ? top_room : 0, 0);
    const int32_t label_y = outlined ? -small / 2 : m3_dp(d, 8);
    lv_obj_set_pos(state->label, m3_dp(d, 16), label_y);
    const int32_t extent = max_i32(top_room, m3_dp(d, 8));
    lv_obj_set_ext_draw_size(state->face, extent);
    lv_obj_refresh_ext_draw_size(state->face);
    lv_obj_set_clickable(state->root, !cfg->disabled);
    lv_obj_set_click_focusable(state->root, !cfg->disabled);
    lv_obj_set_state(state->root, LV_STATE_DISABLED, cfg->disabled);
    if (cfg->disabled) {
        state->focused = false;
        state->ripple.active = false;
        state->ripple.lifting = false;
        if (state->ripple.dot)
            lv_obj_set_hidden(state->ripple.dot, true);
        state->effects.position = 0.0f;
        state->effects.target = 0.0f;
        state->effects.velocity = 0.0f;
        end_drag(state);
    } else if (lv_obj_has_state(state->root, LV_STATE_FOCUSED)) {
        state->focused = true;
    }
    lv_label_set_text(state->label, label);
    lv_label_set_text(state->hint, label);
    lv_label_set_text(state->supporting, support);
    lv_obj_set_hidden(state->supporting, !*support);
    if (text && strcmp(text, m3_tpl_multiline_text_field_get_text(state)) != 0 &&
        replace_range(state, 0, state->length, text)) {
        state->anchor = 0;
        state->cursor = 0;
        state->scroll_y = 0;
    }
    refresh(state);
}

void m3_tpl_multiline_text_field_destroy(m3_tpl_multiline_text_field_state_t *state) {
    if (state->root)
        lv_obj_delete(state->root);
}

static void free_demo_state(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

void m3_tpl_multiline_text_field_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const m3_tpl_multiline_text_field_cfg_t examples[] = {
        {.label = "Print notes",
         .text = "Check that the build plate is clean before starting the next print.\n"
                 "Leave the door open for PLA.",
         .supporting = "Notes are saved with this print."},
        {.variant = M3_MULTILINE_TEXT_FIELD_OUTLINED,
         .label = "Delivery instructions",
         .text = "Side entrance\nRing the bell.",
         .visible_lines = 2,
         .supporting = "Add a building number.",
         .error = true},
        {.label = "Operator log",
         .text = "Nozzle replaced.\nFirst layer verified.",
         .visible_lines = 2,
         .read_only = true},
        {.variant = M3_MULTILINE_TEXT_FIELD_OUTLINED,
         .label = "Internal comments",
         .visible_lines = 2,
         .disabled = true},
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
    for (size_t i = 0; i < sizeof(examples) / sizeof(examples[0]); ++i) {
        m3_tpl_multiline_text_field_state_t *state = lv_malloc(sizeof(*state));
        if (!state)
            return;
        lv_obj_t *root = m3_tpl_multiline_text_field_create(grid, ctx, state, &examples[i]);
        lv_obj_set_width(root, lv_pct(47));
        lv_obj_add_event_cb(root, free_demo_state, LV_EVENT_DELETE, state);
    }
}

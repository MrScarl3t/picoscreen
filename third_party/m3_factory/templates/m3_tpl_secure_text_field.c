#include "m3_tpl_secure_text_field.h"

#include <math.h>
#include <string.h>

static void erase_bytes(char *text, size_t size) {
    volatile char *bytes = text;
    for (size_t i = 0; i < size; ++i) {
        bytes[i] = 0;
    }
}

static size_t read_codepoint(const char *text, size_t remaining, uint32_t *codepoint) {
    const unsigned char first = (unsigned char)text[0];
    if (first < 128u) {
        *codepoint = first;
        return 1;
    }

    size_t width = 0;
    uint32_t minimum = 0;
    if (first >= 194u && first <= 223u) {
        width = 2;
        minimum = 128u;
    } else if (first >= 224u && first <= 239u) {
        width = 3;
        minimum = 2048u;
    } else if (first >= 240u && first <= 244u) {
        width = 4;
        minimum = 65536u;
    }
    if (width == 0 || width > remaining) {
        return 0;
    }

    uint32_t value = first & (127u >> width);
    for (size_t i = 1; i < width; ++i) {
        const unsigned char byte = (unsigned char)text[i];
        if ((byte & 192u) != 128u) {
            return 0;
        }
        value = (value << 6) | (byte & 63u);
    }
    if (value < minimum || (value >= 55296u && value <= 57343u) || value > 1114111u) {
        return 0;
    }
    *codepoint = value;
    return width;
}

static bool single_line(uint32_t codepoint) {
    return codepoint >= 32u && (codepoint < 127u || codepoint >= 160u) && codepoint != 8232u &&
           codepoint != 8233u;
}

static size_t next_position(const m3_tpl_secure_text_field_state_t *state, size_t position) {
    uint32_t codepoint;
    return position + read_codepoint(state->text + position, state->length - position, &codepoint);
}

static size_t previous_position(const m3_tpl_secure_text_field_state_t *state) {
    size_t position = state->caret - 1;
    while (((unsigned char)state->text[position] & 192u) == 128u) {
        --position;
    }
    return position;
}

static lv_obj_t *active_label(const m3_tpl_secure_text_field_state_t *state) {
    return state->revealed ? state->visible_label : state->label;
}

static lv_color_t accent(const m3_tpl_secure_text_field_state_t *state) {
    return m3_field_accent(&state->ctx->colors, state->cfg.error,
                           state->focused && !state->cfg.disabled, state->cfg.disabled);
}

static int32_t caret_x(const m3_tpl_secure_text_field_state_t *state) {
    lv_obj_t *label = active_label(state);
    const lv_font_t *font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
    const int32_t spacing = lv_obj_get_style_text_letter_space(label, LV_PART_MAIN);
    const uint32_t mask = (uint32_t)M3_FIELD_SECURE_MASK_CODEPOINT;
    int32_t width = 0;

    for (size_t position = 0; position < state->caret;) {
        uint32_t codepoint = 0;
        position += read_codepoint(state->text + position, state->length - position, &codepoint);
        uint32_t next = 0;
        if (!state->revealed) {
            codepoint = mask;
            next = position < state->length ? mask : 0u;
        } else if (position < state->length) {
            (void)read_codepoint(state->text + position, state->length - position, &next);
        }
        width += (int32_t)lv_font_get_glyph_width(font, codepoint, next) + spacing;
    }
    return width > 0 ? width : 0;
}

static void position_text(m3_tpl_secure_text_field_state_t *state) {
    const int32_t width = lv_obj_get_content_width(state->viewport);
    const int32_t cursor_width = m3_dp(state->ctx->density, 2);
    const int32_t x = caret_x(state);
    const int32_t edge = width > cursor_width ? width - cursor_width : 0;
    if (x < state->offset) {
        state->offset = x;
    } else if (width > 0 && x - state->offset > edge) {
        state->offset = x - edge;
    }
    lv_obj_set_x(state->label, -state->offset);
    lv_obj_set_x(state->visible_label, -state->offset);
    lv_obj_set_x(state->cursor, x - state->offset);
}

static void refresh_label_state(m3_tpl_secure_text_field_state_t *state) {
    const char *title = lv_label_get_text(state->caption);
    const bool has_title = title && title[0];
    const bool raised = (state->focused && !state->cfg.disabled) || state->length > 0;
    lv_obj_set_hidden(state->caption, !raised || !has_title);
    lv_obj_set_hidden(state->hint, raised || !has_title);
}

static void refresh_text(m3_tpl_secure_text_field_state_t *state) {
    const char *bullet = m3_field_secure_mask_utf8();
    const size_t bullet_width = strlen(bullet);
    size_t offset = 0;
    for (size_t position = 0; position < state->length; position = next_position(state, position)) {
        memcpy(state->mask + offset, bullet, bullet_width);
        offset += bullet_width;
    }
    state->mask[offset] = 0;

    lv_label_set_text_static(state->label, state->mask);
    lv_label_set_text_static(state->visible_label, state->revealed ? state->text : "");
    lv_obj_set_hidden(state->label, state->revealed);
    lv_obj_set_hidden(state->visible_label, !state->revealed);
    lv_obj_set_hidden(state->cursor,
                      !state->focused || state->cfg.disabled || state->cfg.read_only);
    refresh_label_state(state);
    position_text(state);
    lv_obj_invalidate(state->face);
}

static bool editable(const m3_tpl_secure_text_field_state_t *state) {
    return state && state->root && !state->cfg.disabled && !state->cfg.read_only;
}

bool m3_tpl_secure_text_field_insert(m3_tpl_secure_text_field_state_t *state, const char *text) {
    if (!editable(state) || !text || !text[0]) {
        return false;
    }

    const size_t size = strlen(text);
    if (size > M3_SECURE_TEXT_FIELD_MAX_BYTES - state->length) {
        return false;
    }
    for (size_t position = 0; position < size;) {
        uint32_t codepoint = 0;
        const size_t width = read_codepoint(text + position, size - position, &codepoint);
        if (!width || !single_line(codepoint)) {
            return false;
        }
        position += width;
    }

    char insertion[M3_SECURE_TEXT_FIELD_MAX_BYTES];
    memcpy(insertion, text, size);
    memmove(state->text + state->caret + size, state->text + state->caret,
            state->length - state->caret + 1);
    memcpy(state->text + state->caret, insertion, size);
    erase_bytes(insertion, size);
    state->caret += size;
    state->length += size;
    refresh_text(state);
    return true;
}

static void remove_between(m3_tpl_secure_text_field_state_t *state, size_t start, size_t end) {
    memmove(state->text + start, state->text + end, state->length - end + 1);
    state->length -= end - start;
    erase_bytes(state->text + state->length + 1, end - start);
    state->caret = start;
    refresh_text(state);
}

bool m3_tpl_secure_text_field_backspace(m3_tpl_secure_text_field_state_t *state) {
    if (!editable(state) || state->caret == 0) {
        return false;
    }
    remove_between(state, previous_position(state), state->caret);
    return true;
}

void m3_tpl_secure_text_field_set_caret(m3_tpl_secure_text_field_state_t *state,
                                        size_t codepoint_index) {
    if (!state || !state->root || state->cfg.disabled) {
        return;
    }
    state->caret = 0;
    while (codepoint_index > 0 && state->caret < state->length) {
        state->caret = next_position(state, state->caret);
        --codepoint_index;
    }
    position_text(state);
}

static void apply_visibility(const m3_tpl_secure_text_field_state_t *state) {
    const float amount = m3_lerp((float)LV_OPA_40, (float)LV_OPA_COVER, state->visibility.position);
    const float limit = state->cfg.disabled ? (float)M3_DISABLED_CONTENT : (float)LV_OPA_COVER;
    const float opacity = amount * (limit / (float)LV_OPA_COVER);
    lv_obj_set_style_text_opa(active_label(state),
                              (lv_opa_t)fminf(fmaxf(opacity, 0.0f), (float)LV_OPA_COVER),
                              LV_PART_MAIN);
}

static void wake_clock(m3_tpl_secure_text_field_state_t *state) {
    if (state->clock) {
        state->last_tick = lv_tick_get();
        lv_timer_reset(state->clock);
        lv_timer_resume(state->clock);
    }
}

static void update_icon(const m3_tpl_secure_text_field_state_t *state) {
    const m3_material_symbol_t glyph =
        state->revealed ? M3_MATERIAL_SYMBOL_VISIBILITY : M3_MATERIAL_SYMBOL_VISIBILITY_OFF;
    const lv_color_t ink =
        m3_field_prefix_color(&state->ctx->colors, state->cfg.error, state->cfg.disabled);
    (void)m3_material_symbol_apply(state->icon, glyph, state->ctx->density, ink);
    lv_obj_center(state->icon);
    lv_obj_set_style_opa(state->icon,
                         state->cfg.disabled ? (lv_opa_t)M3_DISABLED_CONTENT : LV_OPA_COVER, 0);
}

void m3_tpl_secure_text_field_toggle(m3_tpl_secure_text_field_state_t *state) {
    if (!state || !state->root || state->cfg.disabled) {
        return;
    }
    state->revealed = !state->revealed;
    state->visibility.position = state->clock && state->ctx->motion != M3_REDUCED ? 0.0f : 1.0f;
    state->visibility.velocity = 0.0f;
    m3_spring_target(&state->visibility, 1.0f, state->ctx->motion, M3_FAST_EFFECTS);
    refresh_text(state);
    update_icon(state);
    apply_visibility(state);
    lv_obj_invalidate(state->target);
    wake_clock(state);
}

static void animate(lv_timer_t *timer) {
    m3_tpl_secure_text_field_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float elapsed = (float)(now - state->last_tick) / 1000.0f;
    state->last_tick = now;

    (void)m3_spring_step(&state->visibility, fminf(elapsed, 0.05f));
    const bool settled = fabsf(state->visibility.position - 1.0f) < 0.001f &&
                         fabsf(state->visibility.velocity) < 0.01f;
    if (settled) {
        state->visibility.position = 1.0f;
        state->visibility.velocity = 0.0f;
    }
    apply_visibility(state);
    if (state->ripple.active) {
        (void)m3_ripple_tick(&state->ripple, now, accent(state), state->ctx->motion == M3_REDUCED);
    }
    if (settled && !state->ripple.active) {
        lv_timer_pause(timer);
    }
}

static void draw_plate(lv_event_t *event) {
    m3_tpl_secure_text_field_state_t *state = lv_event_get_user_data(event);
    const m3_density_t d = state->ctx->density;
    const bool active = state->focused && !state->cfg.disabled;
    const bool raised = active || state->length > 0;
    lv_area_t area;
    lv_obj_get_coords(state->face, &area);
    m3_field_paint_t paint = {
        .variant = M3_FIELD_OUTLINED,
        .stroke = accent(state),
        .stroke_opa = state->cfg.disabled ? (lv_opa_t)M3_DISABLED_CONTENT : LV_OPA_COVER,
        .stroke_dp = active ? 2 : 1,
    };
    m3_field_notch_from_label(state->caption, &area, d, raised, &paint.notch_left,
                              &paint.notch_right);
    m3_field_draw(lv_event_get_layer(event), &area, d, &paint);
}

static void visibility_event(lv_event_t *event) {
    m3_tpl_secure_text_field_state_t *state = lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (state->cfg.disabled) {
        return;
    }
    if (code == LV_EVENT_CLICKED) {
        m3_tpl_secure_text_field_toggle(state);
    } else if (code == LV_EVENT_PRESSED) {
        m3_ripple_press(&state->ripple, lv_tick_get());
        wake_clock(state);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        m3_ripple_release(&state->ripple, lv_tick_get());
        wake_clock(state);
    }
}

static void insert_key(m3_tpl_secure_text_field_state_t *state, uint32_t key) {
    if (!single_line(key) || (key >= 55296u && key <= 57343u) || key > 1114111u) {
        return;
    }

    const size_t size = key < 128u ? 1u : key < 2048u ? 2u : key < 65536u ? 3u : 4u;
    unsigned char encoded[5] = {0};
    for (size_t i = size - 1; i > 0; --i) {
        encoded[i] = (unsigned char)(128u | (key & 63u));
        key >>= 6;
    }
    static const unsigned char lead[] = {0, 0, 192, 224, 240};
    encoded[0] = (unsigned char)(lead[size] | key);
    (void)m3_tpl_secure_text_field_insert(state, (const char *)encoded);
    erase_bytes((char *)encoded, sizeof(encoded));
}

static void key_event(m3_tpl_secure_text_field_state_t *state, uint32_t key) {
    switch (key) {
    case LV_KEY_LEFT:
        if (state->caret > 0) {
            state->caret = previous_position(state);
        }
        break;
    case LV_KEY_RIGHT:
        if (state->caret < state->length) {
            state->caret = next_position(state, state->caret);
        }
        break;
    case LV_KEY_HOME:
        state->caret = 0;
        break;
    case LV_KEY_END:
        state->caret = state->length;
        break;
    case LV_KEY_BACKSPACE:
        (void)m3_tpl_secure_text_field_backspace(state);
        return;
    case LV_KEY_DEL:
        if (editable(state) && state->caret < state->length) {
            remove_between(state, state->caret, next_position(state, state->caret));
        }
        return;
    case LV_KEY_ENTER:
        m3_tpl_secure_text_field_toggle(state);
        return;
    default:
        insert_key(state, key);
        return;
    }
    position_text(state);
}

static void viewport_event(lv_event_t *event) {
    m3_tpl_secure_text_field_state_t *state = lv_event_get_user_data(event);
    if (state->root) {
        position_text(state);
    }
}

static void root_event(lv_event_t *event) {
    m3_tpl_secure_text_field_state_t *state = lv_event_get_user_data(event);
    switch (lv_event_get_code(event)) {
    case LV_EVENT_DELETE:
        state->root = NULL;
        /* The demo can free state before LVGL deletes the children. */
        lv_obj_remove_event_cb(state->target, visibility_event);
        lv_obj_remove_event_cb(state->viewport, viewport_event);
        if (state->clock) {
            lv_timer_delete(state->clock);
            state->clock = NULL;
        }
        lv_label_set_text_static(state->visible_label, "");
        lv_label_set_text_static(state->label, "");
        erase_bytes(state->text, sizeof(state->text));
        state->caret = 0;
        state->length = 0;
        state->revealed = false;
        break;
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        state->focused = lv_event_get_code(event) == LV_EVENT_FOCUSED;
        m3_tpl_secure_text_field_sync(state, &state->cfg);
        break;
    case LV_EVENT_KEY:
        if (!state->cfg.disabled) {
            key_event(state, lv_event_get_key(event));
        }
        break;
    default:
        break;
    }
}

void m3_tpl_secure_text_field_sync(m3_tpl_secure_text_field_state_t *state,
                                   const m3_tpl_secure_text_field_cfg_t *cfg) {
    if (!state || !state->root || !cfg) {
        return;
    }
    state->cfg = *cfg;
    if (cfg->disabled) {
        state->revealed = false;
        state->ripple.active = false;
        state->ripple.lifting = false;
        lv_obj_set_hidden(state->ripple.dot, true);
        state->visibility.position = 1.0f;
        state->visibility.velocity = 0.0f;
    }

    const m3_colors_t *colors = &state->ctx->colors;
    const bool active = state->focused && !cfg->disabled;
    const lv_color_t stroke = accent(state);
    const lv_color_t secondary = cfg->disabled ? colors->on_surface : colors->on_surface_variant;
    const lv_color_t caption_color = !cfg->disabled && (cfg->error || active) ? stroke : secondary;
    const lv_opa_t content_opa = cfg->disabled ? (lv_opa_t)M3_DISABLED_CONTENT : LV_OPA_COVER;
    lv_obj_set_clickable(state->root, !cfg->disabled);
    lv_obj_set_click_focusable(state->root, !cfg->disabled);
    lv_obj_set_clickable(state->target, !cfg->disabled);
    lv_label_set_text(state->caption, cfg->label ? cfg->label : "");
    lv_label_set_text(state->hint, cfg->label ? cfg->label : "");
    lv_obj_set_style_text_color(state->caption, caption_color, LV_PART_MAIN);
    lv_obj_set_style_text_color(state->hint, caption_color, LV_PART_MAIN);
    lv_obj_set_style_text_color(state->label, colors->on_surface, LV_PART_MAIN);
    lv_obj_set_style_text_color(state->visible_label, colors->on_surface, LV_PART_MAIN);
    lv_obj_set_style_text_color(
        state->supporting, !cfg->disabled && cfg->error ? colors->error : secondary, LV_PART_MAIN);
    lv_obj_set_style_text_opa(state->caption, content_opa, LV_PART_MAIN);
    lv_obj_set_style_text_opa(state->hint, content_opa, LV_PART_MAIN);
    lv_obj_set_style_text_opa(state->label, content_opa, LV_PART_MAIN);
    lv_obj_set_style_text_opa(state->visible_label, content_opa, LV_PART_MAIN);
    lv_obj_set_style_text_opa(state->supporting, content_opa, LV_PART_MAIN);
    lv_obj_set_style_bg_color(state->cursor, stroke, LV_PART_MAIN);
    lv_label_set_text(state->supporting, cfg->supporting_text ? cfg->supporting_text : "");
    lv_obj_set_hidden(state->supporting, !cfg->supporting_text || !cfg->supporting_text[0]);
    update_icon(state);
    refresh_text(state);
    apply_visibility(state);
    lv_obj_invalidate(state->face);
    lv_obj_invalidate(state->target);
}

static lv_obj_t *input_label(lv_obj_t *parent, m3_density_t density) {
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_clickable(label, false);
    lv_obj_set_click_focusable(label, false);
    m3_field_apply_label(label, density, false);
    lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(label, LV_SIZE_CONTENT);
    return label;
}

lv_obj_t *m3_tpl_secure_text_field_create(lv_obj_t *parent, const m3_context_t *ctx,
                                          m3_tpl_secure_text_field_state_t *state,
                                          const m3_tpl_secure_text_field_cfg_t *cfg) {
    *state = (m3_tpl_secure_text_field_state_t){.ctx = ctx};
    const m3_density_t d = ctx->density;
    state->root = m3_box(parent);
    lv_obj_set_size(state->root, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_overflow_visible(state->root, true);
    lv_obj_set_flex_flow(state->root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(state->root, m3_dp(d, 4), LV_PART_MAIN);

    state->face = m3_box(state->root);
    const int32_t min_height = m3_dp(d, 56);
    const int32_t type_height = m3_sp(d, 44) + m3_dp(d, 8);
    lv_obj_set_size(state->face, lv_pct(100), type_height > min_height ? type_height : min_height);
    m3_field_allow_overflow(state->face);
    lv_obj_add_event_cb(state->face, draw_plate, LV_EVENT_DRAW_MAIN, state);

    lv_obj_t *body = m3_box(state->face);
    lv_obj_set_size(body, lv_pct(100), lv_pct(100));
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_left(body, m3_dp(d, 16), LV_PART_MAIN);
    lv_obj_set_style_pad_right(body, m3_dp(d, 2), LV_PART_MAIN);
    lv_obj_set_style_pad_column(body, m3_dp(d, 4), LV_PART_MAIN);

    state->viewport = m3_box(body);
    lv_obj_set_size(state->viewport, 0, m3_sp(d, 24));
    lv_obj_set_flex_grow(state->viewport, 1);
    lv_obj_set_overflow_visible(state->viewport, false);
    state->label = input_label(state->viewport, d);
    state->visible_label = input_label(state->viewport, d);
    state->cursor = m3_box(state->viewport);
    lv_obj_set_size(state->cursor, m3_dp(d, 2), m3_sp(d, 20));
    lv_obj_set_y(state->cursor, m3_dp(d, 1));
    lv_obj_set_style_bg_opa(state->cursor, LV_OPA_COVER, LV_PART_MAIN);

    state->target = m3_box(body);
    lv_obj_set_size(state->target, m3_dp(d, 48), m3_dp(d, 48));
    lv_obj_set_click_focusable(state->target, false);
    lv_obj_set_style_radius(state->target, m3_dp(d, 24), LV_PART_MAIN);
    lv_obj_set_style_clip_corner(state->target, true, LV_PART_MAIN);
    m3_ripple_init(&state->ripple, state->target);
    state->icon = lv_image_create(state->target);
    lv_obj_center(state->icon);
    lv_obj_add_event_cb(state->target, visibility_event, LV_EVENT_ALL, state);

    state->hint = lv_label_create(state->face);
    lv_obj_set_clickable(state->hint, false);
    lv_obj_set_click_focusable(state->hint, false);
    m3_field_apply_label(state->hint, d, false);
    lv_label_set_long_mode(state->hint, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(state->hint, lv_pct(100));
    lv_obj_set_style_pad_left(state->hint, m3_dp(d, 16), LV_PART_MAIN);
    lv_obj_set_style_pad_right(state->hint, m3_dp(d, 56), LV_PART_MAIN);
    lv_obj_align(state->hint, LV_ALIGN_LEFT_MID, 0, 0);

    state->caption = lv_label_create(state->face);
    lv_obj_set_clickable(state->caption, false);
    lv_obj_set_click_focusable(state->caption, false);
    m3_field_apply_label(state->caption, d, true);
    lv_label_set_long_mode(state->caption, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(state->caption, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(state->caption, lv_pct(80), LV_PART_MAIN);
    const lv_font_t *caption_font = lv_obj_get_style_text_font(state->caption, LV_PART_MAIN);
    const int32_t caption_height = lv_font_get_line_height(caption_font);
    const int32_t caption_half = caption_height / 2;
    const int32_t top_room = m3_field_top_room(d, caption_font);
    lv_obj_set_pos(state->caption, m3_dp(d, 16), -caption_half);
    lv_obj_set_style_pad_top(state->root, top_room, LV_PART_MAIN);
    lv_obj_set_ext_draw_size(state->face, top_room + m3_dp(d, 1));
    lv_obj_refresh_ext_draw_size(state->face);

    state->supporting = lv_label_create(state->root);
    lv_obj_set_width(state->supporting, lv_pct(100));
    lv_obj_set_style_pad_hor(state->supporting, m3_dp(d, 16), LV_PART_MAIN);
    m3_type_apply(state->supporting, d, M3_BODY_SMALL, false);

    state->visibility.position = 1.0f;
    m3_spring_target(&state->visibility, 1.0f, ctx->motion, M3_FAST_EFFECTS);
    state->clock = lv_timer_create(animate, 16, state);
    if (state->clock) {
        lv_timer_pause(state->clock);
    }
    m3_field_allow_overflow(state->face);
    lv_obj_add_event_cb(state->root, root_event, LV_EVENT_ALL, state);
    lv_obj_add_event_cb(state->viewport, viewport_event, LV_EVENT_SIZE_CHANGED, state);
    m3_tpl_secure_text_field_sync(state, cfg);
    lv_group_t *group = lv_group_get_default();
    if (group && !state->cfg.disabled) {
        lv_group_add_obj(group, state->root);
    }
    return state->root;
}

void m3_tpl_secure_text_field_destroy(m3_tpl_secure_text_field_state_t *state) {
    if (state && state->root) {
        lv_obj_delete(state->root);
    }
}

static void delete_demo_state(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

void m3_tpl_secure_text_field_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const m3_tpl_secure_text_field_cfg_t examples[] = {
        {.label = "Password", .supporting_text = "Visibility off"},
        {.label = "Password", .supporting_text = "Visibility on", .read_only = true},
        {.label = "Password", .supporting_text = "Enter a password", .error = true},
        {.label = "Password", .supporting_text = "Sign-in unavailable", .disabled = true},
    };
    const m3_density_t d = ctx->density;
    for (size_t row_index = 0; row_index < 2; ++row_index) {
        lv_obj_t *row = m3_box(stage);
        lv_obj_set_width(row, lv_pct(100));
        lv_obj_set_height(row, LV_SIZE_CONTENT);
        lv_obj_set_style_max_width(row, m3_dp(d, 720), LV_PART_MAIN);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        lv_obj_set_style_pad_column(row, m3_dp(d, 16), LV_PART_MAIN);

        lv_obj_t *cells[2];
        for (size_t i = 0; i < 2; ++i) {
            cells[i] = m3_box(row);
            lv_obj_set_size(cells[i], 0, LV_SIZE_CONTENT);
            lv_obj_set_flex_grow(cells[i], 1);
        }
        for (size_t column = 0; column < 2; ++column) {
            const size_t i = row_index * 2 + column;
            m3_tpl_secure_text_field_state_t *state = lv_malloc(sizeof(*state));
            if (!state) {
                return;
            }
            m3_tpl_secure_text_field_cfg_t cfg = examples[i];
            cfg.read_only = false;
            lv_obj_t *root = m3_tpl_secure_text_field_create(cells[column], ctx, state, &cfg);
            if (i < 2) {
                (void)m3_tpl_secure_text_field_insert(state, "Sample text");
            }
            if (examples[i].read_only) {
                m3_tpl_secure_text_field_sync(state, &examples[i]);
                m3_tpl_secure_text_field_toggle(state);
            }
            if (i == 0) {
                (void)lv_obj_send_event(root, LV_EVENT_FOCUSED, NULL);
            }
            lv_obj_add_event_cb(root, delete_demo_state, LV_EVENT_DELETE, state);
        }
    }
}

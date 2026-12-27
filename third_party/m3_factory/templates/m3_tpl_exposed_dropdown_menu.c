#include "m3_tpl_exposed_dropdown_menu.h"

#include <math.h>
#include <string.h>

static lv_obj_t *make_label(lv_obj_t *parent, m3_density_t d, m3_type_role_t role) {
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_clickable(label, false);
    m3_type_apply(label, d, role, false);
    return label;
}

static lv_obj_t *make_field_label(lv_obj_t *parent, m3_density_t d, bool floating) {
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_clickable(label, false);
    m3_field_apply_label(label, d, floating);
    return label;
}

static void position_value(m3_tpl_exposed_dropdown_menu_state_t *state) {
    const m3_density_t d = state->ctx->density;
    const bool show = state->focused && state->cfg.editable && !state->cfg.disabled;
    const int32_t available = lv_obj_get_content_width(state->viewport);
    lv_obj_set_hidden(state->caret, !show || available <= 0);
    if (!show || available <= 0) {
        lv_obj_set_x(state->value, 0);
        return;
    }

    lv_point_t size;
    lv_text_get_size(&size, state->cfg.text, lv_obj_get_style_text_font(state->value, 0),
                     lv_obj_get_style_text_letter_space(state->value, 0), 0, LV_COORD_MAX,
                     LV_TEXT_FLAG_EXPAND);
    const int32_t caret_width = m3_dp(d, 2);
    const int32_t end = size.x + (*state->cfg.text ? m3_dp(d, 1) : 0);
    const int32_t limit = LV_MAX(0, available - caret_width);
    const int32_t shift = LV_MAX(0, end - limit);
    lv_obj_set_x(state->value, -shift);
    lv_obj_set_x(state->caret, end - shift);
}

static void draw_plate(lv_event_t *event) {
    m3_tpl_exposed_dropdown_menu_state_t *state = lv_event_get_user_data(event);
    const m3_density_t d = state->ctx->density;
    const m3_colors_t *c = &state->ctx->colors;
    const bool disabled = state->cfg.disabled;
    const bool active = !disabled && (state->focused || state->cfg.open);
    const lv_color_t accent = active ? c->primary : c->on_surface_variant;
    const lv_color_t stroke = disabled ? c->on_surface : accent;
    const lv_opa_t ink = disabled ? (lv_opa_t)M3_DISABLED_CONTENT : LV_OPA_COVER;
    lv_color_t fill = c->surface_container_highest;
    if (!disabled && lv_obj_has_state(state->root, LV_STATE_HOVERED)) {
        fill = lv_color_mix(c->on_surface, fill, m3_state_alpha(M3_HOVER));
    }
    lv_area_t area;
    lv_obj_get_coords(state->root, &area);
    m3_field_paint_t paint = {
        .variant = M3_FIELD_FILLED,
        .fill = fill,
        .surface = c->surface,
        .stroke = stroke,
        .underline = stroke,
        .fill_opa = disabled ? (lv_opa_t)M3_DISABLED_CONTAINER : LV_OPA_COVER,
        .stroke_opa = ink,
        .underline_opa = ink,
        .stroke_dp = active ? 2 : 1,
        .show_underline = true,
    };
    m3_field_draw(lv_event_get_layer(event), &area, d, &paint);
}

static void paint_field(m3_tpl_exposed_dropdown_menu_state_t *state) {
    const m3_density_t d = state->ctx->density;
    const m3_colors_t *c = &state->ctx->colors;
    const bool active = !state->cfg.disabled && (state->focused || state->cfg.open);
    const lv_color_t accent = active ? c->primary : c->on_surface_variant;
    const lv_opa_t ink = state->cfg.disabled ? (lv_opa_t)M3_DISABLED_CONTENT : LV_OPA_COVER;
    lv_obj_set_style_text_color(state->label, accent, 0);
    lv_obj_set_style_text_color(state->value, c->on_surface, 0);
    lv_obj_set_style_text_opa(state->label, ink, 0);
    lv_obj_set_style_text_opa(state->value, ink, 0);
    lv_obj_set_style_opa(state->arrow, ink, 0);
    const m3_material_symbol_t glyph =
        state->cfg.open ? M3_MATERIAL_SYMBOL_ARROW_DROP_UP : M3_MATERIAL_SYMBOL_ARROW_DROP_DOWN;
    (void)m3_material_symbol_apply(state->arrow, glyph, d, accent);
    lv_obj_align(state->arrow, LV_ALIGN_RIGHT_MID, m3_dp(d, 36), 0);
    m3_focus_ring(state->root, d, c->primary, state->focused && !state->cfg.disabled);
    position_value(state);
    lv_obj_invalidate(state->root);
}

static void wake_clock(m3_tpl_exposed_dropdown_menu_state_t *state) {
    if (state->clock) {
        state->last_tick = lv_tick_get();
        lv_timer_resume(state->clock);
    }
}

static void detach_row_ripple(m3_tpl_exposed_dropdown_menu_state_t *state) {
    if (!state->row_ripple.dot) {
        return;
    }
    state->row_ripple.active = false;
    state->row_ripple.lifting = false;
    lv_obj_set_hidden(state->row_ripple.dot, true);
    if (state->overlay && lv_obj_get_parent(state->row_ripple.dot) != state->overlay) {
        lv_obj_set_parent(state->row_ripple.dot, state->overlay);
    }
}

static bool spring_settled(const m3_spring_t *spring) {
    return fabsf(spring->position - spring->target) < 0.001f && fabsf(spring->velocity) < 0.01f;
}

static void apply_open_motion(m3_tpl_exposed_dropdown_menu_state_t *state) {
    if (!state->popup) {
        return;
    }
    const float pos = LV_CLAMP(0.0f, state->open_spring.position, 1.0f);
    const int32_t shift =
        (int32_t)lroundf((1.0f - pos) * (float)m3_dp(state->ctx->density, state->above ? 8 : -8));
    lv_obj_set_style_translate_y(state->popup, shift, 0);
    lv_obj_set_style_opa(state->popup, (lv_opa_t)lroundf(pos * (float)LV_OPA_COVER), 0);
}

static void viewport_resized(lv_event_t *event) {
    m3_tpl_exposed_dropdown_menu_state_t *state = lv_event_get_user_data(event);
    position_value(state);
}

static void set_highlight(m3_tpl_exposed_dropdown_menu_state_t *state, lv_obj_t *row) {
    const m3_density_t d = state->ctx->density;
    const lv_color_t ring = state->ctx->colors.primary;
    if (state->highlight) {
        lv_obj_set_state(state->highlight, LV_STATE_USER_1, false);
        m3_focus_ring(state->highlight, d, ring, false);
    }
    state->highlight = row;
    if (row) {
        lv_obj_set_state(row, LV_STATE_USER_1, true);
        m3_focus_ring(row, d, ring, true);
        lv_obj_scroll_to_view(row, LV_ANIM_OFF);
    }
}

static void close_popup(m3_tpl_exposed_dropdown_menu_state_t *state) {
    state->cfg.open = false;
    set_highlight(state, NULL);
    if (state->row_ripple.active && !state->row_ripple.lifting) {
        m3_ripple_release(&state->row_ripple, lv_tick_get());
    }
    if (state->ctx->motion == M3_REDUCED || !state->overlay || lv_obj_is_hidden(state->overlay)) {
        state->closing = false;
        state->open_spring.position = 0.0f;
        state->open_spring.velocity = 0.0f;
        state->open_spring.target = 0.0f;
        apply_open_motion(state);
        detach_row_ripple(state);
        if (state->overlay) {
            lv_obj_set_hidden(state->overlay, true);
        }
        if (!state->anchor_ripple.active) {
            lv_timer_pause(state->clock);
        }
    } else {
        state->closing = true;
        m3_spring_target(&state->open_spring, 0.0f, state->ctx->motion, M3_FAST_SPATIAL);
        wake_clock(state);
    }
    paint_field(state);
}

static bool place_popup(m3_tpl_exposed_dropdown_menu_state_t *state) {
    const m3_density_t d = state->ctx->density;
    lv_display_t *display = lv_obj_get_display(state->root);
    const int32_t sw = lv_display_get_horizontal_resolution(display);
    const int32_t sh = lv_display_get_vertical_resolution(display);
    lv_area_t anchor;
    lv_obj_get_coords(state->root, &anchor);
    if (anchor.y2 < 0 || anchor.y1 >= sh || anchor.x2 < 0 || anchor.x1 >= sw) {
        return false;
    }

    const int32_t gap = m3_dp(d, 4);
    const int32_t edge = m3_dp(d, 8);
    const int32_t start = LV_MIN(edge, sh / 2);
    const int32_t end = sh - start;
    const int32_t below_y = LV_CLAMP(start, anchor.y2 + 1 + gap, end);
    const int32_t above_y = LV_CLAMP(start, anchor.y1 - gap, end);
    const int32_t below = end - below_y;
    const int32_t above = above_y - start;
    const int64_t wanted =
        (int64_t)lv_obj_get_child_count(state->popup) * m3_dp(d, 48) + (int64_t)m3_dp(d, 8) * 2;
    state->above = wanted > below && above > below;
    const int32_t space = state->above ? above : below;
    if (space <= 0) {
        return false;
    }
    const int32_t h = (int32_t)LV_MIN(wanted, space);
    const int32_t w = LV_MIN(lv_area_get_width(&anchor), sw);
    if (w <= 0) {
        return false;
    }
    lv_obj_set_size(state->popup, w, h);
    lv_obj_set_pos(state->popup, LV_CLAMP(0, anchor.x1, sw - w),
                   state->above ? above_y - h : below_y);
    return true;
}

static void follow_anchor(lv_timer_t *timer) {
    m3_tpl_exposed_dropdown_menu_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float seconds = fminf((float)(now - state->last_tick) * 0.001f, 0.05f);
    state->last_tick = now;
    const bool reduced = state->ctx->motion == M3_REDUCED;
    if (state->cfg.open && !place_popup(state)) {
        close_popup(state);
    }
    if (!spring_settled(&state->open_spring)) {
        (void)m3_spring_step(&state->open_spring, seconds);
        if (spring_settled(&state->open_spring)) {
            state->open_spring.position = state->open_spring.target;
            state->open_spring.velocity = 0.0f;
        }
        apply_open_motion(state);
    }
    if (state->closing && spring_settled(&state->open_spring)) {
        state->closing = false;
        detach_row_ripple(state);
        if (state->overlay) {
            lv_obj_set_hidden(state->overlay, true);
        }
    }
    if (state->anchor_ripple.active) {
        (void)m3_ripple_tick(&state->anchor_ripple, now, state->ctx->colors.primary, reduced);
    }
    if (state->row_ripple.active) {
        (void)m3_ripple_tick(&state->row_ripple, now, state->row_ripple_ink, reduced);
    }
    if (!state->cfg.open && !state->closing && !state->anchor_ripple.active &&
        !state->row_ripple.active) {
        lv_timer_pause(timer);
    }
}

static void choose(m3_tpl_exposed_dropdown_menu_state_t *state, lv_obj_t *row) {
    const m3_tpl_exposed_dropdown_menu_item_t *item = lv_obj_get_user_data(row);
    if (!state->cfg.open || !item || item->disabled) {
        return;
    }
    state->cfg.selected_id = item->id;
    state->cfg.has_selection = true;
    state->filtering = false;
    lv_label_set_text(state->value, item->label);
    state->cfg.text = lv_label_get_text(state->value);
    close_popup(state);
    if (state->cfg.activate) {
        state->cfg.activate(state->cfg.user, item->id);
    }
}

static void row_event(lv_event_t *event) {
    m3_tpl_exposed_dropdown_menu_state_t *state = lv_event_get_user_data(event);
    if (!state->ctx || !state->root) {
        return;
    }
    lv_obj_t *row = lv_event_get_current_target(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_CLICKED) {
        choose(state, row);
    } else if (code == LV_EVENT_PRESSED && state->row_ripple.dot) {
        const m3_tpl_exposed_dropdown_menu_item_t *item = lv_obj_get_user_data(row);
        const bool selected =
            item && state->cfg.has_selection && item->id == state->cfg.selected_id;
        state->row_ripple_ink =
            selected ? state->ctx->colors.on_secondary_container : state->ctx->colors.on_surface;
        lv_obj_set_parent(state->row_ripple.dot, row);
        m3_ripple_press(&state->row_ripple, lv_tick_get());
        wake_clock(state);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (state->row_ripple.active && !state->row_ripple.lifting) {
            m3_ripple_release(&state->row_ripple, lv_tick_get());
            wake_clock(state);
        }
    }
}

static unsigned char fold_ascii(unsigned char c) {
    return c >= 'A' && c <= 'Z' ? (unsigned char)(c + ('a' - 'A')) : c;
}

static bool matches(const char *label, const char *query) {
    if (!*query) {
        return true;
    }
    for (; *label; ++label) {
        const char *a = label;
        const char *b = query;
        while (*a && *b && fold_ascii((unsigned char)*a) == fold_ascii((unsigned char)*b)) {
            ++a;
            ++b;
        }
        if (!*b) {
            return true;
        }
    }
    return false;
}

static void add_row(m3_tpl_exposed_dropdown_menu_state_t *state,
                    const m3_tpl_exposed_dropdown_menu_item_t *item) {
    const m3_density_t d = state->ctx->density;
    const m3_colors_t *c = &state->ctx->colors;
    const bool enabled = item && !item->disabled;
    const bool selected = item && state->cfg.has_selection && item->id == state->cfg.selected_id;
    const lv_color_t bg = selected ? c->secondary_container : c->surface_container;
    const lv_color_t ink = selected ? c->on_secondary_container : c->on_surface;
    lv_obj_t *row = m3_box(state->popup);
    lv_obj_set_user_data(row, (void *)item);
    lv_obj_set_size(row, lv_pct(100), m3_dp(d, 48));
    lv_obj_set_clickable(row, enabled);
    lv_obj_set_click_focusable(row, false);
    lv_obj_set_style_pad_hor(row, m3_dp(d, 16), 0);
    lv_obj_set_style_pad_column(row, m3_dp(d, 8), 0);
    lv_obj_set_style_radius(row, m3_dp(d, 4), 0);
    lv_obj_set_style_bg_color(row, bg, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    if (enabled) {
        lv_obj_set_style_clip_corner(row, true, 0);
        lv_obj_set_style_bg_color(row, lv_color_mix(ink, bg, m3_state_alpha(M3_HOVER)),
                                  LV_STATE_HOVERED);
        lv_obj_set_style_bg_color(row, lv_color_mix(ink, bg, m3_state_alpha(M3_FOCUS)),
                                  LV_STATE_USER_1);
        lv_obj_add_event_cb(row, row_event, LV_EVENT_ALL, state);
    }
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_t *label = make_label(row, d, M3_LABEL_LARGE);
    lv_obj_set_width(label, 0);
    lv_obj_set_flex_grow(label, 1);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_label_set_text(label, item ? item->label : "No matches");
    lv_obj_set_style_text_color(label, item ? ink : c->on_surface_variant, 0);
    if (item && item->disabled) {
        lv_obj_set_style_text_opa(label, (lv_opa_t)M3_DISABLED_CONTENT, 0);
    }
    if (selected) {
        lv_obj_t *check = make_label(row, d, M3_LABEL_LARGE);
        lv_label_set_text_static(check, LV_SYMBOL_OK);
        lv_obj_set_style_text_color(check, ink, 0);
    }
}

static void open_popup(m3_tpl_exposed_dropdown_menu_state_t *state) {
    if (!state->popup || state->cfg.disabled || !state->cfg.items || !state->cfg.count) {
        return;
    }
    state->highlight = NULL;
    detach_row_ripple(state);
    lv_obj_clean(state->popup);
    for (size_t i = 0; i < state->cfg.count; ++i) {
        const m3_tpl_exposed_dropdown_menu_item_t *item = &state->cfg.items[i];
        if (!state->filtering || matches(item->label, state->cfg.text)) {
            add_row(state, item);
        }
    }
    if (!lv_obj_get_child_count(state->popup)) {
        add_row(state, NULL);
    }
    lv_obj_update_layout(state->root);
    if (!place_popup(state)) {
        close_popup(state);
        return;
    }
    state->cfg.open = true;
    state->closing = false;
    lv_obj_move_foreground(state->overlay);
    lv_obj_set_hidden(state->overlay, false);
    lv_obj_update_layout(state->popup);
    lv_obj_scroll_to_y(state->popup, 0, LV_ANIM_OFF);
    if (state->ctx->motion == M3_REDUCED) {
        state->open_spring.position = 1.0f;
        state->open_spring.velocity = 0.0f;
        state->open_spring.target = 1.0f;
    } else {
        m3_spring_target(&state->open_spring, 1.0f, state->ctx->motion, M3_FAST_SPATIAL);
    }
    apply_open_motion(state);
    wake_clock(state);
    paint_field(state);
}

bool m3_tpl_exposed_dropdown_menu_edit(m3_tpl_exposed_dropdown_menu_state_t *state,
                                       const char *text) {
    if (!state->root || !state->cfg.editable || state->cfg.disabled || !text ||
        strpbrk(text, "\r\n\t") || strcmp(text, state->cfg.text) == 0) {
        return false;
    }
    lv_label_set_text(state->value, text);
    state->cfg.text = lv_label_get_text(state->value);
    state->cfg.has_selection = false;
    state->filtering = true;
    open_popup(state);
    paint_field(state);
    if (state->cfg.changed) {
        state->cfg.changed(state->cfg.user, state->cfg.text);
    }
    return true;
}

static void edit_key(m3_tpl_exposed_dropdown_menu_state_t *state, uint32_t key) {
    const char *old = state->cfg.text;
    size_t length = strlen(old);
    const bool erase = key == LV_KEY_BACKSPACE;
    if (erase) {
        if (!length) {
            return;
        }
        do {
            --length;
        } while (length && ((unsigned char)old[length] >> 6) == 2);
    } else if (length > SIZE_MAX - 2) {
        return;
    }
    char *text = lv_malloc(length + (erase ? 1U : 2U));
    if (!text) {
        return;
    }
    memcpy(text, old, length);
    if (!erase) {
        text[length++] = (char)key;
    }
    text[length] = '\0';
    m3_tpl_exposed_dropdown_menu_edit(state, text);
    lv_free(text);
}

static void move_highlight(m3_tpl_exposed_dropdown_menu_state_t *state, bool forward) {
    if (!state->cfg.open) {
        open_popup(state);
    }
    if (!state->cfg.open) {
        return;
    }
    const int64_t count = lv_obj_get_child_count(state->popup);
    const int64_t current =
        state->highlight ? (int64_t)lv_obj_get_index(state->highlight) : (forward ? -1 : count);
    const int32_t step = forward ? 1 : -1;
    for (int64_t i = current + step; i >= 0 && i < count; i += step) {
        lv_obj_t *row = lv_obj_get_child(state->popup, (int32_t)i);
        if (lv_obj_is_clickable(row)) {
            set_highlight(state, row);
            return;
        }
    }
}

static void activate_field(m3_tpl_exposed_dropdown_menu_state_t *state) {
    if (state->highlight) {
        choose(state, state->highlight);
    } else if (state->cfg.open) {
        close_popup(state);
    } else {
        open_popup(state);
    }
}

static void field_key(m3_tpl_exposed_dropdown_menu_state_t *state, uint32_t key) {
    if (key == LV_KEY_ESC) {
        close_popup(state);
    } else if (key == LV_KEY_DOWN || key == LV_KEY_UP) {
        move_highlight(state, key == LV_KEY_DOWN);
    } else if (key == LV_KEY_ENTER || (key == ' ' && !state->cfg.editable)) {
        activate_field(state);
    } else if (state->cfg.editable && (key == LV_KEY_BACKSPACE || (key >= 32 && key <= 126))) {
        edit_key(state, key);
    }
}

static void field_event(lv_event_t *event) {
    m3_tpl_exposed_dropdown_menu_state_t *state = lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (!state->root) {
        return;
    }
    if (code == LV_EVENT_FOCUSED || code == LV_EVENT_DEFOCUSED) {
        state->focused = code == LV_EVENT_FOCUSED;
        if (!state->focused && state->cfg.open) {
            close_popup(state);
        } else {
            paint_field(state);
        }
    } else if (!state->cfg.disabled && state->overlay) {
        if (code == LV_EVENT_PRESSED) {
            m3_ripple_press(&state->anchor_ripple, lv_tick_get());
            wake_clock(state);
        } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
            if (state->anchor_ripple.active && !state->anchor_ripple.lifting) {
                m3_ripple_release(&state->anchor_ripple, lv_tick_get());
                wake_clock(state);
            }
        } else if (code == LV_EVENT_CLICKED) {
            activate_field(state);
        } else if (code == LV_EVENT_KEY) {
            field_key(state, lv_event_get_key(event));
        }
    }
}

static void overlay_event(lv_event_t *event) {
    m3_tpl_exposed_dropdown_menu_state_t *state = lv_event_get_user_data(event);
    if (lv_event_get_code(event) == LV_EVENT_DELETE) {
        state->popup = NULL;
        state->overlay = NULL;
        state->highlight = NULL;
        state->row_ripple = (m3_ripple_t){0};
        state->cfg.open = false;
        state->closing = false;
        if (!state->anchor_ripple.active) {
            lv_timer_pause(state->clock);
        }
        if (state->root) {
            paint_field(state);
        }
    } else if (lv_event_get_code(event) == LV_EVENT_CLICKED &&
               lv_event_get_target(event) == state->overlay) {
        close_popup(state);
    }
}

static void root_deleted(lv_event_t *event) {
    m3_tpl_exposed_dropdown_menu_state_t *state = lv_event_get_user_data(event);
    lv_obj_remove_event_cb(state->root, field_event);
    lv_obj_remove_event_cb(state->viewport, viewport_resized);
    state->root = NULL;
    if (state->overlay) {
        lv_obj_delete(state->overlay);
    }
    lv_timer_delete(state->clock);
    *state = (m3_tpl_exposed_dropdown_menu_state_t){0};
}

static void create_popup(m3_tpl_exposed_dropdown_menu_state_t *state) {
    const m3_density_t d = state->ctx->density;
    const m3_colors_t *c = &state->ctx->colors;
    lv_display_t *display = lv_obj_get_display(state->root);
    state->overlay = m3_box(lv_display_get_layer_top(display));
    lv_obj_set_style_base_dir(state->overlay, LV_BASE_DIR_LTR, 0);
    lv_obj_set_size(state->overlay, lv_pct(100), lv_pct(100));
    lv_obj_set_clickable(state->overlay, true);
    lv_obj_set_click_focusable(state->overlay, false);
    lv_obj_set_hidden(state->overlay, true);
    lv_obj_add_event_cb(state->overlay, overlay_event, LV_EVENT_ALL, state);

    lv_obj_t *popup = m3_box(state->overlay);
    state->popup = popup;
    lv_obj_set_clickable(popup, true);
    lv_obj_set_click_focusable(popup, false);
    lv_obj_set_scrollable(popup, true);
    lv_obj_set_scroll_dir(popup, LV_DIR_VER);
    lv_obj_set_scroll_chain_ver(popup, false);
    lv_obj_set_scrollbar_mode(popup, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(popup, c->outline, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(popup, LV_OPA_50, LV_PART_SCROLLBAR);
    lv_obj_set_style_width(popup, m3_dp(d, 3), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(popup, c->surface_container, 0);
    lv_obj_set_style_bg_opa(popup, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(popup, m3_dp(d, 4), 0);
    lv_obj_set_style_clip_corner(popup, true, 0);
    lv_obj_set_style_pad_ver(popup, m3_dp(d, 8), 0);
    m3_elevation_apply(popup, d, c->shadow, M3_ELEVATION_3, false);
    lv_obj_set_overflow_visible(popup, false);
    lv_obj_set_flex_flow(popup, LV_FLEX_FLOW_COLUMN);
    m3_ripple_init(&state->row_ripple, state->overlay);
}

lv_obj_t *m3_tpl_exposed_dropdown_menu_create(lv_obj_t *parent, const m3_context_t *ctx,
                                              m3_tpl_exposed_dropdown_menu_state_t *state,
                                              const m3_tpl_exposed_dropdown_menu_cfg_t *cfg) {
    *state = (m3_tpl_exposed_dropdown_menu_state_t){.ctx = ctx};
    const m3_density_t d = ctx->density;
    lv_obj_t *root = m3_box(parent);
    state->root = root;
    lv_obj_set_size(root, lv_pct(100), m3_dp(d, 56));
    lv_obj_set_style_max_width(root, m3_dp(d, 320), 0);
    lv_obj_add_event_cb(root, draw_plate, LV_EVENT_DRAW_MAIN, state);
    m3_ripple_init(&state->anchor_ripple, root);

    state->label = make_field_label(root, d, true);
    lv_obj_set_width(state->label, lv_pct(100));
    lv_label_set_long_mode(state->label, LV_LABEL_LONG_DOT);
    state->viewport = m3_box(root);
    lv_obj_set_style_pad_left(root, m3_dp(d, 16), 0);
    lv_obj_set_style_pad_right(root, m3_dp(d, 48), 0);
    lv_obj_set_size(state->viewport, lv_pct(100), m3_dp(d, 25));
    lv_obj_align(state->viewport, LV_ALIGN_BOTTOM_LEFT, 0, m3_dp(d, -4));
    lv_obj_align(state->label, LV_ALIGN_TOP_LEFT, 0, m3_dp(d, 7));
    state->value = make_field_label(state->viewport, d, false);
    lv_obj_align(state->value, LV_ALIGN_LEFT_MID, 0, 0);
    state->caret = m3_box(state->viewport);
    lv_obj_set_size(state->caret, m3_dp(d, 2), m3_dp(d, 20));
    lv_obj_set_style_bg_color(state->caret, ctx->colors.primary, 0);
    lv_obj_set_style_bg_opa(state->caret, LV_OPA_COVER, 0);
    lv_obj_align(state->caret, LV_ALIGN_LEFT_MID, 0, 0);
    state->arrow = lv_image_create(root);
    lv_obj_set_clickable(state->arrow, false);
    lv_obj_align(state->arrow, LV_ALIGN_RIGHT_MID, m3_dp(d, 36), 0);

    state->clock = lv_timer_create(follow_anchor, 16, state);
    lv_timer_pause(state->clock);
    create_popup(state);
    lv_obj_add_event_cb(root, root_deleted, LV_EVENT_DELETE, state);
    m3_tpl_exposed_dropdown_menu_sync(state, cfg);
    lv_obj_add_event_cb(state->viewport, viewport_resized, LV_EVENT_SIZE_CHANGED, state);
    lv_obj_add_event_cb(root, field_event, LV_EVENT_ALL, state);
    return root;
}

void m3_tpl_exposed_dropdown_menu_sync(m3_tpl_exposed_dropdown_menu_state_t *state,
                                       const m3_tpl_exposed_dropdown_menu_cfg_t *cfg) {
    if (!state->root) {
        return;
    }
    const m3_tpl_exposed_dropdown_menu_cfg_t next = *cfg;
    if (state->cfg.open) {
        close_popup(state);
    }
    if (state->popup) {
        detach_row_ripple(state);
        lv_obj_clean(state->popup);
    }
    state->cfg = next;
    state->cfg.open = false;
    state->cfg.has_selection = false;
    state->filtering = false;
    const char *text = next.text ? next.text : "";
    if (next.has_selection) {
        for (size_t i = 0; next.items && i < next.count; ++i) {
            if (next.items[i].id == next.selected_id) {
                text = next.items[i].label;
                state->cfg.has_selection = true;
                break;
            }
        }
    }
    lv_label_set_text(state->label, next.label ? next.label : "");
    lv_label_set_text(state->value, text);
    state->cfg.label = lv_label_get_text(state->label);
    state->cfg.text = lv_label_get_text(state->value);
    lv_obj_set_clickable(state->root, !next.disabled);
    lv_obj_set_click_focusable(state->root, !next.disabled);
    lv_obj_set_state(state->root, LV_STATE_DISABLED, next.disabled);
    if (next.open) {
        open_popup(state);
    }
    paint_field(state);
}

void m3_tpl_exposed_dropdown_menu_destroy(m3_tpl_exposed_dropdown_menu_state_t *state) {
    if (state->root) {
        lv_obj_delete(state->root);
    }
}

static void demo_free(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static lv_obj_t *demo_field(lv_obj_t *stage, const m3_context_t *ctx,
                            const m3_tpl_exposed_dropdown_menu_cfg_t *cfg) {
    m3_tpl_exposed_dropdown_menu_state_t *state = lv_malloc(sizeof(*state));
    if (!state) {
        return NULL;
    }
    lv_obj_t *root = m3_tpl_exposed_dropdown_menu_create(stage, ctx, state, cfg);
    lv_obj_add_event_cb(root, demo_free, LV_EVENT_DELETE, state);
    return root;
}

void m3_tpl_exposed_dropdown_menu_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const m3_tpl_exposed_dropdown_menu_item_t units[] = {
        {.id = 1, .label = "Celsius"},
        {.id = 2, .label = "Fahrenheit"},
        {.id = 3, .label = "Kelvin"},
    };
    static const m3_tpl_exposed_dropdown_menu_item_t locations[] = {
        {.id = 10, .label = "Amsterdam"},
        {.id = 20, .label = "Berlin", .disabled = true},
        {.id = 30, .label = "Copenhagen"},
    };
    (void)demo_field(stage, ctx,
                     &(m3_tpl_exposed_dropdown_menu_cfg_t){
                         .label = "Temperature unit",
                         .items = units,
                         .count = sizeof(units) / sizeof(units[0]),
                         .selected_id = 1,
                         .has_selection = true,
                     });
    lv_obj_t *editable = demo_field(stage, ctx,
                                    &(m3_tpl_exposed_dropdown_menu_cfg_t){
                                        .label = "City (editable)",
                                        .text = "Am",
                                        .items = locations,
                                        .count = sizeof(locations) / sizeof(locations[0]),
                                        .editable = true,
                                        .open = true,
                                    });
    if (editable) {
        (void)lv_obj_send_event(editable, LV_EVENT_FOCUSED, NULL);
    }
}

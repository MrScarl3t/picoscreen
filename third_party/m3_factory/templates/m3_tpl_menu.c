#include "m3_tpl_menu.h"

#include <math.h>

struct m3_menu_row {
    m3_tpl_menu_state_t *menu;
    m3_menu_row_t *previous, *next;
    lv_obj_t *object;
    lv_event_dsc_t *events;
    m3_ripple_t ripple;
    lv_color_t ink;
    uint32_t id;
    bool disabled;
};

static int32_t clamp(int32_t value, int32_t low, int32_t high) {
    return value < low ? low : (value > high ? high : value);
}

static bool wide_display(m3_density_t d, int32_t screen_w) {
    const int32_t inner_w = screen_w - 2 * m3_dp(d, 16);
    return inner_w >= m3_dp(d, 632);
}

static void place_popup(m3_tpl_menu_state_t *state) {
    if (!state->anchor) {
        return;
    }
    const m3_density_t d = state->ctx->density;
    lv_display_t *display = lv_obj_get_display(state->overlay);
    const int32_t screen_w = lv_display_get_horizontal_resolution(display);
    const int32_t screen_h = lv_display_get_vertical_resolution(display);
    if (screen_w <= 0 || screen_h <= 0) {
        return;
    }

    lv_area_t anchor;
    lv_obj_get_coords(state->anchor, &anchor);
    const int32_t edge = m3_dp(d, 8);
    const int32_t inset_x = screen_w > edge * 2 ? edge : 0;
    const int32_t inset_y = screen_h > edge * 2 ? edge : 0;
    const int32_t bottom = screen_h - inset_y;
    const int32_t header_bottom = m3_dp(d, 64);
    const int32_t safe_top = header_bottom < bottom ? header_bottom : inset_y;
    const int32_t gap = m3_dp(d, 4);
    const int32_t below_y = clamp(anchor.y2 + 1 + gap, safe_top, bottom);
    const int32_t above_y = clamp(anchor.y1 - gap, safe_top, bottom);
    const int32_t below = bottom - below_y;
    const int32_t above = above_y - safe_top;
    state->above = state->content_height > below && above > below;

    const int32_t space = state->above ? above : below;
    const int32_t limit = space > 0 ? space : bottom - safe_top;
    const int32_t height = state->content_height < limit ? (int32_t)state->content_height : limit;
    int32_t wanted_width =
        state->cfg.variant == M3_MENU_EXPOSED ? lv_area_get_width(&anchor) : m3_dp(d, 196);
    if (!wide_display(d, screen_w)) {
        const int32_t compact_width = m3_dp(d, 166);
        wanted_width = wanted_width > compact_width ? compact_width : wanted_width;
    }
    const int32_t width = clamp(wanted_width, 1, screen_w - inset_x * 2);
    const int32_t x = clamp(anchor.x1, inset_x, screen_w - inset_x - width);
    const int32_t y = space == 0 ? safe_top : (state->above ? above_y - height : below_y);
    lv_obj_set_size(state->popup, width, height);
    lv_obj_set_pos(state->popup, x, y);
}

static void paint_motion(m3_tpl_menu_state_t *state) {
    const float alpha = fminf(1.0f, fmaxf(0.0f, state->effects.position));
    const float extent = (float)m3_dp(state->ctx->density, 8);
    const float direction = state->above ? 1.0f : -1.0f;
    lv_obj_set_style_opa(state->popup, (lv_opa_t)(alpha * (float)LV_OPA_COVER), 0);
    lv_obj_set_style_translate_y(
        state->popup, (int32_t)lroundf(direction * extent * (1.0f - state->spatial.position)), 0);
}

static bool spring_settled(const m3_spring_t *spring) {
    return fabsf(spring->position - spring->target) < 0.001f && fabsf(spring->velocity) < 0.001f;
}

static void menu_resized(lv_event_t *event) {
    m3_tpl_menu_state_t *state = lv_event_get_user_data(event);
    if (state == NULL || state->relayouting || state->overlay == NULL || state->popup == NULL ||
        state->anchor == NULL || state->ctx == NULL || !state->cfg.open) {
        return;
    }
    state->relayouting = true;
    lv_obj_update_layout(state->anchor);
    place_popup(state);
    state->relayouting = false;
}

static void menu_tick(lv_timer_t *timer) {
    m3_tpl_menu_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float seconds = fminf((float)(now - state->last_tick) / 1000.0f, 0.05f);
    state->last_tick = now;

    const bool was_above = state->above;
    if (state->cfg.open) {
        place_popup(state);
    }
    if (was_above != state->above || !spring_settled(&state->spatial) ||
        !spring_settled(&state->effects)) {
        m3_spring_step(&state->spatial, seconds);
        m3_spring_step(&state->effects, seconds);
        paint_motion(state);
    }
    if (!state->cfg.open && spring_settled(&state->spatial) && spring_settled(&state->effects)) {
        lv_obj_set_hidden(state->overlay, true);
        lv_timer_pause(timer);
    }
    for (m3_menu_row_t *row = state->first; row; row = row->next) {
        if (row->ripple.active) {
            m3_ripple_tick(&row->ripple, now, row->ink, state->ctx->motion == M3_REDUCED);
        }
    }
}

static void focus_rows(m3_tpl_menu_state_t *state, bool keep_focus, uint32_t id) {
    lv_group_t *group = state->anchor ? lv_obj_get_group(state->anchor) : NULL;
    if (!group) {
        return;
    }
    m3_menu_row_t *choice = NULL;
    for (m3_menu_row_t *row = state->first; row; row = row->next) {
        if (!row->disabled) {
            lv_group_add_obj(group, row->object);
            if (!choice || (keep_focus && row->id == id)) {
                choice = row;
            }
        }
    }
    if (choice) {
        lv_group_focus_obj(choice->object);
    }
}

static void set_open(m3_tpl_menu_state_t *state, bool open, bool return_focus) {
    if (!state->popup || state->cfg.open == open || (open && !state->anchor)) {
        return;
    }
    state->cfg.open = open;
    const float target = open ? 1.0f : 0.0f;
    m3_spring_target(&state->spatial, target, state->ctx->motion, M3_FAST_SPATIAL);
    m3_spring_target(&state->effects, target, state->ctx->motion, M3_FAST_EFFECTS);
    const bool reduced = state->ctx->motion == M3_REDUCED;
    if (reduced) {
        state->spatial.position = target;
        state->spatial.velocity = 0.0f;
        state->effects.position = target;
        state->effects.velocity = 0.0f;
    }

    if (open) {
        lv_obj_update_layout(state->anchor);
        place_popup(state);
        paint_motion(state);
        lv_obj_set_hidden(state->overlay, false);
        lv_obj_update_layout(state->popup);
        lv_obj_scroll_to_y(state->popup, 0, LV_ANIM_OFF);
        focus_rows(state, false, 0);
    } else {
        for (m3_menu_row_t *row = state->first; row; row = row->next) {
            if (lv_obj_get_group(row->object)) {
                lv_group_remove_obj(row->object);
            }
            if (row->ripple.active && !row->ripple.lifting) {
                m3_ripple_release(&row->ripple, lv_tick_get());
            }
        }
        if (return_focus && state->anchor && lv_obj_get_group(state->anchor)) {
            lv_group_focus_obj(state->anchor);
        }
        if (reduced) {
            paint_motion(state);
            lv_obj_set_hidden(state->overlay, true);
            lv_timer_pause(state->clock);
            return;
        }
    }
    state->last_tick = lv_tick_get();
    lv_timer_resume(state->clock);
}

static void anchor_event(lv_event_t *event) {
    m3_tpl_menu_state_t *state = lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_DELETE) {
        state->anchor = NULL;
        state->anchor_event = NULL;
        set_open(state, false, false);
    } else if (code == LV_EVENT_CLICKED) {
        set_open(state, !state->cfg.open, true);
    } else if (code == LV_EVENT_KEY) {
        const uint32_t key = lv_event_get_key(event);
        if (key == LV_KEY_ESC) {
            set_open(state, false, true);
        } else if (key == LV_KEY_DOWN) {
            set_open(state, true, false);
        }
    } else if (code == LV_EVENT_SIZE_CHANGED && state->cfg.open && state->popup != NULL &&
               !state->relayouting) {
        place_popup(state);
    }
}

static void overlay_event(lv_event_t *event) {
    m3_tpl_menu_state_t *state = lv_event_get_user_data(event);
    if (lv_event_get_code(event) == LV_EVENT_DELETE) {
        state->overlay = NULL;
        state->overlay_size_event = NULL;
    } else if (lv_event_get_code(event) == LV_EVENT_CLICKED &&
               lv_event_get_target(event) == state->overlay) {
        set_open(state, false, true);
    }
}

static void popup_deleted(lv_event_t *event) {
    m3_tpl_menu_state_t *state = lv_event_get_user_data(event);
    state->popup = NULL;
    state->cfg.open = false;
    if (state->overlay) {
        lv_obj_set_hidden(state->overlay, true);
    }
    if (state->clock) {
        lv_timer_pause(state->clock);
    }
}

static void bind_anchor(m3_tpl_menu_state_t *state, lv_obj_t *anchor) {
    if (state->anchor == anchor) {
        return;
    }
    if (state->anchor_event) {
        lv_obj_remove_event_dsc(state->anchor, state->anchor_event);
    }
    state->anchor = anchor;
    state->anchor_event =
        anchor ? lv_obj_add_event_cb(anchor, anchor_event, LV_EVENT_ALL, state) : NULL;
}

static void row_key(m3_menu_row_t *row, uint32_t key) {
    if (key == LV_KEY_ESC) {
        set_open(row->menu, false, true);
        return;
    }
    if (key != LV_KEY_DOWN && key != LV_KEY_UP) {
        return;
    }
    m3_menu_row_t *next = key == LV_KEY_DOWN ? row->next : row->previous;
    while (next && next->disabled) {
        next = key == LV_KEY_DOWN ? next->next : next->previous;
    }
    if (next && lv_obj_get_group(next->object)) {
        lv_group_focus_obj(next->object);
        lv_obj_scroll_to_view(next->object, LV_ANIM_OFF);
    }
}

static void remove_row(m3_menu_row_t *row) {
    m3_tpl_menu_state_t *state = row->menu;
    lv_obj_remove_event_dsc(row->object, row->events);
    if (row->previous) {
        row->previous->next = row->next;
    } else {
        state->first = row->next;
    }
    if (row->next) {
        row->next->previous = row->previous;
    } else {
        state->last = row->previous;
    }
    if (state->focused == row) {
        state->focused = NULL;
    }
    lv_free(row);
}

static void row_event(lv_event_t *event) {
    m3_menu_row_t *row = lv_event_get_user_data(event);
    m3_tpl_menu_state_t *state = row->menu;
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_DELETE) {
        remove_row(row);
    } else if (code == LV_EVENT_FOCUSED || code == LV_EVENT_DEFOCUSED) {
        const bool focused = code == LV_EVENT_FOCUSED;
        if (focused || state->focused == row) {
            state->focused = focused ? row : NULL;
        }
        m3_focus_ring(row->object, state->ctx->density, state->ctx->colors.secondary, focused);
    } else if (!row->disabled && state->cfg.open) {
        if (code == LV_EVENT_PRESSED) {
            m3_ripple_press(&row->ripple, lv_tick_get());
        } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
            m3_ripple_release(&row->ripple, lv_tick_get());
        } else if (code == LV_EVENT_KEY) {
            row_key(row, lv_event_get_key(event));
        } else if (code == LV_EVENT_CLICKED) {
            void (*activate)(void *, uint32_t) = state->cfg.activate;
            void *user = state->cfg.user;
            const uint32_t id = row->id;
            set_open(state, false, true);
            if (activate) {
                activate(user, id);
            }
        }
    }
}

static lv_obj_t *row_label(lv_obj_t *parent, const m3_menu_row_t *row, const char *text,
                           m3_type_role_t role) {
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_clickable(label, false);
    m3_type_apply(label, row->menu->ctx->density, role, false);
    lv_obj_set_style_text_color(label, row->ink, 0);
    lv_obj_set_style_text_opa(label, row->disabled ? (lv_opa_t)M3_DISABLED_CONTENT : LV_OPA_COVER,
                              0);
    lv_label_set_text(label, text);
    return label;
}

static void row_icon(m3_menu_row_t *row, const char *glyph, m3_material_symbol_t symbol,
                     bool has_symbol) {
    const m3_density_t d = row->menu->ctx->density;
    lv_obj_t *slot = m3_box(row->object);
    lv_obj_set_size(slot, m3_dp(d, 20), m3_dp(d, 20));
    lv_obj_set_scrollable(slot, false);
    lv_obj_set_clickable(slot, false);
    if (has_symbol) {
        lv_obj_t *image = lv_image_create(slot);
        if (m3_material_symbol_apply_sized(image, symbol, d, row->ink, 20.0f)) {
            lv_obj_set_style_image_opa(image, row->disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER,
                                       0);
            lv_obj_center(image);
        } else {
            lv_obj_set_hidden(image, true);
        }
    } else if (glyph) {
        lv_obj_center(row_label(slot, row, glyph, M3_TITLE_MEDIUM));
    }
}

static bool append_row(m3_tpl_menu_state_t *state, const m3_menu_item_t *item, float row_dp) {
    m3_menu_row_t *row = lv_malloc(sizeof(*row));
    if (!row) {
        return false;
    }
    const m3_density_t d = state->ctx->density;
    const m3_colors_t *colors = &state->ctx->colors;
    const bool segmented = state->cfg.variant == M3_MENU_SEGMENTED;
    const lv_color_t fill =
        item->checked ? colors->secondary_container : colors->surface_container_highest;
    lv_obj_t *obj = m3_box(state->popup);
    *row =
        (m3_menu_row_t){.menu = state,
                        .previous = state->last,
                        .object = obj,
                        .ink = item->checked ? colors->on_secondary_container : colors->on_surface,
                        .id = item->id,
                        .disabled = item->disabled};
    if (state->last) {
        state->last->next = row;
    } else {
        state->first = row;
    }
    state->last = row;

    lv_obj_set_size(obj, lv_pct(100), m3_dp(d, row_dp));
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, !item->disabled);
    lv_obj_set_click_focusable(obj, !item->disabled);
    lv_obj_set_style_radius(obj, m3_dp(d, segmented ? 12 : 4), 0);
    lv_obj_set_style_clip_corner(obj, true, 0);
    lv_obj_set_style_pad_left(obj, m3_dp(d, 16), 0);
    lv_obj_set_style_pad_right(obj, m3_dp(d, 16), 0);
    lv_obj_set_style_pad_column(obj, m3_dp(d, 8), 0);
    if (segmented || item->checked) {
        lv_obj_set_style_bg_color(obj, fill, 0);
        lv_obj_set_style_bg_opa(obj,
                                item->disabled ? (lv_opa_t)M3_DISABLED_CONTAINER : LV_OPA_COVER, 0);
    }
    if (item->disabled) {
        lv_obj_add_state(obj, LV_STATE_DISABLED);
    } else {
        const lv_color_t base = segmented || item->checked ? fill
                                                           : (state->cfg.variant == M3_MENU_EXPOSED
                                                                  ? colors->surface_container_high
                                                                  : colors->surface_container);
        lv_obj_set_style_bg_color(obj, lv_color_mix(row->ink, base, m3_state_alpha(M3_HOVER)),
                                  LV_STATE_HOVERED);
        lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_STATE_HOVERED);
    }

    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    if (item->leading || item->leading_has_symbol) {
        row_icon(row, item->leading, item->leading_symbol, item->leading_has_symbol);
    }
    lv_obj_t *label = row_label(obj, row, item->label ? item->label : "", M3_LABEL_LARGE);
    lv_obj_set_width(label, 0);
    lv_obj_set_flex_grow(label, 1);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    if (item->trailing || item->trailing_has_symbol) {
        row_icon(row, item->trailing, item->trailing_symbol, item->trailing_has_symbol);
    }
    if (item->checked) {
        row_icon(row, NULL, M3_MATERIAL_SYMBOL_CHECK, true);
    }

    if (!item->disabled) {
        m3_ripple_init(&row->ripple, obj);
    }
    row->events = lv_obj_add_event_cb(obj, row_event, LV_EVENT_ALL, row);
    return true;
}

static void rebuild(m3_tpl_menu_state_t *state) {
    const m3_density_t d = state->ctx->density;
    const m3_colors_t *colors = &state->ctx->colors;
    const bool segmented = state->cfg.variant == M3_MENU_SEGMENTED;
    const int32_t pad_v = m3_dp(d, segmented ? 2 : 8);
    const int32_t pad_h = segmented ? m3_dp(d, 2) : 0;
    const float row_dp = segmented ? 44.0f : 48.0f;
    const int32_t row_height = m3_dp(d, row_dp);
    lv_obj_t *popup = state->popup;
    lv_obj_set_style_radius(popup, m3_dp(d, segmented ? 16 : 4), 0);
    lv_obj_set_style_pad_top(popup, pad_v, 0);
    lv_obj_set_style_pad_bottom(popup, pad_v, 0);
    lv_obj_set_style_pad_left(popup, pad_h, 0);
    lv_obj_set_style_pad_right(popup, pad_h, 0);
    lv_obj_set_style_bg_color(popup,
                              state->cfg.variant == M3_MENU_EXPOSED ? colors->surface_container_high
                                                                    : colors->surface_container,
                              0);
    state->content_height = (int64_t)pad_v * 2;
    for (size_t i = 0; state->cfg.items && i < state->cfg.count; ++i) {
        const m3_menu_item_t *item = &state->cfg.items[i];
        if (i > 0) {
            const bool new_group = item->group != state->cfg.items[i - 1].group;
            const int32_t gap = m3_dp(d, new_group ? 8 : (segmented ? 2 : 0));
            if (gap > 0) {
                lv_obj_t *space = m3_box(popup);
                lv_obj_set_size(space, lv_pct(100), gap);
                lv_obj_set_scrollable(space, false);
                lv_obj_set_clickable(space, false);
                state->content_height += gap;
            }
        }
        if (!append_row(state, item, row_dp)) {
            break;
        }
        state->content_height += row_height;
    }
}

static void root_deleted(lv_event_t *event) {
    m3_tpl_menu_state_t *state = lv_event_get_user_data(event);
    state->root = NULL;
    if (state->overlay_size_event != NULL && state->overlay != NULL) {
        lv_obj_remove_event_dsc(state->overlay, state->overlay_size_event);
    }
    state->overlay_size_event = NULL;
    bind_anchor(state, NULL);
    if (state->clock) {
        lv_timer_delete(state->clock);
        state->clock = NULL;
    }
    if (state->overlay) {
        lv_obj_delete(state->overlay);
    }
}

lv_obj_t *m3_tpl_menu_create(lv_obj_t *parent, const m3_context_t *ctx, m3_tpl_menu_state_t *state,
                             const m3_tpl_menu_cfg_t *cfg) {
    *state = (m3_tpl_menu_state_t){.ctx = ctx};
    state->root = m3_box(parent);
    lv_obj_set_hidden(state->root, true);
    lv_obj_add_event_cb(state->root, root_deleted, LV_EVENT_DELETE, state);

    const m3_density_t d = ctx->density;
    lv_display_t *display = lv_obj_get_display(parent);
    state->overlay = m3_box(lv_display_get_layer_top(display));
    lv_obj_set_size(state->overlay, lv_pct(100), lv_pct(100));
    lv_obj_set_style_base_dir(state->overlay, LV_BASE_DIR_LTR, 0);
    lv_obj_set_scrollable(state->overlay, false);
    lv_obj_set_clickable(state->overlay, true);
    lv_obj_set_click_focusable(state->overlay, false);
    lv_obj_set_overflow_visible(state->overlay, true);
    lv_obj_set_hidden(state->overlay, true);
    lv_obj_add_event_cb(state->overlay, overlay_event, LV_EVENT_ALL, state);

    state->popup = m3_box(state->overlay);
    lv_obj_set_clickable(state->popup, true);
    lv_obj_set_click_focusable(state->popup, false);
    lv_obj_set_scrollable(state->popup, true);
    lv_obj_set_scroll_dir(state->popup, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(state->popup, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(state->popup, ctx->colors.outline, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(state->popup, LV_OPA_50, LV_PART_SCROLLBAR);
    lv_obj_set_style_width(state->popup, m3_dp(d, 3), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(state->popup, LV_OPA_COVER, 0);
    lv_obj_set_style_clip_corner(state->popup, true, 0);
    lv_obj_set_style_shadow_color(state->popup, ctx->colors.shadow, 0);
    lv_obj_set_style_shadow_width(state->popup, m3_dp(d, 3), 0);
    lv_obj_set_style_shadow_offset_y(state->popup, m3_dp(d, 1), 0);
    lv_obj_set_style_shadow_spread(state->popup, 0, 0);
    lv_obj_set_style_shadow_opa(state->popup, LV_OPA_30, 0);
    lv_obj_set_flex_flow(state->popup, LV_FLEX_FLOW_COLUMN);
    lv_obj_add_event_cb(state->popup, popup_deleted, LV_EVENT_DELETE, state);

    state->clock = lv_timer_create(menu_tick, 16, state);
    lv_timer_pause(state->clock);
    m3_tpl_menu_sync(state, cfg);
    state->overlay_size_event =
        lv_obj_add_event_cb(state->overlay, menu_resized, LV_EVENT_SIZE_CHANGED, state);
    if (state->overlay_size_event == NULL) {
        m3_tpl_menu_destroy(state);
        return NULL;
    }
    return state->root;
}

void m3_tpl_menu_sync(m3_tpl_menu_state_t *state, const m3_tpl_menu_cfg_t *cfg) {
    if (!state->popup) {
        return;
    }
    const m3_tpl_menu_cfg_t next = *cfg;
    const bool was_open = state->cfg.open;
    const bool keep_focus = state->focused != NULL;
    const uint32_t id = keep_focus ? state->focused->id : 0;
    const int32_t scroll_y = was_open ? lv_obj_get_scroll_y(state->popup) : 0;
    lv_obj_clean(state->popup);
    state->cfg = next;
    state->cfg.open = was_open;
    bind_anchor(state, next.anchor ? next.anchor : lv_obj_get_parent(state->root));
    rebuild(state);
    if (next.open && was_open) {
        lv_obj_update_layout(state->anchor);
        place_popup(state);
        paint_motion(state);
        lv_obj_update_layout(state->popup);
        lv_obj_scroll_to_y(state->popup, scroll_y, LV_ANIM_OFF);
        focus_rows(state, keep_focus, id);
    } else {
        set_open(state, next.open, true);
    }
}

void m3_tpl_menu_destroy(m3_tpl_menu_state_t *state) {
    if (state->root) {
        lv_obj_delete(state->root);
    }
}

static void demo_free(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void demo_refresh_arrow(m3_tpl_menu_state_t *state) {
    if (state == NULL || state->anchor == NULL) {
        return;
    }
    lv_obj_t *arrow = lv_obj_get_user_data(state->anchor);
    if (arrow == NULL) {
        return;
    }
    const m3_material_symbol_t glyph =
        state->cfg.open ? M3_MATERIAL_SYMBOL_ARROW_DROP_UP : M3_MATERIAL_SYMBOL_ARROW_DROP_DOWN;
    (void)m3_material_symbol_apply_sized(arrow, glyph, state->ctx->density,
                                         state->ctx->colors.on_secondary_container, 24.0f);
}

static void demo_arrow_event(lv_event_t *event) {
    m3_tpl_menu_state_t *state = lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_CLICKED || code == LV_EVENT_KEY) {
        demo_refresh_arrow(state);
    }
}

static bool demo_wide(lv_obj_t *stage, m3_density_t d) {
    lv_display_t *display = lv_obj_get_display(stage);
    if (display == NULL) {
        return false;
    }
    return wide_display(d, lv_display_get_horizontal_resolution(display));
}

static void demo_menu(lv_obj_t *parent, const m3_context_t *ctx, const char *title,
                      m3_tpl_menu_cfg_t cfg) {
    m3_tpl_menu_state_t *state = lv_malloc(sizeof(*state));
    if (!state) {
        return;
    }
    const m3_density_t d = ctx->density;
    lv_obj_t *anchor = m3_box(parent);
    lv_obj_set_size(anchor, lv_pct(100), m3_dp(d, 48));
    lv_obj_set_style_max_width(anchor, m3_dp(d, 232), 0);
    lv_obj_set_style_radius(anchor, m3_dp(d, cfg.variant == M3_MENU_EXPOSED ? 4 : 24), 0);
    lv_obj_set_style_bg_color(anchor, ctx->colors.secondary_container, 0);
    lv_obj_set_style_bg_opa(anchor, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_hor(anchor, m3_dp(d, 16), 0);
    lv_obj_set_style_pad_column(anchor, m3_dp(d, 4), 0);
    lv_obj_set_scrollable(anchor, false);
    lv_obj_set_clickable(anchor, true);
    lv_obj_set_click_focusable(anchor, true);
    lv_obj_set_flex_flow(anchor, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(anchor, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *label = lv_label_create(anchor);
    lv_obj_set_clickable(label, false);
    m3_type_apply(label, d, M3_LABEL_LARGE, false);
    lv_obj_set_style_text_color(label, ctx->colors.on_secondary_container, 0);
    lv_label_set_text(label, title);

    lv_obj_t *arrow = lv_image_create(anchor);
    lv_obj_set_clickable(arrow, false);
    lv_obj_set_scrollable(arrow, false);
    lv_obj_set_user_data(anchor, arrow);
    const m3_material_symbol_t glyph =
        cfg.open ? M3_MATERIAL_SYMBOL_ARROW_DROP_UP : M3_MATERIAL_SYMBOL_ARROW_DROP_DOWN;
    (void)m3_material_symbol_apply_sized(arrow, glyph, d, ctx->colors.on_secondary_container,
                                         24.0f);

    cfg.anchor = anchor;
    lv_obj_t *root = m3_tpl_menu_create(anchor, ctx, state, &cfg);
    if (root == NULL) {
        lv_free(state);
        return;
    }
    lv_obj_add_event_cb(root, demo_free, LV_EVENT_DELETE, state);
    lv_obj_add_event_cb(anchor, demo_arrow_event, LV_EVENT_ALL, state);
    if (state->overlay) {
        lv_obj_add_event_cb(state->overlay, demo_arrow_event, LV_EVENT_ALL, state);
    }
    if (state->popup) {
        const uint32_t child_count = lv_obj_get_child_count(state->popup);
        for (uint32_t i = 0; i < child_count; ++i) {
            lv_obj_add_event_cb(lv_obj_get_child(state->popup, (int32_t)i), demo_arrow_event,
                                LV_EVENT_ALL, state);
        }
    }
}

void m3_tpl_menu_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const m3_menu_item_t actions[] = {
        {.id = 10,
         .label = "Open",
         .leading_symbol = M3_MATERIAL_SYMBOL_FOLDER,
         .leading_has_symbol = true},
        {.id = 11,
         .label = "Share",
         .leading_symbol = M3_MATERIAL_SYMBOL_UPLOAD,
         .leading_has_symbol = true},
        {.id = 12,
         .group = 1,
         .label = "Archive",
         .disabled = true,
         .leading_symbol = M3_MATERIAL_SYMBOL_ARCHIVE,
         .leading_has_symbol = true},
    };
    static const m3_menu_item_t sorting[] = {
        {.id = 20, .label = "Name", .checked = true},
        {.id = 21, .label = "Date modified"},
        {.id = 22, .label = "Size"},
    };
    static const m3_menu_item_t views[] = {
        {.id = 30,
         .label = "List",
         .leading_symbol = M3_MATERIAL_SYMBOL_LIST,
         .leading_has_symbol = true,
         .checked = true},
        {.id = 31,
         .label = "Grid",
         .leading_symbol = M3_MATERIAL_SYMBOL_GRID_VIEW,
         .leading_has_symbol = true},
        {.id = 32,
         .group = 1,
         .label = "View options",
         .trailing_symbol = M3_MATERIAL_SYMBOL_CHEVRON_RIGHT,
         .trailing_has_symbol = true},
        {.id = 33, .group = 1, .label = "Compact view", .disabled = true},
    };
    const m3_density_t d = ctx->density;
    const bool wide = demo_wide(stage, d);
    lv_obj_t *row = m3_box(stage);
    lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(row, m3_dp(d, wide ? 12 : 8), 0);
    lv_obj_t *columns[3];
    for (size_t i = 0; i < 3; ++i) {
        columns[i] = m3_box(row);
        lv_obj_set_height(columns[i], LV_SIZE_CONTENT);
        if (!wide) {
            lv_obj_set_width(columns[i], m3_dp(d, 166));
        } else {
            lv_obj_set_width(columns[i], lv_pct(31));
        }
    }
    demo_menu(columns[0], ctx, "File actions",
              (m3_tpl_menu_cfg_t){
                  .variant = M3_MENU_STANDARD, .items = actions, .count = 3, .open = true});
    demo_menu(columns[1], ctx, "Sort by name",
              (m3_tpl_menu_cfg_t){
                  .variant = M3_MENU_EXPOSED, .items = sorting, .count = 3, .open = true});
    demo_menu(columns[2], ctx, "View",
              (m3_tpl_menu_cfg_t){
                  .variant = M3_MENU_SEGMENTED, .items = views, .count = 4, .open = true});
}

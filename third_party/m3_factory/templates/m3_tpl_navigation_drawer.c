#include "m3_tpl_navigation_drawer.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct m3_navigation_drawer_row {
    m3_tpl_navigation_drawer_state_t *drawer;
    lv_obj_t *root, *layer, *icon, *glyph, *label;
    m3_ripple_t ripple;
    m3_material_symbol_t symbol;
    size_t index;
    bool hovered, focused, pressed, has_symbol;
};

static bool icon_symbol(const char *icon, m3_material_symbol_t *symbol) {
    if (!icon)
        return false;
    if (strcmp(icon, "home") == 0 || strcmp(icon, LV_SYMBOL_HOME) == 0)
        *symbol = M3_MATERIAL_SYMBOL_HOME;
    else if (strcmp(icon, "list") == 0 || strcmp(icon, LV_SYMBOL_LIST) == 0)
        *symbol = M3_MATERIAL_SYMBOL_LIST;
    else if (strcmp(icon, "archive") == 0 || strcmp(icon, LV_SYMBOL_FILE) == 0)
        *symbol = M3_MATERIAL_SYMBOL_ARCHIVE;
    else if (strcmp(icon, "settings") == 0 || strcmp(icon, LV_SYMBOL_SETTINGS) == 0)
        *symbol = M3_MATERIAL_SYMBOL_SETTINGS;
    else if (strcmp(icon, "folder") == 0 || strcmp(icon, LV_SYMBOL_DIRECTORY) == 0)
        *symbol = M3_MATERIAL_SYMBOL_FOLDER;
    else if (strcmp(icon, "mail") == 0 || strcmp(icon, LV_SYMBOL_ENVELOPE) == 0)
        *symbol = M3_MATERIAL_SYMBOL_MAIL;
    else if (strcmp(icon, "bookmark") == 0 || strcmp(icon, LV_SYMBOL_SAVE) == 0)
        *symbol = M3_MATERIAL_SYMBOL_BOOKMARK;
    else if (strcmp(icon, "menu") == 0)
        *symbol = M3_MATERIAL_SYMBOL_MENU;
    else if (strcmp(icon, "close") == 0 || strcmp(icon, LV_SYMBOL_CLOSE) == 0)
        *symbol = M3_MATERIAL_SYMBOL_CLOSE;
    else if (strcmp(icon, "add") == 0 || strcmp(icon, LV_SYMBOL_PLUS) == 0)
        *symbol = M3_MATERIAL_SYMBOL_ADD;
    else
        return false;
    return true;
}

static int32_t smaller(int32_t a, int32_t b) {
    return a < b ? a : b;
}

static float fraction(float value) {
    return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
}

static bool drawer_open(const m3_tpl_navigation_drawer_cfg_t *cfg) {
    return cfg->open || cfg->variant == M3_NAVIGATION_DRAWER_PERMANENT;
}

static bool modal(const m3_tpl_navigation_drawer_state_t *state) {
    return state->cfg.variant == M3_NAVIGATION_DRAWER_MODAL;
}

static lv_obj_t *box(lv_obj_t *parent) {
    lv_obj_t *obj = m3_box(parent);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_click_focusable(obj, false);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_overflow_visible(obj, false);
    return obj;
}

static lv_color_t row_ink(const m3_navigation_drawer_row_t *row) {
    const m3_tpl_navigation_drawer_state_t *state = row->drawer;
    const m3_colors_t *colors = &state->ctx->colors;
    if (state->cfg.items[row->index].disabled)
        return colors->on_surface;
    return row->index == state->cfg.selected ? colors->on_secondary_container
                                             : colors->on_surface_variant;
}

static lv_color_t paint_row(m3_navigation_drawer_row_t *row) {
    const m3_tpl_navigation_drawer_state_t *state = row->drawer;
    const m3_colors_t *colors = &state->ctx->colors;
    const bool disabled = state->cfg.items[row->index].disabled;
    const bool selected = row->index == state->cfg.selected;
    const bool active = state->interactive && !disabled;
    const lv_color_t ink = row_ink(row);
    const lv_opa_t text_opa = disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER;
    m3_interaction_t interaction = M3_REST;

    if (active) {
        if (row->pressed)
            interaction = M3_PRESS;
        else if (row->focused)
            interaction = M3_FOCUS;
        else if (row->hovered)
            interaction = M3_HOVER;
    }
    lv_obj_set_style_bg_color(row->root,
                              disabled ? colors->on_surface : colors->secondary_container, 0);
    lv_obj_set_style_bg_opa(
        row->root, selected ? (disabled ? M3_DISABLED_CONTAINER : LV_OPA_COVER) : LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_color(row->layer, ink, 0);
    lv_obj_set_style_bg_opa(row->layer, m3_state_alpha(interaction), 0);
    lv_obj_set_style_text_color(row->icon, ink, 0);
    lv_obj_set_style_text_color(row->label, ink, 0);
    lv_obj_set_style_text_opa(row->icon, text_opa, 0);
    lv_obj_set_style_text_opa(row->label, text_opa, 0);
    if (row->has_symbol) {
        m3_material_symbol_t symbol = row->symbol;
        if (selected && !disabled && symbol == M3_MATERIAL_SYMBOL_HOME) {
            symbol = M3_MATERIAL_SYMBOL_HOME_FILLED;
        }
        (void)m3_material_symbol_apply(row->glyph, symbol, state->ctx->density, ink);
        lv_obj_set_style_opa(row->glyph, text_opa, 0);
    }
    m3_focus_ring(row->root, state->ctx->density, colors->primary, active && row->focused);
    return ink;
}

static void row_input(m3_navigation_drawer_row_t *row) {
    const m3_tpl_navigation_drawer_state_t *state = row->drawer;
    const bool disabled = state->cfg.items[row->index].disabled;
    const bool active = state->interactive && !disabled;

    if (!active) {
        row->hovered = false;
        row->pressed = false;
        if (row->ripple.active && !row->ripple.lifting)
            m3_ripple_release(&row->ripple, lv_tick_get());
    }
    lv_obj_set_clickable(row->root, active);
    lv_obj_set_click_focusable(row->root, active);
    if (disabled)
        lv_obj_add_state(row->root, LV_STATE_DISABLED);
    else
        lv_obj_remove_state(row->root, LV_STATE_DISABLED);
    paint_row(row);
}

static void row_event(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    m3_navigation_drawer_row_t *row = lv_event_get_user_data(event);
    m3_tpl_navigation_drawer_state_t *state = row->drawer;

    switch (code) {
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        row->focused = code == LV_EVENT_FOCUSED;
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        row->pressed = false;
        if (row->ripple.active && !row->ripple.lifting)
            m3_ripple_release(&row->ripple, lv_tick_get());
        break;
    case LV_EVENT_HOVER_LEAVE:
        row->hovered = false;
        break;
    case LV_EVENT_HOVER_OVER:
    case LV_EVENT_PRESSED:
    case LV_EVENT_CLICKED:
        if (!state->interactive || state->cfg.items[row->index].disabled)
            return;
        if (code == LV_EVENT_HOVER_OVER) {
            row->hovered = true;
        } else if (code == LV_EVENT_PRESSED) {
            row->pressed = true;
            m3_ripple_press(&row->ripple, lv_tick_get());
        } else {
            const size_t previous = state->cfg.selected;
            state->cfg.selected = row->index;
            if (previous < state->row_count && previous != row->index)
                paint_row(&state->rows[previous]);
            paint_row(row);
            if (state->cfg.select)
                state->cfg.select(row->index, state->cfg.user);
            return;
        }
        break;
    default:
        return;
    }
    paint_row(row);
}

static void clear_rows(m3_tpl_navigation_drawer_state_t *state, bool delete_objects) {
    for (size_t i = 0; i < state->row_count; ++i) {
        lv_obj_t *root = state->rows[i].root;
        lv_obj_remove_event_cb(root, row_event);
        if (delete_objects)
            lv_obj_delete(root);
    }
    lv_free(state->rows);
    state->rows = NULL;
    state->row_count = 0;
}

static void make_rows(m3_tpl_navigation_drawer_state_t *state) {
    const m3_density_t d = state->ctx->density;
    const int32_t radius = m3_dp(d, m3_corner_dp(M3_CORNER_FULL, 56.0f));

    for (size_t i = 0; i < state->row_count; ++i) {
        m3_navigation_drawer_row_t *row = &state->rows[i];
        *row = (m3_navigation_drawer_row_t){.drawer = state, .index = i};
        row->root = box(state->list);
        lv_obj_set_height(row->root, m3_dp(d, 56));
        lv_obj_set_style_radius(row->root, radius, 0);
        lv_obj_set_style_clip_corner(row->root, true, 0);

        row->layer = box(row->root);
        lv_obj_set_size(row->layer, lv_pct(100), lv_pct(100));
        lv_obj_set_style_radius(row->layer, radius, 0);
        m3_ripple_init(&row->ripple, row->root);

        row->icon = lv_label_create(row->root);
        row->glyph = lv_image_create(row->root);
        row->label = lv_label_create(row->root);
        lv_obj_set_style_text_align(row->icon, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_long_mode(row->label, LV_LABEL_LONG_DOT);
        m3_type_apply(row->icon, d, M3_HEADLINE_SMALL, false);
        m3_type_apply(row->label, d, M3_LABEL_LARGE, false);
        lv_obj_set_clickable(row->glyph, false);
        lv_obj_set_click_focusable(row->glyph, false);
        lv_obj_set_scrollable(row->glyph, false);
        lv_obj_set_hidden(row->glyph, true);
        lv_obj_add_event_cb(row->root, row_event, LV_EVENT_ALL, row);
    }
}

static void place_rows(m3_tpl_navigation_drawer_state_t *state) {
    const m3_density_t d = state->ctx->density;
    const int32_t insets = smaller(m3_dp(d, 12), state->panel_width / 4);
    const int32_t width = smaller(m3_dp(d, 336), state->panel_width - insets * 2);
    const int32_t padding = smaller(m3_dp(d, 16), width / 4);
    const int32_t icon = m3_dp(d, 24);
    const int32_t gap = m3_dp(d, 12);

    for (size_t i = 0; i < state->row_count; ++i) {
        m3_navigation_drawer_row_t *row = &state->rows[i];
        const char *glyph = state->cfg.items[i].icon;
        const bool show_icon = glyph && width - padding * 2 > icon + gap;
        const int32_t start = show_icon ? padding + icon + gap : padding;
        lv_obj_set_width(row->root, width);
        lv_obj_set_width(row->icon, icon);
        lv_obj_set_size(row->glyph, icon, icon);
        lv_obj_set_hidden(row->icon, !show_icon || row->has_symbol);
        lv_obj_set_hidden(row->glyph, !show_icon || !row->has_symbol);
        const int32_t icon_offset = state->cfg.rtl ? width - padding - icon : padding;
        lv_obj_align(row->icon, LV_ALIGN_LEFT_MID, icon_offset, 0);
        lv_obj_align(row->glyph, LV_ALIGN_LEFT_MID, icon_offset, 0);
        lv_obj_set_width(row->label, width - start - padding);
        lv_obj_set_style_text_align(row->label,
                                    state->cfg.rtl ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_LEFT, 0);
        lv_obj_align(row->label, LV_ALIGN_LEFT_MID, state->cfg.rtl ? padding : start, 0);
    }
}

static void position_drawer(m3_tpl_navigation_drawer_state_t *state) {
    const int32_t width = lv_obj_get_content_width(state->root);
    const int32_t exposed =
        (int32_t)(fraction(state->spatial.position) * (float)state->panel_width + 0.5f);
    const bool is_modal = modal(state);
    const bool open = drawer_open(&state->cfg);
    const bool interactive = open && exposed > 0;
    const int32_t occupied = is_modal ? 0 : exposed;
    const lv_opa_t shade =
        (lv_opa_t)(fraction(state->effects.position) * 0.32f * (float)LV_OPA_COVER);

    lv_obj_set_x(state->panel, state->cfg.rtl ? width - exposed : exposed - state->panel_width);
    lv_obj_set_hidden(state->panel, exposed == 0);
    lv_obj_set_clickable(state->panel, interactive);
    lv_obj_set_scrollable(state->list, interactive);
    lv_obj_set_x(state->content, state->cfg.rtl ? 0 : occupied);
    lv_obj_set_width(state->content, width - occupied);
    lv_obj_set_hidden(state->content, width == occupied);

    lv_obj_set_style_bg_opa(state->scrim, shade, 0);
    lv_obj_set_hidden(state->scrim, !is_modal || (!open && shade == LV_OPA_TRANSP));
    lv_obj_set_clickable(state->scrim, is_modal && open);

    if (state->interactive != interactive) {
        state->interactive = interactive;
        for (size_t i = 0; i < state->row_count; ++i)
            row_input(&state->rows[i]);
    }
}

static void size_drawer(m3_tpl_navigation_drawer_state_t *state) {
    const m3_density_t d = state->ctx->density;
    const int32_t requested = state->cfg.width_dp > 0 ? smaller(state->cfg.width_dp, 360) : 360;
    const int32_t radius = modal(state) ? m3_dp(d, 16) : 0;
    state->panel_width = smaller(lv_obj_get_content_width(state->root), m3_dp(d, (float)requested));
    lv_obj_set_width(state->panel, state->panel_width);
    lv_obj_set_style_radius(state->panel, radius, 0);
    lv_obj_set_width(state->leading_fill, smaller(radius, state->panel_width));
    lv_obj_align(state->leading_fill, state->cfg.rtl ? LV_ALIGN_TOP_RIGHT : LV_ALIGN_TOP_LEFT, 0,
                 0);
    lv_obj_set_hidden(state->leading_fill, radius == 0);
    place_rows(state);
    position_drawer(state);
}

static void change_open(m3_tpl_navigation_drawer_state_t *state, bool open) {
    if (state->cfg.open == open || state->cfg.variant == M3_NAVIGATION_DRAWER_PERMANENT)
        return;
    m3_tpl_navigation_drawer_cfg_t cfg = state->cfg;
    cfg.open = open;
    m3_tpl_navigation_drawer_sync(state, &cfg);
    if (cfg.open_changed)
        cfg.open_changed(open, cfg.user);
}

static void scrim_clicked(lv_event_t *event) {
    m3_tpl_navigation_drawer_state_t *state = lv_event_get_user_data(event);
    if (modal(state))
        change_open(state, false);
}

static void start_gesture(m3_tpl_navigation_drawer_state_t *state, lv_point_t point) {
    lv_area_t bounds;
    lv_obj_get_coords(state->root, &bounds);
    if (point.x < bounds.x1 || point.x > bounds.x2 || point.y < bounds.y1 || point.y > bounds.y2)
        return;

    const int32_t edge = state->cfg.rtl ? bounds.x2 - point.x : point.x - bounds.x1;
    const int32_t visible =
        (int32_t)(fraction(state->spatial.position) * (float)state->panel_width);
    state->gesture_opening = !drawer_open(&state->cfg);
    state->tracking =
        state->gesture_opening ? edge < m3_dp(state->ctx->density, 24) : edge < visible;
    state->gesture_start = point;
}

static void poll_gesture(m3_tpl_navigation_drawer_state_t *state) {
    if (!state->cfg.edge_gesture || state->cfg.variant == M3_NAVIGATION_DRAWER_PERMANENT ||
        !lv_obj_is_visible(state->root)) {
        state->tracking = false;
        state->pointer = NULL;
        return;
    }

    /* Follow the pointer without adding a hit target over the page edge. */
    lv_indev_t *indev = NULL;
    lv_display_t *display = lv_obj_get_display(state->root);
    while ((indev = lv_indev_get_next(indev)) != NULL) {
        if (state->pointer && indev != state->pointer)
            continue;
        if (lv_indev_get_type(indev) == LV_INDEV_TYPE_POINTER &&
            lv_indev_get_display(indev) == display &&
            lv_indev_get_state(indev) == LV_INDEV_STATE_PRESSED)
            break;
    }
    if (!indev) {
        state->tracking = false;
        state->pointer = NULL;
        return;
    }

    lv_point_t point;
    lv_indev_get_point(indev, &point);
    if (!state->pointer) {
        state->pointer = indev;
        start_gesture(state, point);
        return;
    }
    if (!state->tracking)
        return;

    const int32_t dx =
        state->cfg.rtl ? state->gesture_start.x - point.x : point.x - state->gesture_start.x;
    const int32_t dy = abs(point.y - state->gesture_start.y);
    const int32_t travel = state->gesture_opening ? dx : -dx;
    if (dy > abs(dx) && dy >= m3_dp(state->ctx->density, 24)) {
        state->tracking = false;
    } else if (travel >= m3_dp(state->ctx->density, 48) && travel > dy) {
        state->tracking = false;
        lv_indev_wait_release(indev);
        change_open(state, state->gesture_opening);
    }
}

static void tick(lv_timer_t *clock) {
    m3_tpl_navigation_drawer_state_t *state = lv_timer_get_user_data(clock);
    const uint32_t now = lv_tick_get();
    const uint32_t elapsed = now - state->last_tick;
    state->last_tick = now;
    const float seconds = (float)(elapsed > 48u ? 48u : elapsed) / 1000.0f;
    const float spatial = state->spatial.position;
    const float effects = state->effects.position;
    if (spatial != state->spatial.target || state->spatial.velocity != 0.0f)
        m3_spring_step(&state->spatial, seconds);
    if (effects != state->effects.target || state->effects.velocity != 0.0f)
        m3_spring_step(&state->effects, seconds);
    if (spatial != state->spatial.position || effects != state->effects.position)
        position_drawer(state);

    for (size_t i = 0; i < state->row_count; ++i) {
        m3_navigation_drawer_row_t *row = &state->rows[i];
        if (row->ripple.active || row->ripple.lifting)
            m3_ripple_tick(&row->ripple, now, row_ink(row), state->ctx->motion == M3_REDUCED);
    }
    poll_gesture(state);
}

static void root_event(lv_event_t *event) {
    m3_tpl_navigation_drawer_state_t *state = lv_event_get_user_data(event);
    if (lv_event_get_code(event) == LV_EVENT_SIZE_CHANGED) {
        size_drawer(state);
    } else {
        if (state->clock)
            lv_timer_delete(state->clock);
        clear_rows(state, false);
        *state = (m3_tpl_navigation_drawer_state_t){0};
    }
}

lv_obj_t *m3_tpl_navigation_drawer_create(lv_obj_t *parent, const m3_context_t *ctx,
                                          m3_tpl_navigation_drawer_state_t *state,
                                          const m3_tpl_navigation_drawer_cfg_t *cfg) {
    if (!parent || !ctx || !state || !cfg || (cfg->item_count && !cfg->items))
        return NULL;

    *state = (m3_tpl_navigation_drawer_state_t){.ctx = ctx, .last_tick = lv_tick_get()};
    state->root = box(parent);
    lv_obj_set_align(state->root, LV_ALIGN_TOP_LEFT);
    lv_obj_set_style_base_dir(state->root, LV_BASE_DIR_LTR, 0);
    lv_obj_set_size(state->root, lv_pct(100), lv_pct(100));
    lv_obj_set_ext_draw_size(state->root, m3_dp(ctx->density, 8));
    lv_obj_refresh_ext_draw_size(state->root);

    state->content = box(state->root);
    lv_obj_set_height(state->content, lv_pct(100));
    state->scrim = box(state->root);
    lv_obj_set_size(state->scrim, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(state->scrim, ctx->colors.scrim, 0);
    lv_obj_add_event_cb(state->scrim, scrim_clicked, LV_EVENT_CLICKED, state);

    state->panel = box(state->root);
    lv_obj_set_height(state->panel, lv_pct(100));
    lv_obj_set_style_bg_opa(state->panel, LV_OPA_COVER, 0);
    state->leading_fill = box(state->panel);
    lv_obj_set_height(state->leading_fill, lv_pct(100));
    lv_obj_set_style_bg_opa(state->leading_fill, LV_OPA_COVER, 0);

    state->list = box(state->panel);
    lv_obj_set_size(state->list, lv_pct(100), lv_pct(100));
    lv_obj_set_scroll_dir(state->list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(state->list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(state->list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(state->list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_top(state->list, m3_dp(ctx->density, 12), 0);
    lv_obj_set_style_pad_bottom(state->list, m3_dp(ctx->density, 12), 0);
    lv_obj_set_style_pad_row(state->list, m3_dp(ctx->density, 4), 0);
    lv_obj_add_event_cb(state->root, root_event, LV_EVENT_SIZE_CHANGED, state);
    lv_obj_add_event_cb(state->root, root_event, LV_EVENT_DELETE, state);

    state->spatial.position = drawer_open(cfg) ? 1.0f : 0.0f;
    state->effects.position = cfg->variant == M3_NAVIGATION_DRAWER_MODAL && cfg->open ? 1.0f : 0.0f;
    state->clock = lv_timer_create(tick, 16, state);
    m3_tpl_navigation_drawer_sync(state, cfg);
    if (!state->clock || state->row_count != cfg->item_count) {
        m3_tpl_navigation_drawer_destroy(state);
        return NULL;
    }
    return state->root;
}

void m3_tpl_navigation_drawer_sync(m3_tpl_navigation_drawer_state_t *state,
                                   const m3_tpl_navigation_drawer_cfg_t *cfg) {
    if (!state || !state->root || !cfg || (cfg->item_count && !cfg->items))
        return;

    const m3_tpl_navigation_drawer_cfg_t next = *cfg;
    const bool rebuild = state->row_count != next.item_count;
    m3_navigation_drawer_row_t *rows = NULL;
    if (rebuild && next.item_count) {
        if (next.item_count > SIZE_MAX / sizeof(*rows))
            return;
        rows = lv_malloc(next.item_count * sizeof(*rows));
        if (!rows)
            return;
    }
    if (state->cfg.rtl != next.rtl || state->cfg.variant != next.variant ||
        drawer_open(&state->cfg) != drawer_open(&next))
        state->tracking = false;
    if (rebuild)
        clear_rows(state, true);
    state->cfg = next;
    if (rebuild) {
        state->rows = rows;
        state->row_count = next.item_count;
        make_rows(state);
    }

    const float visible = drawer_open(&next) ? 1.0f : 0.0f;
    const float shade = modal(state) && next.open ? 1.0f : 0.0f;
    const m3_motion_t motion = state->ctx->motion;
    if (state->spatial.target != visible)
        m3_spring_target(&state->spatial, visible, motion, M3_DEFAULT_SPATIAL);
    if (state->effects.target != shade)
        m3_spring_target(&state->effects, shade, motion, M3_FAST_EFFECTS);
    if (motion == M3_REDUCED) {
        state->spatial.position = visible;
        state->spatial.velocity = 0.0f;
        state->effects.position = shade;
        state->effects.velocity = 0.0f;
    }

    const m3_colors_t *colors = &state->ctx->colors;
    const lv_color_t surface = modal(state) ? colors->surface_container_low : colors->surface;
    lv_obj_set_style_bg_color(state->panel, surface, 0);
    lv_obj_set_style_bg_color(state->leading_fill, surface, 0);
    m3_elevation_apply(state->panel, state->ctx->density, colors->shadow, M3_ELEVATION_6,
                       !modal(state));
    for (size_t i = 0; i < state->row_count; ++i) {
        const m3_navigation_drawer_item_t *item = &next.items[i];
        m3_navigation_drawer_row_t *row = &state->rows[i];
        row->has_symbol = icon_symbol(item->icon, &row->symbol);
        lv_label_set_text(row->label, item->label ? item->label : "");
        lv_label_set_text(row->icon, item->icon && !row->has_symbol ? item->icon : "");
        row_input(row);
    }
    lv_obj_update_layout(state->root);
    size_drawer(state);
}

void m3_tpl_navigation_drawer_destroy(m3_tpl_navigation_drawer_state_t *state) {
    if (state && state->root)
        lv_obj_delete(state->root);
}

static void demo_delete(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void demo_toggle(lv_event_t *event) {
    m3_tpl_navigation_drawer_state_t *state = lv_event_get_user_data(event);
    change_open(state, !drawer_open(&state->cfg));
}

static void demo_case(lv_obj_t *parent, const m3_context_t *ctx, const char *title,
                      m3_navigation_drawer_variant_t variant, bool rtl, bool caption) {
    static const m3_navigation_drawer_item_t items[] = {
        {.label = "Home", .icon = "home"},
        {.label = "Projects", .icon = "list"},
        {.label = "Archive", .icon = "archive", .disabled = true},
        {.label = "Settings", .icon = "settings"},
    };
    const m3_density_t d = ctx->density;
    m3_tpl_navigation_drawer_state_t *state = lv_malloc(sizeof(*state));
    if (!state)
        return;

    lv_obj_t *host = box(parent);
    lv_obj_set_size(host, lv_pct(100), m3_dp(d, 260));
    lv_obj_set_style_max_width(host, m3_dp(d, 560), 0);
    lv_obj_set_style_bg_color(host, ctx->colors.surface_container, 0);
    lv_obj_set_style_bg_opa(host, LV_OPA_COVER, 0);
    lv_obj_set_ext_draw_size(host, m3_dp(d, 8));
    lv_obj_refresh_ext_draw_size(host);
    const m3_tpl_navigation_drawer_cfg_t cfg = {
        .variant = variant,
        .items = items,
        .item_count = sizeof(items) / sizeof(items[0]),
        .selected = rtl ? 3u : 1u,
        .width_dp = 360,
        .open = true,
        .rtl = rtl,
        .edge_gesture = true,
    };
    lv_obj_t *root = m3_tpl_navigation_drawer_create(host, ctx, state, &cfg);
    if (!root) {
        lv_obj_delete(host);
        lv_free(state);
        return;
    }
    lv_obj_add_event_cb(root, demo_delete, LV_EVENT_DELETE, state);

    if (!caption)
        return;
    lv_obj_t *label = lv_label_create(state->content);
    lv_label_set_text(label, title);
    lv_obj_set_style_text_color(label, ctx->colors.on_surface, 0);
    m3_type_apply(label, d, M3_TITLE_MEDIUM, false);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_size(label, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_left(label, m3_dp(d, 12), 0);
    lv_obj_set_style_pad_right(label, m3_dp(d, 12), 0);
    lv_obj_set_style_text_align(label, rtl ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, 0, m3_dp(d, 16));

    if (variant != M3_NAVIGATION_DRAWER_PERMANENT) {
        lv_obj_t *toggle = box(state->content);
        lv_obj_set_size(toggle, m3_dp(d, 96), m3_dp(d, 40));
        lv_obj_set_style_radius(toggle, m3_dp(d, 20), 0);
        lv_obj_set_style_bg_color(toggle, ctx->colors.secondary_container, 0);
        lv_obj_set_style_bg_opa(toggle, LV_OPA_COVER, 0);
        lv_obj_align(toggle, LV_ALIGN_TOP_RIGHT, -m3_dp(d, 12), m3_dp(d, 48));
        lv_obj_set_clickable(toggle, true);
        lv_obj_set_click_focusable(toggle, true);
        lv_obj_add_event_cb(toggle, demo_toggle, LV_EVENT_CLICKED, state);
        lv_obj_t *text = lv_label_create(toggle);
        lv_label_set_text(text, "Drawer");
        lv_obj_set_style_text_color(text, ctx->colors.on_secondary_container, 0);
        m3_type_apply(text, d, M3_LABEL_LARGE, false);
        lv_obj_center(text);
    }
}

void m3_tpl_navigation_drawer_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    const m3_density_t d = ctx->density;
    const int32_t shadow_extent = m3_dp(d, 8);
    lv_obj_t *row = box(stage);
    lv_obj_set_size(row, lv_pct(100), m3_dp(d, 260));
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(row, m3_dp(d, 12), 0);
    lv_obj_set_ext_draw_size(row, shadow_extent);
    lv_obj_refresh_ext_draw_size(row);
    lv_obj_t *modal_column = box(row);
    lv_obj_set_size(modal_column, 0, m3_dp(d, 260));
    lv_obj_set_flex_grow(modal_column, 3);
    lv_obj_t *dismissible_column = box(row);
    lv_obj_set_size(dismissible_column, 0, m3_dp(d, 260));
    lv_obj_set_flex_grow(dismissible_column, 2);
    lv_obj_set_ext_draw_size(modal_column, shadow_extent);
    lv_obj_refresh_ext_draw_size(modal_column);
    lv_obj_set_ext_draw_size(dismissible_column, shadow_extent);
    lv_obj_refresh_ext_draw_size(dismissible_column);
    demo_case(modal_column, ctx, "Modal", M3_NAVIGATION_DRAWER_MODAL, false, false);
    demo_case(dismissible_column, ctx, "Dismissible", M3_NAVIGATION_DRAWER_DISMISSIBLE, false,
              false);
    lv_obj_t *spacer = box(stage);
    lv_obj_set_size(spacer, lv_pct(100), m3_dp(d, 64));
    demo_case(stage, ctx, "Permanent RTL", M3_NAVIGATION_DRAWER_PERMANENT, true, true);
}

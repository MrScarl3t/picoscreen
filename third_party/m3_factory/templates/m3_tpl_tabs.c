#include "m3_tpl_tabs.h"

#include <string.h>

struct m3_tabs_entry {
    m3_tpl_tabs_state_t *owner;
    lv_obj_t *face, *content, *label, *icon_slot, *icon, *ring;
    m3_ripple_t ripple;
    m3_material_symbol_t symbol;
    lv_color_t ink;
    size_t index;
    int32_t x, width, indicator_width, text_width;
    bool has_label, has_icon, has_symbol, disabled, hovered, focused;
};

static bool icon_symbol(const void *icon, m3_material_symbol_t *symbol) {
    if (!icon)
        return false;
    lv_image_src_t type = lv_image_src_get_type(icon);
    if (type != LV_IMAGE_SRC_SYMBOL && type != LV_IMAGE_SRC_FILE)
        return false;
    const char *text = icon;
    if (strcmp(text, "home") == 0 || strcmp(text, LV_SYMBOL_HOME) == 0)
        *symbol = M3_MATERIAL_SYMBOL_HOME;
    else if (strcmp(text, "list") == 0 || strcmp(text, LV_SYMBOL_LIST) == 0)
        *symbol = M3_MATERIAL_SYMBOL_LIST;
    else if (strcmp(text, "check") == 0 || strcmp(text, LV_SYMBOL_OK) == 0)
        *symbol = M3_MATERIAL_SYMBOL_CHECK;
    else if (strcmp(text, "image") == 0 || strcmp(text, LV_SYMBOL_IMAGE) == 0)
        *symbol = M3_MATERIAL_SYMBOL_IMAGE;
    else if (strcmp(text, "download") == 0 || strcmp(text, LV_SYMBOL_DOWNLOAD) == 0)
        *symbol = M3_MATERIAL_SYMBOL_DOWNLOAD;
    else if (strcmp(text, "folder") == 0 || strcmp(text, LV_SYMBOL_DIRECTORY) == 0)
        *symbol = M3_MATERIAL_SYMBOL_FOLDER;
    else if (strcmp(text, "archive") == 0)
        *symbol = M3_MATERIAL_SYMBOL_ARCHIVE;
    else if (strcmp(text, "settings") == 0 || strcmp(text, LV_SYMBOL_SETTINGS) == 0)
        *symbol = M3_MATERIAL_SYMBOL_SETTINGS;
    else if (strcmp(text, "mail") == 0 || strcmp(text, LV_SYMBOL_ENVELOPE) == 0)
        *symbol = M3_MATERIAL_SYMBOL_MAIL;
    else if (strcmp(text, "bookmark") == 0 || strcmp(text, LV_SYMBOL_SAVE) == 0)
        *symbol = M3_MATERIAL_SYMBOL_BOOKMARK;
    else if (strcmp(text, "search") == 0)
        *symbol = M3_MATERIAL_SYMBOL_SEARCH;
    else if (strcmp(text, "close") == 0 || strcmp(text, LV_SYMBOL_CLOSE) == 0)
        *symbol = M3_MATERIAL_SYMBOL_CLOSE;
    else if (strcmp(text, "add") == 0 || strcmp(text, LV_SYMBOL_PLUS) == 0)
        *symbol = M3_MATERIAL_SYMBOL_ADD;
    else
        return false;
    return true;
}

static int32_t min_px(int32_t a, int32_t b) {
    return a < b ? a : b;
}

static int32_t max_px(int32_t a, int32_t b) {
    return a > b ? a : b;
}

static void wake_clock(m3_tpl_tabs_state_t *state) {
    if (state->clock && !state->ticking) {
        state->ticking = true;
        state->last_tick = lv_tick_get();
        lv_timer_reset(state->clock);
        lv_timer_resume(state->clock);
    }
}

static void style_entry(m3_tabs_entry_t *entry) {
    const m3_tpl_tabs_state_t *state = entry->owner;
    const m3_colors_t *colors = &state->ctx->colors;
    bool selected = entry->index == state->cfg.selected;
    bool focused = entry->focused && !entry->disabled;
    m3_interaction_t interaction = focused ? M3_FOCUS : (entry->hovered ? M3_HOVER : M3_REST);
    lv_opa_t ink_opacity = entry->disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER;

    entry->ink = colors->on_surface_variant;
    if (entry->disabled || (selected && state->cfg.variant == M3_TABS_SECONDARY)) {
        entry->ink = colors->on_surface;
    } else if (selected) {
        entry->ink = colors->primary;
    }
    lv_obj_set_style_bg_color(entry->face, entry->ink, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(
        entry->face, entry->disabled ? LV_OPA_TRANSP : m3_state_alpha(interaction), LV_PART_MAIN);
    lv_obj_set_style_text_color(entry->label, entry->ink, LV_PART_MAIN);
    lv_obj_set_style_text_opa(entry->label, ink_opacity, LV_PART_MAIN);
    lv_obj_set_style_text_color(entry->icon, entry->ink, LV_PART_MAIN);
    lv_obj_set_style_image_recolor(entry->icon, entry->ink, LV_PART_MAIN);
    lv_obj_set_style_image_recolor_opa(entry->icon, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_opa(entry->icon, ink_opacity, LV_PART_MAIN);
    if (entry->has_symbol) {
        m3_material_symbol_t symbol = entry->symbol;
        if (selected && !entry->disabled && symbol == M3_MATERIAL_SYMBOL_HOME) {
            symbol = M3_MATERIAL_SYMBOL_HOME_FILLED;
        } else if (selected && !entry->disabled && symbol == M3_MATERIAL_SYMBOL_STAR) {
            symbol = M3_MATERIAL_SYMBOL_STAR_FILLED;
        }
        (void)m3_material_symbol_apply_in_slot(entry->icon, symbol, state->ctx->density, entry->ink,
                                               24.0f, 20.0f);
    }
    m3_focus_ring(entry->ring, state->ctx->density, colors->primary, focused);
}

static bool indicator_moving(const m3_tpl_tabs_state_t *state) {
    return state->indicator_ready &&
           (state->start.position != state->start.target || state->start.velocity != 0.0f ||
            state->end.position != state->end.target || state->end.velocity != 0.0f);
}

static void place_indicator(m3_tpl_tabs_state_t *state) {
    int32_t thickness = m3_dp(state->ctx->density, 3);
    int32_t left = (int32_t)(state->start.position + 0.5f);
    int32_t right = (int32_t)(state->end.position + 0.5f);
    int32_t width = max_px(0, right - left);
    bool primary = state->cfg.variant == M3_TABS_PRIMARY;

    lv_obj_set_pos(state->indicator, left, state->height - thickness);
    lv_obj_set_size(state->indicator, width, thickness);
    lv_obj_set_size(state->mark, width, primary ? thickness + thickness : thickness);
    lv_obj_set_style_radius(state->mark, primary ? thickness : 0, LV_PART_MAIN);
    lv_obj_set_hidden(state->indicator, width == 0);
}

static void target_indicator(m3_tpl_tabs_state_t *state, bool animate) {
    if (state->cfg.selected >= state->cfg.count) {
        lv_obj_set_hidden(state->indicator, true);
        state->indicator_ready = false;
        return;
    }

    const m3_tabs_entry_t *entry = &state->entries[state->cfg.selected];
    int32_t left = entry->x + (entry->width - entry->indicator_width) / 2;
    float start = (float)left;
    float end = (float)(left + entry->indicator_width);
    m3_motion_t motion = state->ctx->motion;

    if (!animate || !state->indicator_ready || motion == M3_REDUCED) {
        state->start = (m3_spring_t){.position = start, .target = start};
        state->end = (m3_spring_t){.position = end, .target = end};
    } else {
        if (state->start.target != start) {
            m3_spring_target(&state->start, start, motion, M3_DEFAULT_SPATIAL);
        }
        if (state->end.target != end) {
            m3_spring_target(&state->end, end, motion, M3_DEFAULT_SPATIAL);
        }
    }
    state->indicator_ready = true;
    place_indicator(state);
    if (indicator_moving(state)) {
        wake_clock(state);
    }
}

static void reveal_selection(m3_tpl_tabs_state_t *state, bool animate) {
    if (!state->cfg.scrollable) {
        lv_obj_scroll_to_x(state->root, 0, LV_ANIM_OFF);
        return;
    }
    if (state->cfg.selected >= state->cfg.count || state->viewport <= 0) {
        return;
    }

    const m3_tabs_entry_t *entry = &state->entries[state->cfg.selected];
    int32_t current = lv_obj_get_scroll_x(state->root);
    int32_t target = current;
    int32_t margin = m3_dp(state->ctx->density, 12);
    if (entry->x < current || entry->width > state->viewport) {
        target = entry->x;
    } else if (entry->x + entry->width + margin > current + state->viewport) {
        target = entry->x + entry->width + margin - state->viewport;
    }
    if (target < 0) {
        target = 0;
    }
    if (target != current) {
        lv_anim_enable_t mode =
            animate && state->ctx->motion != M3_REDUCED ? LV_ANIM_ON : LV_ANIM_OFF;
        lv_obj_scroll_to_x(state->root, target, mode);
    }
}

static void entry_event(lv_event_t *event) {
    m3_tabs_entry_t *entry = lv_event_get_user_data(event);
    m3_tpl_tabs_state_t *state = entry->owner;
    lv_event_code_t code = lv_event_get_code(event);

    switch (code) {
    case LV_EVENT_HOVER_OVER:
    case LV_EVENT_HOVER_LEAVE:
        entry->hovered = code == LV_EVENT_HOVER_OVER;
        break;
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        entry->focused = code == LV_EVENT_FOCUSED;
        break;
    case LV_EVENT_PRESSED:
        if (!entry->disabled) {
            m3_ripple_press(&entry->ripple, lv_tick_get());
            wake_clock(state);
        }
        return;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (entry->ripple.active) {
            m3_ripple_release(&entry->ripple, lv_tick_get());
            wake_clock(state);
        }
        return;
    case LV_EVENT_CLICKED:
        if (entry->disabled || entry->index == state->cfg.selected) {
            return;
        }
        if (state->cfg.selected < state->cfg.count) {
            m3_tabs_entry_t *previous = &state->entries[state->cfg.selected];
            state->cfg.selected = entry->index;
            style_entry(previous);
        } else {
            state->cfg.selected = entry->index;
        }
        style_entry(entry);
        target_indicator(state, true);
        reveal_selection(state, true);
        if (state->cfg.select) {
            state->cfg.select(entry->index, state->cfg.user);
        }
        return;
    default:
        return;
    }
    style_entry(entry);
}

static void configure_entry(m3_tabs_entry_t *entry, const m3_tabs_item_t *item) {
    const m3_tpl_tabs_state_t *state = entry->owner;
    const m3_density_t density = state->ctx->density;
    entry->has_label = item->label && item->label[0] != '\0';
    entry->has_icon = item->icon != NULL;
    entry->has_symbol = entry->has_icon && icon_symbol(item->icon, &entry->symbol);
    entry->disabled = item->disabled;
    lv_label_set_text(entry->label, entry->has_label ? item->label : "");
    lv_obj_set_hidden(entry->label, !entry->has_label);
    lv_obj_set_hidden(entry->icon_slot, !entry->has_icon);
    lv_obj_set_hidden(entry->icon, !entry->has_icon);
    if (entry->has_icon) {
        lv_obj_set_size(entry->icon_slot, m3_dp(density, 24), m3_dp(density, 24));
        if (entry->has_symbol) {
            (void)m3_material_symbol_apply_in_slot(entry->icon, entry->symbol, density, entry->ink,
                                                   24.0f, 20.0f);
        } else {
            lv_obj_set_size(entry->icon, m3_dp(density, 24), m3_dp(density, 24));
            lv_image_set_inner_align(entry->icon, LV_IMAGE_ALIGN_CONTAIN);
            lv_image_set_src(entry->icon, item->icon);
            lv_obj_center(entry->icon);
        }
    }
    lv_obj_set_clickable(entry->face, !entry->disabled);
    lv_obj_set_click_focusable(entry->face, !entry->disabled);
    if (entry->disabled) {
        lv_obj_add_state(entry->face, LV_STATE_DISABLED);
        if (entry->ripple.active && !entry->ripple.lifting) {
            m3_ripple_release(&entry->ripple, lv_tick_get());
            wake_clock(entry->owner);
        }
    } else {
        lv_obj_remove_state(entry->face, LV_STATE_DISABLED);
    }

    lv_point_t text_size;
    const lv_font_t *font = lv_obj_get_style_text_font(entry->label, LV_PART_MAIN);
    int32_t spacing = lv_obj_get_style_text_letter_space(entry->label, LV_PART_MAIN);
    lv_text_get_size(&text_size, lv_label_get_text(entry->label), font, spacing, 0, LV_COORD_MAX,
                     LV_TEXT_FLAG_NONE);
    entry->text_width = text_size.x;
    style_entry(entry);
}

static lv_obj_t *passive_box(lv_obj_t *parent) {
    lv_obj_t *box = m3_box(parent);
    lv_obj_set_clickable(box, false);
    lv_obj_set_scrollable(box, false);
    lv_obj_set_overflow_visible(box, false);
    return box;
}

static void create_entry(m3_tpl_tabs_state_t *state, size_t index) {
    m3_tabs_entry_t *entry = &state->entries[index];
    m3_density_t density = state->ctx->density;
    entry->owner = state;
    entry->index = index;
    entry->face = passive_box(state->rail);
    m3_ripple_init(&entry->ripple, entry->face);
    entry->content = passive_box(entry->face);
    lv_obj_set_height(entry->content, LV_SIZE_CONTENT);
    lv_obj_set_align(entry->content, LV_ALIGN_CENTER);
    lv_obj_set_flex_align(entry->content, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    entry->icon_slot = passive_box(entry->content);
    lv_obj_set_size(entry->icon_slot, m3_dp(density, 24), m3_dp(density, 24));
    lv_obj_set_hidden(entry->icon_slot, true);
    entry->icon = lv_image_create(entry->icon_slot);
    lv_obj_set_clickable(entry->icon, false);
    lv_obj_set_click_focusable(entry->icon, false);
    lv_obj_set_scrollable(entry->icon, false);
    lv_obj_set_size(entry->icon, m3_dp(density, 24), m3_dp(density, 24));
    lv_image_set_inner_align(entry->icon, LV_IMAGE_ALIGN_CONTAIN);
    lv_obj_center(entry->icon);
    entry->label = lv_label_create(entry->content);
    lv_obj_set_clickable(entry->label, false);
    m3_type_apply(entry->label, density, M3_TITLE_SMALL, false);
    lv_obj_set_style_text_align(entry->label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_long_mode(entry->label, LV_LABEL_LONG_DOT);

    entry->ring = passive_box(entry->face);
    lv_obj_set_style_bg_opa(entry->ring, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_radius(entry->ring, m3_dp(density, 4), LV_PART_MAIN);
    lv_obj_add_event_cb(entry->face, entry_event, LV_EVENT_ALL, entry);
    configure_entry(entry, &state->cfg.items[index]);
    lv_group_t *group = lv_group_get_default();
    if (group) {
        lv_group_add_obj(group, entry->face);
    }
}

static void release_entries(m3_tpl_tabs_state_t *state, bool delete_objects) {
    for (size_t i = 0; i < state->cfg.count; ++i) {
        lv_obj_remove_event_cb(state->entries[i].face, entry_event);
    }
    if (delete_objects) {
        for (size_t i = 0; i < state->cfg.count; ++i) {
            lv_obj_delete(state->entries[i].face);
        }
    }
    lv_free(state->entries);
}

static bool layout_entry(m3_tabs_entry_t *entry, int32_t x, int32_t width, int32_t height) {
    const m3_tpl_tabs_state_t *state = entry->owner;
    m3_density_t density = state->ctx->density;
    bool primary = state->cfg.variant == M3_TABS_PRIMARY;
    int32_t icon = entry->has_icon ? m3_dp(density, 24) : 0;
    int32_t padding = m3_dp(density, 12);
    int32_t inset = m3_dp(density, 3);
    int32_t gap = m3_dp(density, primary ? 4 : 8);
    int32_t horizontal_gap = !primary && entry->has_icon && entry->has_label ? gap : 0;
    int32_t available = max_px(min_px(width, icon), width - padding - padding);
    int32_t label_limit = primary ? available : max_px(0, available - icon - horizontal_gap);
    int32_t label_width = min_px(entry->text_width, label_limit);
    int32_t content_width =
        primary ? max_px(icon, label_width) : icon + horizontal_gap + label_width;
    int32_t indicator_width =
        primary ? min_px(width, max_px(content_width, m3_dp(density, 24))) : width;
    bool changed =
        entry->x != x || entry->width != width || entry->indicator_width != indicator_width;

    entry->x = x;
    entry->width = width;
    entry->indicator_width = indicator_width;
    lv_obj_set_pos(entry->face, x, 0);
    lv_obj_set_size(entry->face, width, height);
    lv_obj_set_flex_flow(entry->content, primary ? LV_FLEX_FLOW_COLUMN : LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_row(entry->content, gap, LV_PART_MAIN);
    lv_obj_set_style_pad_column(entry->content, gap, LV_PART_MAIN);
    lv_obj_set_width(entry->content, min_px(width, content_width));
    lv_obj_set_width(entry->label, label_width);
    lv_obj_set_pos(entry->ring, inset, inset);
    lv_obj_set_size(entry->ring, max_px(0, width - inset - inset), height - inset - inset);
    return changed;
}

static bool layout_tabs(m3_tpl_tabs_state_t *state) {
    const m3_tabs_entry_t *entries = state->entries;
    m3_density_t density = state->ctx->density;
    bool primary = state->cfg.variant == M3_TABS_PRIMARY;
    bool scrollable = state->cfg.scrollable;
    bool tall = false;
    for (size_t i = 0; primary && i < state->cfg.count; ++i) {
        tall = tall || (entries[i].has_icon && entries[i].has_label);
    }

    int32_t height = m3_dp(density, tall ? 64 : 48);
    lv_obj_set_height(state->root, height);
    lv_obj_update_layout(state->root);
    int32_t viewport = max_px(0, lv_obj_get_content_width(state->root));
    bool changed = state->viewport != viewport || state->height != height;
    state->viewport = viewport;
    state->height = height;
    int32_t edge = scrollable ? m3_dp(density, 52) : 0;
    int32_t padding = m3_dp(density, 12);
    int32_t minimum_width = m3_dp(density, 90);
    size_t count = state->cfg.count;
    size_t viewport_size = (size_t)viewport;
    size_t remainder = count ? viewport_size % count : 0;
    int32_t fixed_width = count ? (int32_t)(viewport_size / count) : 0;
    int32_t x = edge;

    for (size_t i = 0; i < count; ++i) {
        const m3_tabs_entry_t *entry = &entries[i];
        int32_t width = fixed_width + (i < remainder ? 1 : 0);
        if (scrollable) {
            int32_t icon = entry->has_icon ? m3_dp(density, 24) : 0;
            int32_t gap = icon && entry->has_label ? m3_dp(density, 8) : 0;
            int32_t content =
                primary ? max_px(icon, entry->text_width) : icon + gap + entry->text_width;
            width = max_px(minimum_width, content + padding + padding);
            width = min_px(width, max_px(0, LV_COORD_MAX - edge - x));
        }
        if (layout_entry(&state->entries[i], x, width, height)) {
            changed = true;
        }
        x += width;
    }

    int32_t rail_width = max_px(viewport, x + edge);
    int32_t divider_height = m3_dp(density, 1);
    lv_obj_set_size(state->rail, rail_width, height);
    lv_obj_set_hidden(state->divider, primary);
    lv_obj_set_pos(state->divider, 0, height - divider_height);
    lv_obj_set_size(state->divider, rail_width, divider_height);
    lv_obj_update_layout(state->root);
    state->layout_dirty = false;
    return changed;
}

static void update_scroll_hint(m3_tpl_tabs_state_t *state) {
    if (!state->root || !state->hint) {
        return;
    }
    bool show = false;
    if (state->cfg.scrollable && state->viewport > 0) {
        int32_t end = 0;
        for (size_t i = 0; i < state->cfg.count; ++i) {
            int32_t right = state->entries[i].x + state->entries[i].width;
            if (right > end) {
                end = right;
            }
        }
        int32_t scroll = lv_obj_get_scroll_x(state->root);
        int32_t margin = m3_dp(state->ctx->density, 1);
        show = end > scroll + state->viewport + margin;
        if (show) {
            int32_t width = m3_dp(state->ctx->density, 32);
            lv_obj_set_size(state->hint, width, state->height);
            lv_obj_set_pos(state->hint, scroll + state->viewport - width, 0);
        }
    }
    lv_obj_set_hidden(state->hint, !show);
}

static void tick_tabs(lv_timer_t *clock) {
    m3_tpl_tabs_state_t *state = lv_timer_get_user_data(clock);
    uint32_t now = lv_tick_get();
    float seconds = (float)(now - state->last_tick) / 1000.0f;
    state->last_tick = now;

    if (state->layout_dirty) {
        if (layout_tabs(state)) {
            target_indicator(state, false);
            reveal_selection(state, false);
        }
        update_scroll_hint(state);
    }
    if (indicator_moving(state)) {
        (void)m3_spring_step(&state->start, seconds);
        (void)m3_spring_step(&state->end, seconds);
        place_indicator(state);
    }
    bool active = indicator_moving(state);
    for (size_t i = 0; i < state->cfg.count; ++i) {
        m3_tabs_entry_t *entry = &state->entries[i];
        if (entry->ripple.active) {
            (void)m3_ripple_tick(&entry->ripple, now, entry->ink, state->ctx->motion == M3_REDUCED);
            active = active || entry->ripple.active;
        }
    }
    if (!active && !state->layout_dirty) {
        state->ticking = false;
        lv_timer_pause(clock);
    }
}

static void root_event(lv_event_t *event) {
    m3_tpl_tabs_state_t *state = lv_event_get_user_data(event);
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_SIZE_CHANGED) {
        state->layout_dirty = true;
        wake_clock(state);
    } else if (code == LV_EVENT_SCROLL) {
        update_scroll_hint(state);
    } else {
        if (state->clock) {
            lv_timer_delete(state->clock);
        }
        release_entries(state, false);
        *state = (m3_tpl_tabs_state_t){0};
    }
}

lv_obj_t *m3_tpl_tabs_create(lv_obj_t *parent, const m3_context_t *ctx, m3_tpl_tabs_state_t *state,
                             const m3_tpl_tabs_cfg_t *cfg) {
    if (cfg->count && !cfg->items) {
        return NULL;
    }

    *state = (m3_tpl_tabs_state_t){.ctx = ctx, .cfg = {.selected = M3_TABS_NO_SELECTION}};
    state->root = passive_box(parent);
    lv_obj_set_width(state->root, lv_pct(100));
    lv_obj_set_style_bg_color(state->root, ctx->colors.surface, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(state->root, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_scroll_dir(state->root, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(state->root, LV_SCROLLBAR_MODE_OFF);
    state->rail = passive_box(state->root);
    state->divider = passive_box(state->rail);
    lv_obj_set_style_bg_color(state->divider, ctx->colors.outline_variant, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(state->divider, LV_OPA_COVER, LV_PART_MAIN);
    state->indicator = passive_box(state->rail);
    lv_obj_set_hidden(state->indicator, true);
    state->mark = passive_box(state->indicator);
    lv_obj_set_style_bg_color(state->mark, ctx->colors.primary, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(state->mark, LV_OPA_COVER, LV_PART_MAIN);

    state->hint = passive_box(state->root);
    lv_obj_set_style_bg_color(state->hint, ctx->colors.surface, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(state->hint, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_main_opa(state->hint, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(state->hint, ctx->colors.surface, LV_PART_MAIN);
    lv_obj_set_style_bg_grad_opa(state->hint, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(state->hint, LV_GRAD_DIR_HOR, LV_PART_MAIN);
    lv_obj_set_style_border_width(state->hint, 0, LV_PART_MAIN);
    lv_obj_set_hidden(state->hint, true);
    state->hint_icon = lv_image_create(state->hint);
    lv_obj_set_clickable(state->hint_icon, false);
    lv_obj_set_click_focusable(state->hint_icon, false);
    lv_obj_set_scrollable(state->hint_icon, false);
    (void)m3_material_symbol_apply_sized(state->hint_icon, M3_MATERIAL_SYMBOL_CHEVRON_RIGHT,
                                         ctx->density, ctx->colors.on_surface_variant, 20.0f);
    lv_obj_center(state->hint_icon);

    lv_obj_add_event_cb(state->root, root_event, LV_EVENT_SIZE_CHANGED, state);
    lv_obj_add_event_cb(state->root, root_event, LV_EVENT_SCROLL, state);
    lv_obj_add_event_cb(state->root, root_event, LV_EVENT_DELETE, state);
    state->clock = lv_timer_create(tick_tabs, 16, state);
    if (!state->clock) {
        m3_tpl_tabs_destroy(state);
        return NULL;
    }
    lv_timer_pause(state->clock);
    m3_tpl_tabs_sync(state, cfg);
    if (state->cfg.count != cfg->count) {
        m3_tpl_tabs_destroy(state);
        return NULL;
    }
    return state->root;
}

void m3_tpl_tabs_sync(m3_tpl_tabs_state_t *state, const m3_tpl_tabs_cfg_t *cfg) {
    if (!state->root || (cfg->count && !cfg->items)) {
        return;
    }

    m3_tpl_tabs_cfg_t next = *cfg;
    bool replace = next.count != state->cfg.count;
    bool presentation_changed =
        replace || next.variant != state->cfg.variant || next.scrollable != state->cfg.scrollable;
    bool selection_changed = next.selected != state->cfg.selected;
    if (replace) {
        if (next.count > SIZE_MAX / sizeof(*state->entries)) {
            return;
        }
        m3_tabs_entry_t *entries = NULL;
        if (next.count) {
            entries = lv_malloc_zeroed(next.count * sizeof(*entries));
            if (!entries) {
                return;
            }
        }
        release_entries(state, true);
        state->entries = entries;
    }

    state->cfg = next;
    lv_obj_set_scrollable(state->root, next.scrollable);
    for (size_t i = 0; i < next.count; ++i) {
        if (replace) {
            create_entry(state, i);
        } else {
            configure_entry(&state->entries[i], &next.items[i]);
        }
    }
    if (replace) {
        lv_obj_move_to_index(state->indicator, -1);
    }

    bool geometry_changed = layout_tabs(state);
    bool animate = !presentation_changed && !geometry_changed;
    target_indicator(state, animate);
    if (selection_changed || !animate) {
        reveal_selection(state, animate);
    }
    update_scroll_hint(state);
}

void m3_tpl_tabs_destroy(m3_tpl_tabs_state_t *state) {
    if (state && state->root) {
        lv_obj_delete(state->root);
    }
}

static void free_demo(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void demo_row(lv_obj_t *stage, const m3_context_t *ctx, const char *caption,
                     const m3_tpl_tabs_cfg_t *cfg) {
    m3_tpl_tabs_state_t *state = lv_malloc_zeroed(sizeof(*state));
    if (!state) {
        return;
    }
    lv_obj_t *caption_box = m3_box(stage);
    lv_obj_set_size(caption_box, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_top(caption_box, m3_dp(ctx->density, 6), 0);
    lv_obj_set_style_pad_bottom(caption_box, m3_dp(ctx->density, 2), 0);
    lv_obj_t *label = lv_label_create(caption_box);
    lv_label_set_text(label, caption);
    m3_type_apply(label, ctx->density, M3_LABEL_MEDIUM, false);
    lv_obj_set_style_text_color(label, ctx->colors.on_surface_variant, LV_PART_MAIN);
    lv_obj_set_width(label, lv_pct(100));
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_t *row = m3_tpl_tabs_create(stage, ctx, state, cfg);
    if (row) {
        lv_obj_add_event_cb(row, free_demo, LV_EVENT_DELETE, state);
    } else {
        lv_obj_delete(caption_box);
        lv_free(state);
    }
}

void m3_tpl_tabs_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const m3_tabs_item_t primary[] = {
        {.label = "Home", .icon = LV_SYMBOL_HOME},
        {.label = "Updates"},
        {.icon = LV_SYMBOL_OK},
        {.label = "Archive", .disabled = true},
    };
    static const m3_tabs_item_t secondary[] = {
        {.label = "Today"},
        {.label = "Week", .icon = LV_SYMBOL_LIST},
        {.label = "Month"},
    };
    static const m3_tabs_item_t scrolling[] = {
        {.label = "Overview"},
        {.label = "Activity"},
        {.label = "Media", .icon = LV_SYMBOL_IMAGE},
        {.label = "Downloads", .icon = LV_SYMBOL_DOWNLOAD},
        {.label = "Shared"},
        {.label = "Archive", .disabled = true},
    };

    const m3_tpl_tabs_cfg_t fixed_primary = {
        .variant = M3_TABS_PRIMARY,
        .items = primary,
        .count = sizeof(primary) / sizeof(primary[0]),
        .selected = 0,
    };
    const m3_tpl_tabs_cfg_t fixed_secondary = {
        .variant = M3_TABS_SECONDARY,
        .items = secondary,
        .count = sizeof(secondary) / sizeof(secondary[0]),
        .selected = 1,
    };
    const m3_tpl_tabs_cfg_t scrollable = {
        .variant = M3_TABS_SECONDARY,
        .items = scrolling,
        .count = sizeof(scrolling) / sizeof(scrolling[0]),
        .selected = 4,
        .scrollable = true,
    };
    demo_row(stage, ctx, "Primary tabs", &fixed_primary);
    demo_row(stage, ctx, "Secondary tabs", &fixed_secondary);
    demo_row(stage, ctx, "Scrollable tabs", &scrollable);
}

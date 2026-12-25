#include "m3_tpl_navigation_suite_scaffold.h"

#include <string.h>

static bool icon_symbol(const char *icon, m3_material_symbol_t *symbol) {
    if (!icon)
        return false;
    if (strcmp(icon, "home") == 0 || strcmp(icon, LV_SYMBOL_HOME) == 0)
        *symbol = M3_MATERIAL_SYMBOL_HOME;
    else if (strcmp(icon, "folder") == 0 || strcmp(icon, LV_SYMBOL_DIRECTORY) == 0 ||
             strcmp(icon, LV_SYMBOL_FILE) == 0)
        *symbol = M3_MATERIAL_SYMBOL_FOLDER;
    else if (strcmp(icon, "bookmark") == 0 || strcmp(icon, LV_SYMBOL_SAVE) == 0)
        *symbol = M3_MATERIAL_SYMBOL_BOOKMARK;
    else if (strcmp(icon, "mail") == 0 || strcmp(icon, LV_SYMBOL_ENVELOPE) == 0)
        *symbol = M3_MATERIAL_SYMBOL_MAIL;
    else if (strcmp(icon, "settings") == 0 || strcmp(icon, LV_SYMBOL_SETTINGS) == 0)
        *symbol = M3_MATERIAL_SYMBOL_SETTINGS;
    else if (strcmp(icon, "archive") == 0)
        *symbol = M3_MATERIAL_SYMBOL_ARCHIVE;
    else
        return false;
    return true;
}

static int32_t min_size(int32_t first, int32_t second) {
    return first < second ? first : second;
}

static int32_t nonnegative(int32_t size) {
    return size > 0 ? size : 0;
}

static lv_obj_t *plain_box(lv_obj_t *parent) {
    if (parent == NULL) {
        return NULL;
    }
    lv_obj_t *obj = lv_obj_create(parent);
    if (obj != NULL) {
        lv_obj_remove_style_all(obj);
        lv_obj_set_scrollable(obj, false);
        lv_obj_set_clickable(obj, false);
        lv_obj_set_click_focusable(obj, false);
        lv_obj_set_overflow_visible(obj, false);
    }
    return obj;
}

static lv_obj_t *plain_label(lv_obj_t *parent) {
    if (parent == NULL) {
        return NULL;
    }
    lv_obj_t *label = lv_label_create(parent);
    if (label != NULL) {
        lv_obj_remove_style_all(label);
        lv_obj_set_clickable(label, false);
        lv_obj_set_click_focusable(label, false);
        lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    }
    return label;
}

static void surface(lv_obj_t *obj, lv_color_t color) {
    lv_obj_set_style_bg_color(obj, color, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
}

static lv_color_t navigation_color(const m3_tpl_navigation_suite_scaffold_state_t *state) {
    const m3_colors_t *colors = &state->ctx->colors;
    switch (state->window_class) {
    case M3_COMPACT:
        return colors->surface_container;
    case M3_MEDIUM:
        return colors->surface_container;
    case M3_EXPANDED:
        return colors->surface_container_low;
    }
    return colors->surface;
}

static void paint_slot(m3_tpl_navigation_suite_scaffold_state_t *state, unsigned index) {
    m3_tpl_navigation_suite_scaffold_slot_t *slot = &state->slots[index];
    const m3_colors_t *colors = &state->ctx->colors;
    bool selected = state->selected == (int)index;
    bool drawer = state->window_class == M3_EXPANDED;
    lv_color_t ink = selected ? colors->on_secondary_container : colors->on_surface_variant;
    if (!slot->enabled) {
        ink = colors->on_surface;
    }
    lv_color_t label_ink = selected && !drawer && slot->has_icon ? colors->on_surface : ink;
    lv_opa_t opacity = slot->enabled ? LV_OPA_COVER : (lv_opa_t)M3_DISABLED_CONTENT;
    lv_obj_set_style_text_color(slot->icon, ink, 0);
    lv_obj_set_style_text_color(slot->label, label_ink, 0);
    lv_obj_set_style_text_opa(slot->icon, opacity, 0);
    lv_obj_set_style_text_opa(slot->label, opacity, 0);
    if (slot->has_symbol) {
        m3_material_symbol_t symbol = slot->symbol;
        if (selected && slot->enabled && symbol == M3_MATERIAL_SYMBOL_HOME) {
            symbol = M3_MATERIAL_SYMBOL_HOME_FILLED;
        }
        (void)m3_material_symbol_apply(slot->glyph, symbol, state->ctx->density, ink);
        lv_obj_set_style_opa(slot->glyph, opacity, 0);
    }

    m3_interaction_t interaction = M3_REST;
    if (slot->pressed) {
        interaction = M3_PRESS;
    } else if (slot->focused) {
        interaction = M3_FOCUS;
    } else if (slot->hovered) {
        interaction = M3_HOVER;
    }
    lv_opa_t wash = slot->enabled ? m3_state_alpha(interaction) : LV_OPA_TRANSP;
    lv_color_t base = selected ? colors->secondary_container : navigation_color(state);
    surface(slot->indicator, lv_color_mix(ink, base, wash));
    lv_obj_set_hidden(slot->indicator, !selected && wash == LV_OPA_TRANSP);
    m3_focus_ring(slot->indicator, state->ctx->density, colors->secondary,
                  slot->enabled && slot->focused);
}

static void place(lv_obj_t *obj, int32_t x, int32_t y, int32_t width, int32_t height) {
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, width, height);
}

static int32_t line_height(lv_obj_t *label) {
    return lv_font_get_line_height(lv_obj_get_style_text_font(label, 0));
}

static void layout_slot(m3_tpl_navigation_suite_scaffold_state_t *state, unsigned index,
                        int32_t width, int32_t height) {
    m3_tpl_navigation_suite_scaffold_slot_t *slot = &state->slots[index];
    m3_density_t d = state->ctx->density;
    bool drawer = state->window_class == M3_EXPANDED;
    int32_t inset = min_size(width / 2, m3_dp(d, 4));
    int32_t inner = width - 2 * inset;
    int32_t label_height = slot->has_label ? min_size(height, line_height(slot->label)) : 0;
    int32_t icon_height = slot->has_icon ? min_size(height, line_height(slot->icon)) : 0;
    int32_t icon_width = 0;
    int32_t icon_x = 0;
    int32_t icon_y = 0;
    int32_t pill_width;
    int32_t pill_height;
    int32_t pill_y;
    if (drawer) {
        int32_t padding = min_size(inner / 2, m3_dp(d, 16));
        int32_t available = inner - 2 * padding;
        icon_width = slot->has_icon ? min_size(available, m3_dp(d, 28)) : 0;
        int32_t gap =
            icon_width > 0 && slot->has_label ? min_size(available - icon_width, m3_dp(d, 12)) : 0;
        icon_x = inset + padding;
        icon_y = (height - icon_height) / 2;
        place(slot->label, icon_x + icon_width + gap, (height - label_height) / 2,
              available - icon_width - gap, label_height);
        pill_width = inner;
        pill_height = height;
        pill_y = 0;
    } else {
        int32_t gap = slot->has_icon && slot->has_label ? m3_dp(d, 4) : 0;
        int32_t pill_min_height = m3_dp(d, 32);
        if (!slot->has_icon && label_height > pill_min_height) {
            pill_min_height = label_height;
        }
        pill_height = min_size(height, pill_min_height);
        if (slot->has_icon && slot->has_label) {
            label_height = min_size(label_height, height - pill_height);
            gap = min_size(gap, height - pill_height - label_height);
            pill_y = (height - pill_height - gap - label_height) / 2;
        } else {
            pill_y = (height - pill_height) / 2;
        }
        icon_height = min_size(icon_height, pill_height);
        icon_width = min_size(inner, m3_dp(d, 28));
        icon_x = (width - icon_width) / 2;
        icon_y = pill_y + (pill_height - icon_height) / 2;
        int32_t label_y = slot->has_icon && slot->has_label ? pill_y + pill_height + gap
                                                            : (height - label_height) / 2;
        place(slot->label, inset, label_y, inner, label_height);
        pill_width = slot->has_icon
                         ? min_size(inner, m3_dp(d, state->window_class == M3_COMPACT ? 64 : 56))
                         : inner;
    }
    place(slot->icon, icon_x, icon_y, icon_width, icon_height);
    int32_t glyph = min_size(m3_dp(d, 24), min_size(icon_width, icon_height));
    place(slot->glyph, icon_x + (icon_width - glyph) / 2, icon_y + (icon_height - glyph) / 2, glyph,
          glyph);
    place(slot->indicator, (width - pill_width) / 2, pill_y, pill_width, pill_height);
}

static void layout_suite(m3_tpl_navigation_suite_scaffold_state_t *state) {
    m3_density_t d = state->ctx->density;
    lv_display_t *display = lv_obj_get_display(state->root);
    m3_window_t next = m3_window_class(d, lv_display_get_horizontal_resolution(display));
    if (next != state->window_class) {
        lv_obj_scroll_to_y(state->navigation, 0, LV_ANIM_OFF);
        state->window_class = next;
    }
    bool compact = next == M3_COMPACT;
    bool drawer = next == M3_EXPANDED;
    int32_t width = nonnegative(lv_obj_get_content_width(state->root));
    int32_t height = nonnegative(lv_obj_get_content_height(state->root));
    if (width <= 0 || height <= 0) {
        return;
    }
    bool has_navigation = state->count > 0;
    int32_t nav_width = compact ? width : min_size(width, m3_dp(d, drawer ? 360 : 96));
    int32_t nav_height = compact ? min_size(height, m3_dp(d, 80)) : height;
    int32_t content_x = !compact && has_navigation ? nav_width : 0;
    int32_t content_height = compact && has_navigation ? height - nav_height : height;
    place(state->content, content_x, 0, width - content_x, content_height);
    place(state->navigation, 0, compact ? height - nav_height : 0, nav_width, nav_height);
    lv_obj_set_hidden(state->navigation, !has_navigation);
    lv_obj_set_scrollable(state->navigation, !compact);
    surface(state->navigation, navigation_color(state));

    int32_t inset = drawer ? min_size(nav_width / 2, m3_dp(d, 8)) : 0;
    int32_t row_y = m3_dp(d, drawer ? 16 : 44);
    int32_t row_height = m3_dp(d, drawer ? 56 : 64);
    int32_t row_gap = m3_dp(d, 4);
    for (unsigned index = 0; index < state->count; ++index) {
        m3_tpl_navigation_suite_scaffold_slot_t *slot = &state->slots[index];
        int32_t x = inset;
        int32_t y = row_y;
        int32_t item_width = nav_width - 2 * inset;
        int32_t item_height = row_height;
        if (compact) {
            x = (int32_t)((int64_t)nav_width * index / state->count);
            y = 0;
            item_width = (int32_t)((int64_t)nav_width * (index + 1U) / state->count) - x;
            item_height = nav_height;
        }
        place(slot->root, x, y, item_width, item_height);
        m3_type_apply(slot->icon, d, M3_TITLE_LARGE, false);
        m3_type_apply(slot->label, d, drawer ? M3_LABEL_LARGE : M3_LABEL_MEDIUM, false);
        lv_obj_set_style_text_align(slot->label, drawer ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_CENTER,
                                    0);
        lv_obj_set_style_radius(slot->indicator, m3_dp(d, drawer ? 28 : 16), 0);
        layout_slot(state, index, item_width, item_height);
        paint_slot(state, index);
        row_y += row_height + row_gap;
    }
}

static void slot_event(lv_event_t *event) {
    lv_event_code_t code = lv_event_get_code(event);
    switch (code) {
    case LV_EVENT_CLICKED:
    case LV_EVENT_PRESSED:
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
    case LV_EVENT_HOVER_OVER:
    case LV_EVENT_HOVER_LEAVE:
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        break;
    default:
        return;
    }

    m3_tpl_navigation_suite_scaffold_state_t *state = lv_event_get_user_data(event);
    lv_obj_t *target = lv_event_get_current_target(event);
    unsigned index = 0;
    while (index < state->count && state->slots[index].root != target) {
        ++index;
    }
    if (index == state->count || !state->slots[index].enabled) {
        return;
    }
    m3_tpl_navigation_suite_scaffold_slot_t *slot = &state->slots[index];
    switch (code) {
    case LV_EVENT_CLICKED: {
        int previous = state->selected;
        state->selected = (int)index;
        if (previous != M3_NAVIGATION_SUITE_NO_SELECTION && previous != state->selected) {
            paint_slot(state, (unsigned)previous);
        }
        paint_slot(state, index);
        if (state->activate != NULL) {
            state->activate(state->user, index);
        }
        return;
    }
    case LV_EVENT_PRESSED:
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        slot->pressed = code == LV_EVENT_PRESSED;
        break;
    case LV_EVENT_HOVER_OVER:
    case LV_EVENT_HOVER_LEAVE:
        slot->hovered = code == LV_EVENT_HOVER_OVER;
        break;
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        slot->focused = code == LV_EVENT_FOCUSED;
        if (slot->focused && state->window_class != M3_COMPACT) {
            lv_obj_scroll_to_view(slot->root, LV_ANIM_OFF);
        }
        break;
    default:
        return;
    }
    paint_slot(state, index);
}

static void resize_event(lv_event_t *event) {
    layout_suite(lv_event_get_user_data(event));
}

static void root_deleted(lv_event_t *event) {
    m3_tpl_navigation_suite_scaffold_state_t *state = lv_event_get_user_data(event);
    if (state->resolution_event != NULL) {
        lv_display_remove_event_cb_with_user_data(lv_obj_get_display(state->root), resize_event,
                                                  state);
    }
    lv_obj_remove_event_cb_with_user_data(state->root, resize_event, state);
    for (unsigned index = 0; index < M3_NAVIGATION_SUITE_MAX_ITEMS; ++index) {
        lv_obj_t *slot = state->slots[index].root;
        if (slot != NULL) {
            lv_obj_remove_event_cb_with_user_data(slot, slot_event, state);
        }
    }
    *state = (m3_tpl_navigation_suite_scaffold_state_t){0};
}

static bool create_slot(m3_tpl_navigation_suite_scaffold_state_t *state, unsigned index) {
    m3_tpl_navigation_suite_scaffold_slot_t *slot = &state->slots[index];
    slot->root = plain_box(state->navigation);
    slot->indicator = plain_box(slot->root);
    slot->icon = plain_label(slot->root);
    slot->glyph = lv_image_create(slot->root);
    slot->label = plain_label(slot->root);
    if (slot->indicator == NULL || slot->icon == NULL || slot->glyph == NULL ||
        slot->label == NULL) {
        return false;
    }
    lv_obj_set_clickable(slot->glyph, false);
    lv_obj_set_click_focusable(slot->glyph, false);
    lv_obj_set_scrollable(slot->glyph, false);
    lv_obj_set_hidden(slot->glyph, true);
    lv_obj_set_style_text_align(slot->icon, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_hidden(slot->root, true);
    lv_obj_add_state(slot->root, LV_STATE_DISABLED);
    if (lv_obj_add_event_cb(slot->root, slot_event, LV_EVENT_ALL, state) == NULL) {
        return false;
    }
    lv_group_t *group = lv_group_get_default();
    if (group != NULL) {
        lv_group_add_obj(group, slot->root);
    }
    return true;
}

lv_obj_t *
m3_tpl_navigation_suite_scaffold_create(lv_obj_t *parent, const m3_context_t *ctx,
                                        m3_tpl_navigation_suite_scaffold_state_t *state,
                                        const m3_tpl_navigation_suite_scaffold_cfg_t *cfg) {
    *state = (m3_tpl_navigation_suite_scaffold_state_t){.ctx = ctx};
    lv_obj_t *root = plain_box(parent);
    if (root == NULL) {
        *state = (m3_tpl_navigation_suite_scaffold_state_t){0};
        return NULL;
    }
    state->root = root;
    if (lv_obj_add_event_cb(root, root_deleted, LV_EVENT_DELETE, state) == NULL) {
        lv_obj_delete(root);
        *state = (m3_tpl_navigation_suite_scaffold_state_t){0};
        return NULL;
    }
    lv_obj_set_size(root, lv_pct(100), lv_pct(100));
    state->content = plain_box(root);
    state->navigation = plain_box(root);
    if (state->content == NULL || state->navigation == NULL) {
        m3_tpl_navigation_suite_scaffold_destroy(state);
        return NULL;
    }
    lv_obj_set_scroll_dir(state->navigation, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(state->navigation, LV_SCROLLBAR_MODE_OFF);
    for (unsigned index = 0; index < M3_NAVIGATION_SUITE_MAX_ITEMS; ++index) {
        if (!create_slot(state, index)) {
            m3_tpl_navigation_suite_scaffold_destroy(state);
            return NULL;
        }
    }
    if (lv_obj_add_event_cb(root, resize_event, LV_EVENT_SIZE_CHANGED, state) == NULL) {
        m3_tpl_navigation_suite_scaffold_destroy(state);
        return NULL;
    }
    state->resolution_event = lv_display_add_event_cb(lv_obj_get_display(root), resize_event,
                                                      LV_EVENT_RESOLUTION_CHANGED, state);
    if (state->resolution_event == NULL) {
        m3_tpl_navigation_suite_scaffold_destroy(state);
        return NULL;
    }
    m3_tpl_navigation_suite_scaffold_sync(state, cfg);
    return root;
}

void m3_tpl_navigation_suite_scaffold_sync(m3_tpl_navigation_suite_scaffold_state_t *state,
                                           const m3_tpl_navigation_suite_scaffold_cfg_t *cfg) {
    if (state->root == NULL) {
        return;
    }
    state->count =
        cfg->count > M3_NAVIGATION_SUITE_MAX_ITEMS ? M3_NAVIGATION_SUITE_MAX_ITEMS : cfg->count;
    state->selected = M3_NAVIGATION_SUITE_NO_SELECTION;
    if (cfg->selected >= 0 && (unsigned)cfg->selected < state->count &&
        !cfg->items[cfg->selected].disabled) {
        state->selected = cfg->selected;
    }
    state->activate = cfg->activate;
    state->user = cfg->user;
    surface(state->root, state->ctx->colors.surface);
    for (unsigned index = 0; index < M3_NAVIGATION_SUITE_MAX_ITEMS; ++index) {
        m3_tpl_navigation_suite_scaffold_slot_t *slot = &state->slots[index];
        const m3_tpl_navigation_suite_scaffold_item_t *item = &cfg->items[index];
        bool visible = index < state->count;
        slot->enabled = visible && !item->disabled;
        lv_obj_set_hidden(slot->root, !visible);
        lv_obj_set_clickable(slot->root, slot->enabled);
        lv_obj_set_click_focusable(slot->root, slot->enabled);
        if (slot->enabled) {
            lv_obj_remove_state(slot->root, LV_STATE_DISABLED);
            slot->focused = lv_obj_has_state(slot->root, LV_STATE_FOCUSED);
        } else {
            lv_obj_add_state(slot->root, LV_STATE_DISABLED);
            slot->pressed = false;
            slot->hovered = false;
            slot->focused = false;
        }
        if (visible) {
            slot->has_icon = item->icon != NULL && item->icon[0] != '\0';
            slot->has_label = item->label != NULL && item->label[0] != '\0';
            slot->has_symbol = slot->has_icon && icon_symbol(item->icon, &slot->symbol);
            lv_label_set_text(slot->icon, slot->has_icon && !slot->has_symbol ? item->icon : "");
            lv_label_set_text(slot->label, slot->has_label ? item->label : "");
            lv_obj_set_hidden(slot->icon, !slot->has_icon);
            lv_obj_set_hidden(slot->glyph, !slot->has_icon || !slot->has_symbol);
            lv_obj_set_hidden(slot->label, !slot->has_label);
        }
    }
    layout_suite(state);
}

void m3_tpl_navigation_suite_scaffold_destroy(m3_tpl_navigation_suite_scaffold_state_t *state) {
    if (state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

typedef struct {
    m3_tpl_navigation_suite_scaffold_state_t suite;
    lv_obj_t *title, *first, *second;
} suite_preview_t;

static void preview_select(void *user, unsigned index) {
    suite_preview_t *preview = user;
    static const char *const pages[][3] = {
        {"Home", "Weekly journal", "Trip photos"},
        {"Library", "Field recordings", "Reading list"},
        {"Saved", "Offline maps", "Travel notes"},
    };
    lv_label_set_text(preview->title, pages[index][0]);
    lv_label_set_text(preview->first, pages[index][1]);
    lv_label_set_text(preview->second, pages[index][2]);
}

static lv_obj_t *preview_row(lv_obj_t *parent, const m3_context_t *ctx, int32_t height,
                             m3_type_role_t role, lv_color_t fill, lv_color_t ink) {
    lv_obj_t *row = plain_box(parent);
    if (row == NULL) {
        return NULL;
    }
    lv_obj_set_size(row, lv_pct(100), height);
    lv_obj_set_style_radius(row, m3_dp(ctx->density, 12), 0);
    lv_obj_set_style_pad_hor(row, m3_dp(ctx->density, 16), 0);
    surface(row, fill);
    lv_obj_t *label = plain_label(row);
    if (label != NULL) {
        m3_type_apply(label, ctx->density, role, false);
        lv_obj_set_style_text_color(label, ink, 0);
        lv_obj_set_width(label, lv_pct(100));
        lv_obj_align(label, LV_ALIGN_LEFT_MID, 0, 0);
    }
    return label;
}

static lv_obj_t *preview_icon_slot(lv_obj_t *parent, const m3_context_t *ctx,
                                   m3_material_symbol_t glyph, lv_color_t ink) {
    lv_obj_t *slot = plain_box(parent);
    if (slot == NULL) {
        return NULL;
    }
    lv_obj_set_size(slot, m3_dp(ctx->density, 48), m3_dp(ctx->density, 48));
    lv_obj_t *image = lv_image_create(slot);
    if (image != NULL && m3_material_symbol_apply(image, glyph, ctx->density, ink)) {
        lv_obj_center(image);
    }
    return slot;
}

static lv_obj_t *preview_top_bar(lv_obj_t *parent, const m3_context_t *ctx) {
    m3_density_t d = ctx->density;
    const m3_colors_t *c = &ctx->colors;
    lv_obj_t *bar = plain_box(parent);
    if (bar == NULL) {
        return NULL;
    }
    lv_obj_set_size(bar, lv_pct(100), m3_dp(d, 64));
    surface(bar, c->surface);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_left(bar, m3_dp(d, 4), 0);
    lv_obj_set_style_pad_right(bar, m3_dp(d, 4), 0);
    lv_obj_set_style_pad_column(bar, m3_dp(d, 4), 0);
    (void)preview_icon_slot(bar, ctx, M3_MATERIAL_SYMBOL_MENU, c->on_surface);
    lv_obj_t *title = plain_label(bar);
    if (title == NULL) {
        return NULL;
    }
    lv_obj_set_style_text_color(title, c->on_surface, 0);
    m3_type_apply(title, d, M3_TITLE_LARGE, false);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_pad_left(title, m3_dp(d, 4), 0);
    lv_obj_set_flex_grow(title, 1);
    (void)preview_icon_slot(bar, ctx, M3_MATERIAL_SYMBOL_SEARCH, c->on_surface_variant);
    return title;
}

static void preview_deleted(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

void m3_tpl_navigation_suite_scaffold_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    suite_preview_t *preview = lv_malloc(sizeof(*preview));
    if (preview == NULL) {
        return;
    }
    const m3_tpl_navigation_suite_scaffold_cfg_t cfg = {
        .items = {{"Home", "home", false},
                  {"Library", "folder", false},
                  {"Saved", "bookmark", false}},
        .count = 3,
        .selected = 1,
        .activate = preview_select,
        .user = preview,
    };
    lv_obj_t *root = m3_tpl_navigation_suite_scaffold_create(stage, ctx, &preview->suite, &cfg);
    if (root == NULL) {
        lv_free(preview);
        return;
    }
    m3_density_t d = ctx->density;
    const m3_colors_t *c = &ctx->colors;
    lv_obj_t *content = preview->suite.content;
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(content, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_all(content, 0, 0);
    lv_obj_set_style_pad_row(content, 0, 0);
    preview->title = preview_top_bar(content, ctx);
    lv_obj_t *body = plain_box(content);
    if (body != NULL) {
        lv_obj_set_size(body, lv_pct(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        lv_obj_set_style_pad_all(body, m3_dp(d, 12), 0);
        lv_obj_set_style_pad_row(body, m3_dp(d, 8), 0);
    }
    preview->first = body != NULL ? preview_row(body, ctx, m3_dp(d, 40), M3_BODY_LARGE,
                                                c->surface_container, c->on_surface)
                                  : NULL;
    preview->second = body != NULL ? preview_row(body, ctx, m3_dp(d, 40), M3_BODY_LARGE,
                                                 c->surface_container, c->on_surface)
                                   : NULL;
    if (preview->title == NULL || preview->first == NULL || preview->second == NULL ||
        lv_obj_add_event_cb(root, preview_deleted, LV_EVENT_DELETE, preview) == NULL) {
        m3_tpl_navigation_suite_scaffold_destroy(&preview->suite);
        lv_free(preview);
        return;
    }
    preview_select(preview, (unsigned)cfg.selected);
}

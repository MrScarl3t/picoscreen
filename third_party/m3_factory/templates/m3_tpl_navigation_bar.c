#include "m3_tpl_navigation_bar.h"

#include <math.h>
#include <string.h>

static bool icon_symbol(const char *icon, m3_material_symbol_t *symbol) {
    if (!icon)
        return false;
    if (strcmp(icon, "home") == 0 || strcmp(icon, LV_SYMBOL_HOME) == 0)
        *symbol = M3_MATERIAL_SYMBOL_HOME;
    else if (strcmp(icon, "mail") == 0 || strcmp(icon, LV_SYMBOL_ENVELOPE) == 0)
        *symbol = M3_MATERIAL_SYMBOL_MAIL;
    else if (strcmp(icon, "bookmark") == 0 || strcmp(icon, LV_SYMBOL_SAVE) == 0)
        *symbol = M3_MATERIAL_SYMBOL_BOOKMARK;
    else if (strcmp(icon, "settings") == 0 || strcmp(icon, LV_SYMBOL_SETTINGS) == 0)
        *symbol = M3_MATERIAL_SYMBOL_SETTINGS;
    else if (strcmp(icon, "folder") == 0 || strcmp(icon, LV_SYMBOL_DIRECTORY) == 0 ||
             strcmp(icon, LV_SYMBOL_FILE) == 0)
        *symbol = M3_MATERIAL_SYMBOL_FOLDER;
    else if (strcmp(icon, "list") == 0 || strcmp(icon, LV_SYMBOL_LIST) == 0)
        *symbol = M3_MATERIAL_SYMBOL_LIST;
    else if (strcmp(icon, "archive") == 0)
        *symbol = M3_MATERIAL_SYMBOL_ARCHIVE;
    else if (strcmp(icon, "menu") == 0)
        *symbol = M3_MATERIAL_SYMBOL_MENU;
    else if (strcmp(icon, "search") == 0)
        *symbol = M3_MATERIAL_SYMBOL_SEARCH;
    else if (strcmp(icon, "close") == 0 || strcmp(icon, LV_SYMBOL_CLOSE) == 0)
        *symbol = M3_MATERIAL_SYMBOL_CLOSE;
    else if (strcmp(icon, "add") == 0 || strcmp(icon, LV_SYMBOL_PLUS) == 0)
        *symbol = M3_MATERIAL_SYMBOL_ADD;
    else if (strcmp(icon, "image") == 0 || strcmp(icon, LV_SYMBOL_IMAGE) == 0)
        *symbol = M3_MATERIAL_SYMBOL_IMAGE;
    else if (strcmp(icon, "download") == 0 || strcmp(icon, LV_SYMBOL_DOWNLOAD) == 0)
        *symbol = M3_MATERIAL_SYMBOL_DOWNLOAD;
    else if (strcmp(icon, "check") == 0 || strcmp(icon, LV_SYMBOL_OK) == 0)
        *symbol = M3_MATERIAL_SYMBOL_CHECK;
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

static int32_t bar_height(const m3_tpl_navigation_bar_state_t *state) {
    return m3_dp(state->ctx->density, state->cfg.tall ? 80 : 64);
}

static lv_obj_t *plain_box(lv_obj_t *parent) {
    lv_obj_t *obj = m3_box(parent);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, 0);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_click_focusable(obj, false);
    lv_obj_set_overflow_visible(obj, false);
    return obj;
}

static bool spring_moving(const m3_spring_t *spring) {
    return spring->position != spring->target || spring->velocity != 0.0f;
}

static void spring_snap(m3_spring_t *spring) {
    spring->position = spring->target;
    spring->velocity = 0.0f;
}

static void spring_step(m3_spring_t *spring, float seconds) {
    if (!spring_moving(spring)) {
        return;
    }
    m3_spring_step(spring, seconds);
    if (fabsf(spring->position - spring->target) < 0.01f && fabsf(spring->velocity) < 0.05f) {
        spring_snap(spring);
    }
}

static void wake_clock(m3_tpl_navigation_bar_state_t *state) {
    if (!state->ticking) {
        state->ticking = true;
        state->last_tick = lv_tick_get();
        lv_timer_reset(state->clock);
        lv_timer_resume(state->clock);
    }
}

static void paint_indicator(m3_tpl_navigation_bar_state_t *state) {
    lv_obj_set_pos(state->indicator, (int32_t)lroundf(state->indicator_x.position),
                   (int32_t)lroundf(state->indicator_y.position));
    lv_obj_set_width(state->indicator,
                     nonnegative((int32_t)lroundf(state->indicator_width.position)));
}

static void target_indicator(m3_tpl_navigation_bar_state_t *state, bool animate) {
    int selected = state->cfg.selected;
    if (selected == M3_NAVIGATION_BAR_NO_SELECTION) {
        state->indicator_ready = false;
        lv_obj_set_hidden(state->indicator, true);
        return;
    }

    const m3_tpl_navigation_bar_slot_t *slot = &state->slots[selected];
    if (slot->indicator_width == 0) {
        state->indicator_ready = false;
        lv_obj_set_hidden(state->indicator, true);
        return;
    }

    m3_motion_t motion = state->ctx->motion;
    m3_spring_target(&state->indicator_x, (float)slot->indicator_x, motion, M3_FAST_SPATIAL);
    m3_spring_target(&state->indicator_y, (float)slot->indicator_y, motion, M3_FAST_SPATIAL);
    m3_spring_target(&state->indicator_width, (float)slot->indicator_width, motion,
                     M3_FAST_SPATIAL);
    if (!animate || !state->indicator_ready || motion == M3_REDUCED) {
        spring_snap(&state->indicator_x);
        spring_snap(&state->indicator_y);
        spring_snap(&state->indicator_width);
        paint_indicator(state);
    } else {
        wake_clock(state);
    }
    state->indicator_ready = true;
    lv_obj_set_hidden(state->indicator, false);
}

static lv_color_t slot_ink(const m3_tpl_navigation_bar_state_t *state, unsigned index) {
    const m3_colors_t *colors = &state->ctx->colors;
    if (state->cfg.items[index].disabled) {
        return colors->on_surface;
    }
    return state->cfg.selected == (int)index ? colors->on_secondary_container
                                             : colors->on_surface_variant;
}

static void paint_effect(m3_tpl_navigation_bar_slot_t *slot) {
    float opacity = fminf((float)LV_OPA_COVER, fmaxf(0.0f, slot->effect.position));
    lv_obj_set_style_bg_opa(slot->wash, (lv_opa_t)lroundf(opacity), 0);
}

static void style_slot(m3_tpl_navigation_bar_state_t *state, unsigned index) {
    m3_tpl_navigation_bar_slot_t *slot = &state->slots[index];
    const m3_colors_t *colors = &state->ctx->colors;
    bool disabled = state->cfg.items[index].disabled;
    bool selected = state->cfg.selected == (int)index;
    lv_color_t ink = slot_ink(state, index);
    lv_opa_t content = disabled ? (lv_opa_t)M3_DISABLED_CONTENT : LV_OPA_COVER;

    lv_obj_set_style_text_color(slot->icon, ink, 0);
    lv_obj_set_style_text_color(slot->label, selected || disabled ? colors->on_surface : ink, 0);
    lv_obj_set_style_text_opa(slot->icon, content, 0);
    lv_obj_set_style_text_opa(slot->label, content, 0);
    if (slot->has_symbol) {
        m3_material_symbol_t symbol = slot->symbol;
        if (selected && !disabled && symbol == M3_MATERIAL_SYMBOL_HOME) {
            symbol = M3_MATERIAL_SYMBOL_HOME_FILLED;
        } else if (selected && !disabled && symbol == M3_MATERIAL_SYMBOL_STAR) {
            symbol = M3_MATERIAL_SYMBOL_STAR_FILLED;
        }
        (void)m3_material_symbol_apply(slot->glyph, symbol, state->ctx->density, ink);
        lv_obj_set_style_opa(slot->glyph, content, 0);
    }
    lv_obj_set_style_bg_color(slot->wash, ink, 0);
    m3_focus_ring(slot->wash, state->ctx->density, colors->secondary, slot->focused && !disabled);

    m3_interaction_t interaction = M3_REST;
    if (!disabled) {
        if (slot->pressed) {
            interaction = M3_PRESS;
        } else if (slot->focused) {
            interaction = M3_FOCUS;
        } else if (slot->hover) {
            interaction = M3_HOVER;
        }
    }
    m3_spring_target(&slot->effect, (float)m3_state_alpha(interaction), state->ctx->motion,
                     M3_FAST_EFFECTS);
    if (disabled || state->ctx->motion == M3_REDUCED) {
        spring_snap(&slot->effect);
        paint_effect(slot);
    } else if (spring_moving(&slot->effect)) {
        wake_clock(state);
    }
}

static void on_tick(lv_timer_t *timer) {
    m3_tpl_navigation_bar_state_t *state = lv_timer_get_user_data(timer);
    uint32_t now = lv_tick_get();
    float seconds = fminf(0.05f, (float)(now - state->last_tick) / 1000.0f);
    state->last_tick = now;

    bool busy = false;
    if (state->indicator_ready &&
        (spring_moving(&state->indicator_x) || spring_moving(&state->indicator_y) ||
         spring_moving(&state->indicator_width))) {
        spring_step(&state->indicator_x, seconds);
        spring_step(&state->indicator_y, seconds);
        spring_step(&state->indicator_width, seconds);
        paint_indicator(state);
        busy = spring_moving(&state->indicator_x) || spring_moving(&state->indicator_y) ||
               spring_moving(&state->indicator_width);
    }
    for (unsigned index = 0; index < state->cfg.count; ++index) {
        m3_tpl_navigation_bar_slot_t *slot = &state->slots[index];
        if (spring_moving(&slot->effect)) {
            spring_step(&slot->effect, seconds);
            paint_effect(slot);
            busy = spring_moving(&slot->effect) || busy;
        }
        if (slot->ripple.active) {
            m3_ripple_tick(&slot->ripple, now, slot_ink(state, index),
                           state->ctx->motion == M3_REDUCED);
            busy = slot->ripple.active || busy;
        }
    }
    if (!busy) {
        state->ticking = false;
        lv_timer_pause(timer);
    }
}

static int32_t text_width(lv_obj_t *label) {
    lv_point_t size;
    lv_text_get_size(&size, lv_label_get_text(label), lv_obj_get_style_text_font(label, 0),
                     lv_obj_get_style_text_letter_space(label, 0), 0, LV_COORD_MAX,
                     LV_TEXT_FLAG_NONE);
    return size.x;
}

static void layout_slot(m3_tpl_navigation_bar_state_t *state, unsigned index, int32_t left,
                        int32_t width, int32_t height) {
    m3_tpl_navigation_bar_slot_t *slot = &state->slots[index];
    m3_density_t d = state->ctx->density;
    bool horizontal = state->cfg.horizontal;
    bool icon = slot->has_symbol || lv_label_get_text(slot->icon)[0] != '\0';
    bool label = state->cfg.show_labels && lv_label_get_text(slot->label)[0] != '\0';
    int32_t inner = nonnegative(width - 2 * m3_dp(d, 4));
    int32_t icon_height = icon ? min_size(m3_dp(d, 24), height) : 0;
    int32_t icon_width = icon ? min_size(m3_dp(d, 24), inner) : 0;
    int32_t gap = icon && label ? m3_dp(d, 4) : 0;
    int32_t label_width = label ? text_width(slot->label) : 0;
    int32_t label_height =
        label ? lv_font_get_line_height(lv_obj_get_style_text_font(slot->label, 0)) : 0;

    int32_t icon_x = (width - icon_width) / 2;
    int32_t icon_y;
    int32_t label_x;
    int32_t label_y;
    int32_t pill_width;
    int32_t pill_height = min_size(m3_dp(d, 32), height);
    int32_t pill_y;
    if (horizontal) {
        label_width = min_size(label_width, nonnegative(inner - icon_width - gap));
        label_height = min_size(label_height, height);
        int32_t content_width = icon_width + (label_width > 0 ? gap + label_width : 0);
        icon_x = (width - content_width) / 2;
        icon_y = (height - icon_height) / 2;
        label_x = icon_x + icon_width + (label_width > 0 ? gap : 0);
        label_y = (height - label_height) / 2;
        pill_width = min_size(inner, content_width + m3_dp(d, 16));
        pill_y = (height - pill_height) / 2;
    } else {
        label_width = min_size(label_width, inner);
        gap = label_width > 0 ? min_size(gap, height - icon_height) : 0;
        label_height = min_size(label_height, height - icon_height - gap);
        icon_y = (height - icon_height - gap - label_height) / 2;
        label_x = (width - label_width) / 2;
        label_y = icon_y + icon_height + gap;
        pill_width = min_size(inner, m3_dp(d, 64));
        int32_t center = icon_height > 0 ? icon_y + icon_height / 2 : height / 2;
        pill_y = min_size(nonnegative(center - pill_height / 2), height - pill_height);
    }

    int32_t pill_x = (width - pill_width) / 2;
    slot->indicator_x = left + pill_x;
    slot->indicator_y = pill_y;
    slot->indicator_width = pill_width;
    lv_obj_set_pos(slot->root, left, 0);
    lv_obj_set_size(slot->root, width, height);
    lv_obj_set_pos(slot->wash, pill_x, pill_y);
    lv_obj_set_size(slot->wash, pill_width, pill_height);
    lv_obj_set_pos(slot->icon, icon_x, icon_y);
    lv_obj_set_size(slot->icon, icon_width, icon_height);
    lv_obj_set_hidden(slot->icon, icon_width == 0 || icon_height == 0);
    lv_obj_set_pos(slot->glyph, icon_x, icon_y);
    lv_obj_set_size(slot->glyph, icon_width, icon_height);
    lv_obj_set_pos(slot->label, label_x, label_y);
    lv_obj_set_size(slot->label, label_width, label_height);
    lv_obj_set_hidden(slot->label, label_width == 0 || label_height == 0);
}

static void layout_bar(m3_tpl_navigation_bar_state_t *state, bool animate) {
    int32_t width = lv_obj_get_content_width(state->root);
    int32_t height = bar_height(state);
    int32_t count = (int32_t)state->cfg.count;
    lv_obj_set_height(state->indicator, min_size(m3_dp(state->ctx->density, 32), height));
    for (int32_t index = 0; index < count; ++index) {
        int32_t left = (int32_t)((int64_t)width * index / count);
        int32_t right = (int32_t)((int64_t)width * (index + 1) / count);
        layout_slot(state, (unsigned)index, left, right - left, height);
    }
    target_indicator(state, animate);
}

static void slot_event(lv_event_t *event) {
    lv_event_code_t code = lv_event_get_code(event);
    switch (code) {
    case LV_EVENT_PRESSED:
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
    case LV_EVENT_CLICKED:
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
    case LV_EVENT_HOVER_OVER:
    case LV_EVENT_HOVER_LEAVE:
        break;
    default:
        return;
    }

    lv_obj_t *obj = lv_event_get_current_target(event);
    m3_tpl_navigation_bar_state_t *state = lv_obj_get_user_data(lv_obj_get_parent(obj));
    if (state == NULL) {
        return;
    }
    unsigned index = 0;
    while (index < state->cfg.count && state->slots[index].root != obj) {
        ++index;
    }
    if (index == state->cfg.count || state->cfg.items[index].disabled) {
        return;
    }
    m3_tpl_navigation_bar_slot_t *slot = &state->slots[index];
    if (code == LV_EVENT_CLICKED) {
        int previous = state->cfg.selected;
        state->cfg.selected = (int)index;
        target_indicator(state, true);
        if (previous != M3_NAVIGATION_BAR_NO_SELECTION) {
            style_slot(state, (unsigned)previous);
        }
        style_slot(state, index);
        if (state->cfg.activate != NULL) {
            state->cfg.activate(state->cfg.user, index);
        }
        return;
    }

    if (code == LV_EVENT_PRESSED) {
        slot->pressed = true;
        m3_ripple_press(&slot->ripple, lv_tick_get());
        wake_clock(state);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        slot->pressed = false;
        m3_ripple_release(&slot->ripple, lv_tick_get());
        wake_clock(state);
    } else if (code == LV_EVENT_FOCUSED || code == LV_EVENT_DEFOCUSED) {
        slot->focused = code == LV_EVENT_FOCUSED;
    } else {
        slot->hover = code == LV_EVENT_HOVER_OVER;
    }
    style_slot(state, index);
}

static void root_event(lv_event_t *event) {
    m3_tpl_navigation_bar_state_t *state = lv_event_get_user_data(event);
    if (lv_event_get_code(event) == LV_EVENT_DELETE) {
        lv_obj_set_user_data(state->root, NULL);
        lv_timer_delete(state->clock);
        state->clock = NULL;
        state->root = NULL;
        state->indicator = NULL;
        state->ticking = false;
    } else {
        layout_bar(state, false);
    }
}

static lv_obj_t *slot_label(lv_obj_t *parent, m3_density_t density, m3_type_role_t role) {
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_clickable(label, false);
    lv_obj_set_click_focusable(label, false);
    lv_obj_set_style_pad_all(label, 0, 0);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    m3_type_apply(label, density, role, false);
    return label;
}

lv_obj_t *m3_tpl_navigation_bar_create(lv_obj_t *parent, const m3_context_t *ctx,
                                       m3_tpl_navigation_bar_state_t *state,
                                       const m3_tpl_navigation_bar_cfg_t *cfg) {
    *state = (m3_tpl_navigation_bar_state_t){.ctx = ctx};
    state->root = plain_box(parent);
    lv_obj_set_user_data(state->root, state);
    lv_obj_set_width(state->root, lv_pct(100));
    lv_obj_set_style_bg_color(state->root, ctx->colors.surface_container, 0);
    lv_obj_set_style_bg_opa(state->root, LV_OPA_COVER, 0);

    state->indicator = plain_box(state->root);
    lv_obj_set_style_radius(state->indicator, m3_dp(ctx->density, 16), 0);
    lv_obj_set_style_bg_color(state->indicator, ctx->colors.secondary_container, 0);
    lv_obj_set_style_bg_opa(state->indicator, LV_OPA_COVER, 0);
    lv_obj_set_hidden(state->indicator, true);
    for (unsigned index = 0; index < M3_NAVIGATION_BAR_MAX_ITEMS; ++index) {
        m3_tpl_navigation_bar_slot_t *slot = &state->slots[index];
        slot->root = plain_box(state->root);
        slot->wash = plain_box(slot->root);
        lv_obj_set_style_radius(slot->wash, m3_dp(ctx->density, 16), 0);
        lv_obj_set_style_clip_corner(slot->wash, true, 0);
        m3_ripple_init(&slot->ripple, slot->wash);
        lv_obj_set_clickable(slot->ripple.dot, false);
        slot->icon = slot_label(slot->root, ctx->density, M3_TITLE_LARGE);
        slot->glyph = lv_image_create(slot->root);
        lv_obj_set_clickable(slot->glyph, false);
        lv_obj_set_click_focusable(slot->glyph, false);
        lv_obj_set_scrollable(slot->glyph, false);
        lv_obj_set_hidden(slot->glyph, true);
        slot->label = slot_label(slot->root, ctx->density, M3_LABEL_MEDIUM);
        lv_obj_add_event_cb(slot->root, slot_event, LV_EVENT_ALL, NULL);
        lv_obj_set_hidden(slot->root, true);
        lv_group_t *group = lv_group_get_default();
        if (group != NULL) {
            lv_group_add_obj(group, slot->root);
        }
    }
    state->clock = lv_timer_create(on_tick, 16, state);
    lv_timer_pause(state->clock);
    lv_obj_add_event_cb(state->root, root_event, LV_EVENT_DELETE, state);
    lv_obj_add_event_cb(state->root, root_event, LV_EVENT_SIZE_CHANGED, state);
    m3_tpl_navigation_bar_sync(state, cfg);
    return state->root;
}

void m3_tpl_navigation_bar_sync(m3_tpl_navigation_bar_state_t *state,
                                const m3_tpl_navigation_bar_cfg_t *cfg) {
    if (state->root == NULL) {
        return;
    }
    state->cfg = *cfg;
    if (state->cfg.count > M3_NAVIGATION_BAR_MAX_ITEMS) {
        state->cfg.count = M3_NAVIGATION_BAR_MAX_ITEMS;
    }
    if (state->cfg.selected < 0 || (unsigned)state->cfg.selected >= state->cfg.count) {
        state->cfg.selected = M3_NAVIGATION_BAR_NO_SELECTION;
    }
    lv_obj_set_height(state->root, bar_height(state));
    for (unsigned index = 0; index < M3_NAVIGATION_BAR_MAX_ITEMS; ++index) {
        m3_tpl_navigation_bar_slot_t *slot = &state->slots[index];
        const m3_tpl_navigation_bar_item_t *item = &state->cfg.items[index];
        bool visible = index < state->cfg.count;
        bool enabled = visible && !item->disabled;
        lv_obj_set_hidden(slot->root, !visible);
        lv_obj_set_clickable(slot->root, enabled);
        lv_obj_set_click_focusable(slot->root, enabled);
        if (enabled) {
            lv_obj_remove_state(slot->root, LV_STATE_DISABLED);
            slot->focused = lv_obj_has_state(slot->root, LV_STATE_FOCUSED);
        } else {
            lv_obj_add_state(slot->root, LV_STATE_DISABLED);
            slot->pressed = false;
            slot->hover = false;
            slot->focused = false;
            slot->ripple.active = false;
            slot->ripple.lifting = false;
            lv_obj_set_hidden(slot->ripple.dot, true);
        }
        if (visible) {
            slot->has_symbol = icon_symbol(item->icon, &slot->symbol);
            lv_label_set_text(slot->icon,
                              item->icon != NULL && !slot->has_symbol ? item->icon : "");
            lv_label_set_text(slot->label, item->label != NULL ? item->label : "");
            lv_obj_set_hidden(slot->glyph, !slot->has_symbol);
            style_slot(state, index);
        }
    }
    layout_bar(state, true);
}

void m3_tpl_navigation_bar_destroy(m3_tpl_navigation_bar_state_t *state) {
    if (state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

static void demo_delete(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

void m3_tpl_navigation_bar_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    m3_tpl_navigation_bar_cfg_t cfg = {
        .items = {{"Home", "home", false},
                  {"Inbox", "mail", false},
                  {"Saved", "bookmark", false},
                  {"Settings", "settings", true},
                  {"Files", "folder", false}},
        .count = 5,
        .selected = 0,
        .tall = true,
        .show_labels = true,
    };
    for (unsigned row = 0; row < 3; ++row) {
        cfg.horizontal = row == 1;
        cfg.tall = row == 0;
        cfg.show_labels = row != 2;
        cfg.count = cfg.horizontal ? 3U : 5U;
        cfg.selected = 0;
        m3_tpl_navigation_bar_state_t *state = lv_malloc(sizeof(*state));
        if (state != NULL) {
            lv_obj_t *bar = m3_tpl_navigation_bar_create(stage, ctx, state, &cfg);
            if (bar != NULL) {
                if (row == 2) {
                    lv_display_t *display = lv_obj_get_display(stage);
                    if (display != NULL) {
                        lv_obj_set_width(bar, lv_display_get_horizontal_resolution(display));
                    }
                }
                lv_obj_add_event_cb(bar, demo_delete, LV_EVENT_DELETE, state);
            } else {
                lv_free(state);
            }
        }
    }
}

#include "m3_tpl_navigation_rail.h"

#include <math.h>
#include <string.h>

typedef enum { RAIL_TOGGLE, RAIL_FAB, RAIL_DESTINATION } rail_control_kind_t;

typedef struct m3_navigation_rail_control {
    struct m3_navigation_rail_control *next;
    m3_tpl_navigation_rail_state_t *rail;
    lv_obj_t *hit, *indicator, *icon, *glyph, *label;
    m3_ripple_t ripple;
    m3_material_symbol_t symbol;
    rail_control_kind_t kind;
    size_t index;
    bool hover, has_symbol;
} rail_control_t;

static bool icon_symbol(const char *icon, m3_material_symbol_t *symbol) {
    if (!icon)
        return false;
    if (strcmp(icon, "home") == 0 || strcmp(icon, LV_SYMBOL_HOME) == 0)
        *symbol = M3_MATERIAL_SYMBOL_HOME;
    else if (strcmp(icon, "folder") == 0 || strcmp(icon, LV_SYMBOL_DIRECTORY) == 0)
        *symbol = M3_MATERIAL_SYMBOL_FOLDER;
    else if (strcmp(icon, "settings") == 0 || strcmp(icon, LV_SYMBOL_SETTINGS) == 0)
        *symbol = M3_MATERIAL_SYMBOL_SETTINGS;
    else if (strcmp(icon, "list") == 0 || strcmp(icon, LV_SYMBOL_LIST) == 0)
        *symbol = M3_MATERIAL_SYMBOL_LIST;
    else if (strcmp(icon, "menu") == 0)
        *symbol = M3_MATERIAL_SYMBOL_MENU;
    else if (strcmp(icon, "close") == 0 || strcmp(icon, LV_SYMBOL_CLOSE) == 0)
        *symbol = M3_MATERIAL_SYMBOL_CLOSE;
    else if (strcmp(icon, "add") == 0 || strcmp(icon, "plus") == 0 ||
             strcmp(icon, LV_SYMBOL_PLUS) == 0)
        *symbol = M3_MATERIAL_SYMBOL_ADD;
    else if (strcmp(icon, "archive") == 0 || strcmp(icon, LV_SYMBOL_FILE) == 0)
        *symbol = M3_MATERIAL_SYMBOL_ARCHIVE;
    else if (strcmp(icon, "mail") == 0 || strcmp(icon, LV_SYMBOL_ENVELOPE) == 0)
        *symbol = M3_MATERIAL_SYMBOL_MAIL;
    else if (strcmp(icon, "bookmark") == 0 || strcmp(icon, LV_SYMBOL_SAVE) == 0)
        *symbol = M3_MATERIAL_SYMBOL_BOOKMARK;
    else
        return false;
    return true;
}

static float collapsed_width(const m3_tpl_navigation_rail_cfg_t *cfg) {
    return cfg->narrow ? 80.0f : 96.0f;
}

static float target_width(const m3_tpl_navigation_rail_cfg_t *cfg) {
    if (!cfg->expanded) {
        return collapsed_width(cfg);
    }
    const float width = cfg->expanded_width_dp;
    return fminf(360.0f, fmaxf(220.0f, width == 0.0f ? 256.0f : width));
}

static float linear_channel(uint8_t value) {
    const float channel = (float)value / 255.0f;
    return channel <= 0.04045f ? channel / 12.92f : powf((channel + 0.055f) / 1.055f, 2.4f);
}

static float luminance(lv_color_t color) {
    return 0.2126f * linear_channel(color.red) + 0.7152f * linear_channel(color.green) +
           0.0722f * linear_channel(color.blue);
}

static float contrast(float foreground, float background) {
    return (fmaxf(foreground, background) + 0.05f) / (fminf(foreground, background) + 0.05f);
}

static lv_color_t label_ink(const m3_colors_t *colors, lv_color_t preferred,
                            lv_color_t background) {
    const float base = luminance(background);
    float best_ratio = contrast(luminance(preferred), base);
    if (best_ratio >= 4.5f) {
        return preferred;
    }
    const lv_color_t alternatives[] = {colors->on_surface, colors->inverse_on_surface,
                                       colors->inverse_surface, colors->surface,
                                       colors->on_primary};
    for (size_t i = 0; i < sizeof alternatives / sizeof alternatives[0]; ++i) {
        const float ratio = contrast(luminance(alternatives[i]), base);
        if (ratio > best_ratio) {
            preferred = alternatives[i];
            best_ratio = ratio;
        }
    }
    return preferred;
}

static void style_control(rail_control_t *control) {
    const m3_tpl_navigation_rail_state_t *rail = control->rail;
    const m3_colors_t *colors = &rail->ctx->colors;
    const bool fab = control->kind == RAIL_FAB;
    const bool destination = control->kind == RAIL_DESTINATION;
    const bool selected = destination && control->index == rail->cfg.selected;
    const bool disabled = destination && control->index < rail->cfg.item_count &&
                          rail->cfg.items[control->index].disabled;
    const bool filled = fab || (selected && rail->wide);
    const lv_color_t base = fab      ? colors->primary_container
                            : filled ? colors->secondary_container
                                     : colors->surface_container;
    lv_color_t label;
    if (fab) {
        label = colors->on_primary_container;
    } else if (filled) {
        label = colors->on_secondary_container;
    } else if (destination && !selected) {
        label = colors->on_surface_variant;
    } else {
        label = colors->on_surface;
    }
    const lv_color_t icon_base = selected ? colors->secondary_container : base;
    lv_color_t icon;
    if (fab) {
        icon = colors->on_primary_container;
    } else if (selected) {
        icon = colors->on_secondary_container;
    } else {
        icon = colors->on_surface_variant;
    }
    lv_opa_t content = disabled ? (lv_opa_t)M3_DISABLED_CONTENT : LV_OPA_COVER;
    if (disabled) {
        label = colors->on_surface;
        icon = colors->on_surface;
    }

    lv_obj_set_style_bg_color(control->hit, base, 0);
    lv_obj_set_style_bg_opa(control->hit, filled ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    const lv_color_t hover = lv_color_mix(icon, icon_base, m3_state_alpha(M3_HOVER));
    lv_obj_set_style_bg_color(control->indicator, control->hover ? hover : icon_base, 0);
    lv_obj_set_style_bg_opa(
        control->indicator,
        control->hover || (selected && !rail->wide) ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_text_color(control->icon, icon, 0);
    lv_obj_set_style_text_color(control->label, label_ink(colors, label, base), 0);
    lv_obj_set_style_opa(control->icon, content, 0);
    lv_obj_set_style_opa(control->label, content, 0);
    if (control->has_symbol) {
        m3_material_symbol_t symbol = control->symbol;
        if (selected && !disabled && symbol == M3_MATERIAL_SYMBOL_HOME) {
            symbol = M3_MATERIAL_SYMBOL_HOME_FILLED;
        } else if (selected && !disabled && symbol == M3_MATERIAL_SYMBOL_STAR) {
            symbol = M3_MATERIAL_SYMBOL_STAR_FILLED;
        }
        (void)m3_material_symbol_apply(control->glyph, symbol, rail->ctx->density, icon);
        lv_obj_set_style_opa(control->glyph, content, 0);
    }
}

static void place_control(rail_control_t *control, int32_t available) {
    const m3_tpl_navigation_rail_state_t *rail = control->rail;
    const m3_density_t d = rail->ctx->density;
    const bool fab = control->kind == RAIL_FAB;
    const bool toggle = control->kind == RAIL_TOGGLE;
    const bool has_label = control->kind == RAIL_DESTINATION ||
                           (rail->wide && (fab ? rail->cfg.fab_label : rail->cfg.header));
    const bool inline_label = rail->wide && has_label;
    const bool stacked = has_label && !rail->wide;
    const int32_t width = fab && !inline_label ? m3_dp(d, 56.0f) : available;
    const int32_t label_height =
        lv_font_get_line_height(lv_obj_get_style_text_font(control->label, LV_PART_MAIN));
    int32_t height = m3_dp(d, toggle ? 44.0f : stacked ? 64.0f : 56.0f);
    const int32_t label_top = m3_dp(d, 42.0f);
    const int32_t min_height = label_height + (stacked ? label_top : 0) + m3_dp(d, 4.0f);
    if (has_label && height < min_height) {
        height = min_height;
    }

    lv_obj_set_size(control->hit, width, height);
    lv_obj_set_style_radius(control->hit, m3_dp(d, fab ? 16.0f : 28.0f), 0);
    lv_obj_set_size(control->indicator, m3_dp(d, inline_label ? 40.0f : 56.0f), m3_dp(d, 32.0f));
    if (inline_label) {
        lv_obj_align(control->indicator, LV_ALIGN_LEFT_MID, m3_dp(d, 4.0f), 0);
    } else if (stacked) {
        lv_obj_align(control->indicator, LV_ALIGN_TOP_MID, 0, m3_dp(d, 4.0f));
    } else {
        lv_obj_center(control->indicator);
    }

    lv_obj_set_hidden(control->label, !has_label);
    if (has_label) {
        const int32_t label_left = m3_dp(d, 52.0f);
        const int32_t label_width = inline_label ? width - label_left - m3_dp(d, 12.0f) : width;
        lv_obj_set_size(control->label, label_width, label_height);
        lv_obj_set_style_text_align(control->label,
                                    inline_label ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_CENTER, 0);
        if (inline_label) {
            lv_obj_align(control->label, LV_ALIGN_LEFT_MID, label_left, 0);
        } else {
            lv_obj_align(control->label, LV_ALIGN_TOP_MID, 0, label_top);
        }
    }
}

static void layout_rail(m3_tpl_navigation_rail_state_t *rail, bool refresh_style) {
    const m3_density_t d = rail->ctx->density;
    const float position = fminf(360.0f, fmaxf(80.0f, rail->width.position));
    const bool wide = position >= 148.0f;
    const bool overlay =
        rail->cfg.modal && (rail->cfg.expanded || position > collapsed_width(&rail->cfg) + 0.1f);
    const int32_t width = m3_dp(d, position);
    const int32_t inset = m3_dp(d, wide ? 12.0f : 4.0f);
    refresh_style = refresh_style || wide != rail->wide;
    rail->wide = wide;

    if (overlay != rail->overlay) {
        rail->overlay = overlay;
        lv_obj_set_floating(rail->root, overlay);
        lv_obj_set_hidden(rail->scrim, !overlay);
        if (overlay) {
            lv_obj_align(rail->root, LV_ALIGN_TOP_LEFT, 0, 0);
            lv_obj_move_to_index(rail->root, -1);
        }
    }
    lv_obj_set_width(rail->root, overlay ? lv_pct(100) : width);
    lv_obj_set_width(rail->panel, width);
    for (rail_control_t *control = rail->controls; control; control = control->next) {
        // Collapsed destinations can use the full rail width for their stacked labels.
        const int32_t available =
            !wide && control->kind == RAIL_DESTINATION ? width : width - 2 * inset;
        place_control(control, available);
        if (refresh_style) {
            style_control(control);
        }
    }
}

static bool width_moving(const m3_tpl_navigation_rail_state_t *rail) {
    return fabsf(rail->width.position - rail->width.target) > 0.01f ||
           fabsf(rail->width.velocity) > 0.05f;
}

static void rail_resized(lv_event_t *event) {
    m3_tpl_navigation_rail_state_t *rail = lv_event_get_user_data(event);
    if (rail == NULL || rail->relayouting || rail->root == NULL || rail->panel == NULL ||
        rail->ctx == NULL) {
        return;
    }
    rail->relayouting = true;
    layout_rail(rail, false);
    rail->relayouting = false;
}

static void rail_tick(lv_timer_t *timer) {
    m3_tpl_navigation_rail_state_t *rail = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    if (width_moving(rail)) {
        const float elapsed = fminf((float)(now - rail->last_tick) / 1000.0f, 0.05f);
        m3_spring_step(&rail->width, elapsed);
        if (!width_moving(rail)) {
            rail->width.position = rail->width.target;
            rail->width.velocity = 0.0f;
        }
        layout_rail(rail, false);
    }
    rail->last_tick = now;

    bool animating = width_moving(rail);
    for (rail_control_t *control = rail->controls; control; control = control->next) {
        const lv_color_t ink = lv_obj_get_style_text_color(control->icon, LV_PART_MAIN);
        if (m3_ripple_tick(&control->ripple, now, ink, rail->ctx->motion == M3_REDUCED)) {
            animating = true;
        }
    }
    if (!animating) {
        lv_timer_pause(timer);
        rail->clock_running = false;
    }
}

static void wake_clock(m3_tpl_navigation_rail_state_t *rail) {
    if (!rail->clock_running) {
        rail->last_tick = lv_tick_get();
        rail->clock_running = true;
        lv_timer_resume(rail->clock);
    }
}

static void set_expanded(m3_tpl_navigation_rail_state_t *rail, bool expanded) {
    m3_tpl_navigation_rail_cfg_t cfg = rail->cfg;
    if (cfg.expanded != expanded) {
        cfg.expanded = expanded;
        m3_tpl_navigation_rail_sync(rail, &cfg);
        if (cfg.expanded_changed) {
            cfg.expanded_changed(expanded, cfg.user);
        }
    }
}

static bool control_available(const rail_control_t *control) {
    return !lv_obj_is_hidden(control->hit) && !lv_obj_has_state(control->hit, LV_STATE_DISABLED);
}

static void move_focus(rail_control_t *current, bool forward) {
    rail_control_t *first = NULL;
    rail_control_t *last = NULL;
    rail_control_t *previous = NULL;
    rail_control_t *next = NULL;
    bool passed = false;
    for (rail_control_t *control = current->rail->controls; control; control = control->next) {
        if (control == current) {
            previous = last;
            passed = true;
        } else if (control_available(control)) {
            if (!first) {
                first = control;
            }
            if (passed && !next) {
                next = control;
            }
            last = control;
        }
    }
    rail_control_t *target = forward ? (next ? next : first) : (previous ? previous : last);
    if (target) {
        lv_group_focus_obj(target->hit);
    }
}

static void activate_control(rail_control_t *control) {
    m3_tpl_navigation_rail_state_t *rail = control->rail;
    m3_tpl_navigation_rail_cfg_t cfg = rail->cfg;

    if (control->kind == RAIL_TOGGLE) {
        set_expanded(rail, !cfg.expanded);
    } else if (control->kind == RAIL_FAB) {
        if (cfg.fab_activate) {
            cfg.fab_activate(cfg.user);
        }
    } else {
        const size_t index = control->index;
        cfg.selected = index;
        m3_tpl_navigation_rail_sync(rail, &cfg);
        if (cfg.activate) {
            cfg.activate(index, cfg.user);
        }
    }
}

static void control_event(lv_event_t *event) {
    rail_control_t *control = lv_event_get_user_data(event);
    m3_tpl_navigation_rail_state_t *rail = control->rail;
    const lv_event_code_t code = lv_event_get_code(event);

    switch (code) {
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        m3_focus_ring(control->hit, rail->ctx->density, rail->ctx->colors.primary,
                      code == LV_EVENT_FOCUSED);
        if (code == LV_EVENT_FOCUSED && control->kind == RAIL_DESTINATION) {
            lv_obj_scroll_to_view(control->hit, LV_ANIM_OFF);
        }
        break;
    case LV_EVENT_HOVER_OVER:
    case LV_EVENT_HOVER_LEAVE:
        control->hover = code == LV_EVENT_HOVER_OVER && control_available(control);
        style_control(control);
        break;
    case LV_EVENT_PRESSED:
        if (control_available(control)) {
            m3_ripple_press(&control->ripple, lv_tick_get());
            wake_clock(rail);
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        m3_ripple_release(&control->ripple, lv_tick_get());
        break;
    case LV_EVENT_CLICKED:
        if (control_available(control)) {
            activate_control(control);
        }
        break;
    case LV_EVENT_KEY: {
        const uint32_t key = lv_event_get_key(event);
        if (key == LV_KEY_UP || key == LV_KEY_DOWN) {
            move_focus(control, key == LV_KEY_DOWN);
        } else if (key == LV_KEY_ESC) {
            set_expanded(rail, false);
        }
        break;
    }
    default:
        break;
    }
}

static lv_obj_t *rail_box(lv_obj_t *parent) {
    lv_obj_t *box = m3_box(parent);
    lv_obj_set_scrollable(box, false);
    lv_obj_set_clickable(box, false);
    lv_obj_set_click_focusable(box, false);
    lv_obj_set_style_pad_all(box, 0, 0);
    lv_obj_set_style_border_width(box, 0, 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, 0);
    return box;
}

static rail_control_t *create_control(m3_tpl_navigation_rail_state_t *rail, lv_obj_t *parent,
                                      rail_control_kind_t kind, size_t index) {
    rail_control_t *control = lv_malloc(sizeof *control);
    if (!control) {
        return NULL;
    }
    *control = (rail_control_t){.rail = rail, .kind = kind, .index = index};
    const m3_density_t d = rail->ctx->density;
    control->hit = rail_box(parent);
    control->indicator = rail_box(control->hit);
    lv_obj_set_style_radius(control->indicator, m3_dp(d, 16.0f), 0);
    lv_obj_set_style_clip_corner(control->indicator, true, 0);
    lv_obj_set_overflow_visible(control->hit, true);
    m3_ripple_init(&control->ripple, control->indicator);

    control->icon = lv_label_create(control->indicator);
    m3_type_apply(control->icon, d, M3_HEADLINE_SMALL, false);
    lv_obj_center(control->icon);
    control->glyph = lv_image_create(control->indicator);
    lv_obj_set_clickable(control->glyph, false);
    lv_obj_set_click_focusable(control->glyph, false);
    lv_obj_set_scrollable(control->glyph, false);
    lv_obj_center(control->glyph);
    lv_obj_set_hidden(control->glyph, true);

    control->label = lv_label_create(control->hit);
    m3_type_role_t role = kind == RAIL_FAB      ? M3_LABEL_LARGE
                          : kind == RAIL_TOGGLE ? M3_TITLE_MEDIUM
                                                : M3_LABEL_MEDIUM;
    m3_type_apply(control->label, d, role, false);
    lv_label_set_long_mode(control->label, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_add_event_cb(control->hit, control_event, LV_EVENT_ALL, control);
    return control;
}

static void configure_control(rail_control_t *control, const char *label, const char *icon,
                              bool disabled, lv_group_t *group) {
    lv_label_set_text(control->label, label ? label : "");
    control->has_symbol = icon_symbol(icon, &control->symbol);
    lv_label_set_text(control->icon, icon && !control->has_symbol ? icon : "");
    lv_obj_set_hidden(control->icon, control->has_symbol);
    lv_obj_set_hidden(control->glyph, !control->has_symbol);
    lv_obj_set_clickable(control->hit, !disabled);
    lv_obj_set_click_focusable(control->hit, !disabled);
    if (disabled) {
        lv_obj_add_state(control->hit, LV_STATE_DISABLED);
        control->hover = false;
    } else {
        lv_obj_remove_state(control->hit, LV_STATE_DISABLED);
    }
    if (lv_obj_get_group(control->hit) != group) {
        if (group) {
            lv_group_add_obj(group, control->hit);
        } else {
            lv_group_remove_obj(control->hit);
        }
    }
}

static void remove_controls(rail_control_t *control, bool delete_objects) {
    while (control) {
        rail_control_t *next = control->next;
        lv_obj_remove_event_cb(control->hit, control_event);
        if (delete_objects) {
            lv_obj_delete(control->hit);
        }
        lv_free(control);
        control = next;
    }
}

static void root_deleted(lv_event_t *event) {
    m3_tpl_navigation_rail_state_t *rail = lv_event_get_user_data(event);
    if (rail->size_event != NULL && rail->root != NULL) {
        lv_obj_remove_event_dsc(rail->root, rail->size_event);
    }
    if (rail->clock) {
        lv_timer_delete(rail->clock);
    }
    remove_controls(rail->controls, false);
    *rail = (m3_tpl_navigation_rail_state_t){0};
}

static void dismiss_modal(lv_event_t *event) {
    m3_tpl_navigation_rail_state_t *rail = lv_event_get_user_data(event);
    set_expanded(rail, false);
}

lv_obj_t *m3_tpl_navigation_rail_create(lv_obj_t *parent, const m3_context_t *ctx,
                                        m3_tpl_navigation_rail_state_t *state,
                                        const m3_tpl_navigation_rail_cfg_t *cfg) {
    *state = (m3_tpl_navigation_rail_state_t){.ctx = ctx};
    state->root = rail_box(parent);
    lv_obj_set_height(state->root, lv_pct(100));
    lv_obj_add_event_cb(state->root, root_deleted, LV_EVENT_DELETE, state);

    state->scrim = rail_box(state->root);
    lv_obj_set_size(state->scrim, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(state->scrim, ctx->colors.scrim, 0);
    lv_obj_set_style_bg_opa(state->scrim, LV_OPA_40, 0);
    lv_obj_set_clickable(state->scrim, true);
    lv_obj_set_hidden(state->scrim, true);
    lv_obj_add_event_cb(state->scrim, dismiss_modal, LV_EVENT_CLICKED, state);

    state->panel = rail_box(state->root);
    lv_obj_set_height(state->panel, lv_pct(100));
    lv_obj_set_style_bg_color(state->panel, ctx->colors.surface_container, 0);
    lv_obj_set_style_bg_opa(state->panel, LV_OPA_COVER, 0);
    lv_obj_set_clickable(state->panel, true);
    lv_obj_set_scrollable(state->panel, true);
    lv_obj_set_scroll_dir(state->panel, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(state->panel, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(state->panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(state->panel, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    rail_control_t *toggle = create_control(state, state->panel, RAIL_TOGGLE, 0);
    state->controls = toggle;
    if (toggle) {
        toggle->next = create_control(state, state->panel, RAIL_FAB, 0);
    }
    state->clock = lv_timer_create(rail_tick, 16, state);
    if (!toggle || !toggle->next || !state->clock) {
        m3_tpl_navigation_rail_destroy(state);
        return NULL;
    }
    lv_timer_pause(state->clock);

    state->destinations = rail_box(state->panel);
    lv_obj_set_size(state->destinations, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_row(state->destinations, m3_dp(ctx->density, 4.0f), 0);
    lv_obj_set_flex_flow(state->destinations, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(state->destinations, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    state->width.position = target_width(cfg);
    m3_tpl_navigation_rail_sync(state, cfg);
    state->size_event =
        lv_obj_add_event_cb(state->root, rail_resized, LV_EVENT_SIZE_CHANGED, state);
    if (state->size_event == NULL) {
        m3_tpl_navigation_rail_destroy(state);
        return NULL;
    }
    return state->root;
}

void m3_tpl_navigation_rail_sync(m3_tpl_navigation_rail_state_t *state,
                                 const m3_tpl_navigation_rail_cfg_t *cfg) {
    if (!state->root) {
        return;
    }
    state->cfg = *cfg;
    cfg = &state->cfg;
    lv_group_t *group = cfg->group ? cfg->group : lv_group_get_default();
    rail_control_t *toggle = state->controls;
    rail_control_t *fab = toggle->next;
    configure_control(toggle, cfg->header, cfg->expanded ? "close" : "menu", false, group);

    const bool has_fab = cfg->fab_label || cfg->fab_icon || cfg->fab_activate;
    lv_obj_set_hidden(fab->hit, !has_fab);
    configure_control(fab, cfg->fab_label, cfg->fab_icon ? cfg->fab_icon : "add", !has_fab, group);

    rail_control_t **link = &fab->next;
    const size_t count = cfg->items ? cfg->item_count : 0;
    for (size_t index = 0; index < count; ++index) {
        if (!*link) {
            *link = create_control(state, state->destinations, RAIL_DESTINATION, index);
            if (!*link) {
                break;
            }
        }
        const m3_navigation_rail_item_t *item = &cfg->items[index];
        configure_control(*link, item->label, item->icon, item->disabled, group);
        link = &(*link)->next;
    }
    rail_control_t *removed = *link;
    *link = NULL;
    remove_controls(removed, true);

    const float target = target_width(cfg);
    if (state->width.target != target) {
        m3_spring_target(&state->width, target, state->ctx->motion, M3_DEFAULT_SPATIAL);
    }
    if (state->ctx->motion == M3_REDUCED) {
        state->width.position = target;
        state->width.velocity = 0.0f;
    }
    layout_rail(state, true);
    if (width_moving(state)) {
        wake_clock(state);
    }
}

void m3_tpl_navigation_rail_destroy(m3_tpl_navigation_rail_state_t *state) {
    if (state->root) {
        lv_obj_delete(state->root);
    }
}

static void free_demo_rail(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void demo_rail(lv_obj_t *stage, const m3_context_t *ctx,
                      const m3_tpl_navigation_rail_cfg_t *cfg) {
    m3_tpl_navigation_rail_state_t *state = lv_malloc(sizeof *state);
    if (state) {
        lv_obj_t *root = m3_tpl_navigation_rail_create(stage, ctx, state, cfg);
        if (root) {
            lv_obj_add_event_cb(root, free_demo_rail, LV_EVENT_DELETE, state);
        } else {
            lv_free(state);
        }
    }
}

void m3_tpl_navigation_rail_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const m3_navigation_rail_item_t items[] = {
        {.label = "Overview", .icon = "home"},
        {.label = "Print jobs", .icon = "folder"},
        {.label = "Settings", .icon = "settings"},
    };
    const m3_density_t d = ctx->density;
    lv_obj_t *examples = rail_box(stage);
    lv_obj_set_size(examples, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(examples, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(examples, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(examples, m3_dp(d, 12.0f), 0);
    lv_obj_set_style_pad_row(examples, m3_dp(d, 12.0f), 0);

    lv_obj_t *compact = rail_box(examples);
    lv_obj_set_size(compact, m3_dp(d, 80.0f), m3_dp(d, 276.0f));
    m3_tpl_navigation_rail_cfg_t cfg = {
        .items = items,
        .item_count = sizeof items / sizeof items[0],
        .selected = 0,
        .header = "Workspace",
        .narrow = true,
    };
    demo_rail(compact, ctx, &cfg);

    lv_obj_t *permanent = rail_box(examples);
    lv_obj_set_size(permanent, m3_dp(d, 224.0f), m3_dp(d, 276.0f));
    cfg.selected = 1;
    cfg.fab_label = "New job";
    cfg.narrow = false;
    cfg.expanded = true;
    cfg.expanded_width_dp = 224.0f;
    demo_rail(permanent, ctx, &cfg);

    lv_obj_t *modal = rail_box(examples);
    lv_obj_set_size(modal, m3_dp(d, 164.0f), m3_dp(d, 276.0f));
    lv_obj_set_style_bg_color(modal, ctx->colors.surface_container_high, 0);
    lv_obj_set_style_bg_opa(modal, LV_OPA_COVER, 0);
    lv_obj_t *content = lv_label_create(modal);
    lv_label_set_text(content, "Modal");
    m3_type_apply(content, d, M3_TITLE_MEDIUM, false);
    lv_obj_set_style_text_color(content, ctx->colors.on_surface, 0);
    lv_obj_set_width(content, m3_dp(d, 72.0f));
    lv_label_set_long_mode(content, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(content, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(content, LV_ALIGN_TOP_RIGHT, -m3_dp(d, 12.0f), m3_dp(d, 16.0f));
    cfg.modal = true;
    cfg.selected = 2;
    cfg.expanded = false;
    cfg.expanded_width_dp = 220.0f;
    cfg.fab_label = NULL;
    cfg.fab_icon = NULL;
    cfg.narrow = true;
    demo_rail(modal, ctx, &cfg);
}

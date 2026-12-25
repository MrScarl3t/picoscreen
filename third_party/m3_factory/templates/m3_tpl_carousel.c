#include "m3_tpl_carousel.h"

#include <math.h>

struct m3_carousel_item {
    lv_obj_t *box, *label;
    m3_ripple_t ripple;
};

static double bounded_position(const m3_tpl_carousel_state_t *state, float position) {
    const double last = state->cfg.count > 0 ? (double)(state->cfg.count - 1) : 0.0;
    if (isnan(position) || position <= 0.0f)
        return 0.0;
    return fmin((double)position, last);
}

static int32_t width_at(const m3_tpl_carousel_state_t *state, double position, uint32_t index) {
    const double distance = fabs((double)index - position);
    if (state->cfg.variant == M3_CAROUSEL_UNCONTAINED)
        return state->item_width;
    if (state->cfg.variant == M3_CAROUSEL_HERO) {
        const float amount = (float)fmin(distance, 1.0);
        return (int32_t)lroundf(
            m3_lerp((float)state->item_width, (float)state->item_width * 0.72f, amount));
    }

    const float large = (float)state->item_width;
    const float small = (float)state->small_width;
    const float medium = m3_lerp(small, large, 0.45f);
    if (distance < 1.0)
        return (int32_t)lroundf(m3_lerp(large, medium, (float)distance));
    return (int32_t)lroundf(m3_lerp(medium, small, (float)fmin(distance - 1.0, 1.0)));
}

static bool light_scheme(const m3_colors_t *colors) {
    return lv_color_luminance(colors->surface) > lv_color_luminance(colors->on_surface);
}

static lv_color_t item_fill(const m3_colors_t *colors, uint32_t index, uint32_t focal) {
    if (index == focal)
        return light_scheme(colors) ? colors->primary : colors->primary_container;
    return index % 2 == 0 ? colors->secondary_container : colors->surface_container_high;
}

static lv_color_t item_ink(const m3_colors_t *colors, uint32_t index, uint32_t focal) {
    if (index == focal)
        return light_scheme(colors) ? colors->on_primary : colors->on_primary_container;
    return index % 2 == 0 ? colors->on_secondary_container : colors->on_surface;
}

static void place_item(m3_tpl_carousel_state_t *state, uint32_t index, double left, int32_t width,
                       int32_t viewport, uint32_t *first, uint32_t *end) {
    const int32_t x = (int32_t)floor(left + 0.5);
    if (x >= viewport || (double)x + (double)width <= 0.0)
        return;

    m3_carousel_item_t *item = &state->items[index];
    lv_obj_set_width(item->box, width);
    lv_obj_set_x(item->box, state->cfg.rtl ? viewport - x - width : x);
    lv_obj_set_hidden(item->box, false);
    const m3_colors_t *colors = &state->ctx->colors;
    lv_obj_set_style_bg_color(item->box, item_fill(colors, index, state->focal), 0);
    lv_obj_set_style_text_color(item->label, item_ink(colors, index, state->focal), 0);
    if (index < *first)
        *first = index;
    if (index >= *end)
        *end = index + 1;
}

static void layout_items(m3_tpl_carousel_state_t *state) {
    const uint32_t count = state->cfg.count;
    if (count == 0)
        return;

    const int32_t viewport = lv_obj_get_content_width(state->root);
    const double position = bounded_position(state, state->scroll.position);
    const uint32_t anchor = (uint32_t)position;
    const int32_t width = width_at(state, position, anchor);
    const double fraction = position - (double)anchor;
    double step = (double)width + (double)state->gap;
    double keyline = 0.0;
    if (state->cfg.variant == M3_CAROUSEL_HERO) {
        const uint32_t next = anchor < count - 1 ? anchor + 1 : anchor;
        step = ((double)width + (double)width_at(state, position, next)) * 0.5 + (double)state->gap;
        keyline = ((double)viewport - (double)width) * 0.5;
    }
    const double anchor_left = keyline - fraction * step;
    uint32_t first = count;
    uint32_t end = 0;
    double left = anchor_left;
    for (uint32_t i = anchor; i < count && left < (double)viewport; ++i) {
        const int32_t item_width = width_at(state, position, i);
        place_item(state, i, left, item_width, viewport, &first, &end);
        left += (double)item_width + (double)state->gap;
    }

    double right = anchor_left - (double)state->gap;
    for (uint32_t i = anchor; i > 0 && right > 0.0;) {
        --i;
        const int32_t item_width = width_at(state, position, i);
        left = right - (double)item_width;
        place_item(state, i, left, item_width, viewport, &first, &end);
        right = left - (double)state->gap;
    }

    for (uint32_t i = state->first_visible; i < state->visible_end; ++i) {
        if (i < first || i >= end)
            lv_obj_set_hidden(state->items[i].box, true);
    }
    state->first_visible = first;
    state->visible_end = end;
}

static void tick(lv_timer_t *timer) {
    m3_tpl_carousel_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    if (state->settling) {
        const float seconds = fminf((float)(now - state->last_tick) * 0.001f, 0.05f);
        if (seconds > 0.0f)
            m3_spring_step(&state->scroll, seconds);
        if (fabsf(state->scroll.position - state->scroll.target) < 0.001f &&
            fabsf(state->scroll.velocity) < 0.01f) {
            state->scroll.position = state->scroll.target;
            state->scroll.velocity = 0.0f;
            state->settling = false;
        }
        layout_items(state);
    }
    state->last_tick = now;

    bool active = state->settling;
    for (uint32_t i = 0; i < state->cfg.count; ++i) {
        m3_ripple_t *ripple = &state->items[i].ripple;
        if (ripple->active) {
            const lv_color_t ink = item_ink(&state->ctx->colors, i, state->focal);
            m3_ripple_tick(ripple, now, ink, state->ctx->motion == M3_REDUCED);
            active = active || ripple->active;
        }
    }
    if (!active)
        lv_timer_pause(timer);
}

void m3_tpl_carousel_snap(m3_tpl_carousel_state_t *state, float position) {
    if (!state || !state->root || state->cfg.count == 0)
        return;

    const double rounded = bounded_position(state, position) + 0.5;
    const uint32_t last = state->cfg.count - 1;
    state->focal = (uint32_t)fmin(rounded, (double)last);
    const float target = (float)state->focal;
    m3_spring_target(&state->scroll, target, state->ctx->motion, M3_DEFAULT_SPATIAL);
    state->settling =
        state->clock && state->ctx->motion != M3_REDUCED && state->scroll.position != target;
    if (state->settling) {
        state->last_tick = lv_tick_get();
        lv_timer_resume(state->clock);
    } else {
        state->scroll.position = target;
        state->scroll.velocity = 0.0f;
    }
    layout_items(state);
}

static void release_ripple(m3_tpl_carousel_state_t *state) {
    if (state->pressed_item < state->cfg.count) {
        m3_ripple_t *ripple = &state->items[state->pressed_item].ripple;
        if (ripple->active) {
            m3_ripple_release(ripple, lv_tick_get());
            lv_timer_resume(state->clock);
        }
    }
    state->pressed_item = UINT32_MAX;
}

static void press_at(m3_tpl_carousel_state_t *state, int32_t x) {
    state->pressed = true;
    state->dragged = false;
    state->settling = false;
    state->scroll.velocity = 0.0f;
    state->press_x = x;
    state->press_position = (float)bounded_position(state, state->scroll.position);
    for (uint32_t i = state->first_visible; i < state->visible_end; ++i) {
        lv_area_t area;
        lv_obj_get_coords(state->items[i].box, &area);
        if (x >= area.x1 && x <= area.x2) {
            state->pressed_item = i;
            if (state->clock) {
                m3_ripple_press(&state->items[i].ripple, lv_tick_get());
                lv_timer_resume(state->clock);
            }
            break;
        }
    }
}

static void drag_to(m3_tpl_carousel_state_t *state, int32_t x) {
    const float dx = (float)x - (float)state->press_x;
    if (!state->dragged) {
        if (fabsf(dx) < (float)m3_dp(state->ctx->density, 6))
            return;
        state->dragged = true;
        release_ripple(state);
    }
    const float step = fmaxf((float)state->item_width + (float)state->gap, 1.0f);
    const float offset = (state->cfg.rtl ? dx : -dx) / step;
    state->scroll.position = (float)bounded_position(state, state->press_position + offset);
    layout_items(state);
}

static void handle_key(m3_tpl_carousel_state_t *state, uint32_t key) {
    if (state->cfg.count == 0 || (key != LV_KEY_LEFT && key != LV_KEY_RIGHT))
        return;

    uint32_t index = state->focal;
    const bool forward = (key == LV_KEY_RIGHT) != state->cfg.rtl;
    if (forward && index < state->cfg.count - 1)
        ++index;
    else if (!forward && index > 0)
        --index;
    m3_tpl_carousel_snap(state, (float)index);
}

static void root_event(lv_event_t *event) {
    m3_tpl_carousel_state_t *state = lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_SIZE_CHANGED) {
        layout_items(state);
    } else if (code == LV_EVENT_FOCUSED || code == LV_EVENT_DEFOCUSED) {
        m3_focus_ring(state->root, state->ctx->density, state->ctx->colors.primary,
                      code == LV_EVENT_FOCUSED);
    } else if (code == LV_EVENT_KEY) {
        handle_key(state, lv_event_get_key(event));
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (state->pressed) {
            float position = state->scroll.position;
            if (code == LV_EVENT_RELEASED && !state->dragged &&
                state->pressed_item < state->cfg.count)
                position = (float)state->pressed_item;
            state->pressed = false;
            release_ripple(state);
            m3_tpl_carousel_snap(state, position);
        }
    } else if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
        lv_indev_t *indev = lv_indev_get_act();
        if (!indev || lv_indev_get_type(indev) != LV_INDEV_TYPE_POINTER)
            return;
        lv_point_t point;
        lv_indev_get_point(indev, &point);
        if (code == LV_EVENT_PRESSED)
            press_at(state, point.x);
        else if (state->pressed)
            drag_to(state, point.x);
    }
}

static bool replace_items(m3_tpl_carousel_state_t *state, uint32_t count) {
    const size_t bytes = (size_t)count * sizeof(*state->items);
    if (bytes / sizeof(*state->items) != (size_t)count)
        return false;
    m3_carousel_item_t *items = count > 0 ? lv_malloc(bytes) : NULL;
    if (count > 0 && !items)
        return false;

    uint32_t built = 0;
    for (; built < count; ++built) {
        m3_carousel_item_t *item = &items[built];
        *item = (m3_carousel_item_t){.box = m3_box(state->root)};
        if (!item->box)
            break;
        item->label = lv_label_create(item->box);
        if (!item->label) {
            lv_obj_delete(item->box);
            break;
        }
        lv_obj_set_hidden(item->box, true);
        lv_obj_set_clickable(item->box, false);
        lv_obj_set_click_focusable(item->box, false);
        lv_obj_set_overflow_visible(item->box, false);
        lv_obj_set_style_pad_all(item->box, 0, 0);
        lv_obj_set_style_clip_corner(item->box, true, 0);
        lv_obj_set_style_bg_opa(item->box, LV_OPA_COVER, 0);
        lv_obj_set_width(item->label, lv_pct(100));
        lv_obj_set_style_text_align(item->label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_clickable(item->label, false);
        lv_obj_center(item->label);
        m3_ripple_init(&item->ripple, item->box);
        if (item->ripple.dot)
            lv_obj_set_clickable(item->ripple.dot, false);
    }
    if (built != count) {
        for (uint32_t i = 0; i < built; ++i)
            lv_obj_delete(items[i].box);
        lv_free(items);
        return false;
    }

    for (uint32_t i = 0; i < state->cfg.count; ++i)
        lv_obj_delete(state->items[i].box);
    lv_free(state->items);
    state->items = items;
    state->first_visible = 0;
    state->visible_end = 0;
    state->pressed_item = UINT32_MAX;
    return true;
}

void m3_tpl_carousel_sync(m3_tpl_carousel_state_t *state, const m3_tpl_carousel_cfg_t *cfg) {
    if (!state || !state->root || !cfg)
        return;
    if (cfg->count != state->cfg.count && !replace_items(state, cfg->count))
        return;

    release_ripple(state);
    state->pressed = false;
    state->settling = false;
    state->cfg = *cfg;
    if (cfg->count == 0)
        state->focal = 0;
    else if (state->focal >= cfg->count)
        state->focal = cfg->count - 1;
    state->scroll.position = (float)state->focal;
    state->scroll.target = state->scroll.position;
    state->scroll.velocity = 0.0f;

    const m3_density_t density = state->ctx->density;
    const bool hero = cfg->variant == M3_CAROUSEL_HERO;
    const bool multi = cfg->variant == M3_CAROUSEL_MULTI_BROWSE;
    const float width =
        isfinite(cfg->item_width_dp) && cfg->item_width_dp > 0.0f ? cfg->item_width_dp : 56.0f;
    state->gap = m3_dp(density, 8);
    state->small_width = m3_dp(density, 56);
    state->item_width = m3_dp(density, width);
    if (multi && state->item_width < state->small_width)
        state->item_width = state->small_width;
    if (state->item_width < m3_dp(density, 1))
        state->item_width = m3_dp(density, 1);
    const int32_t height = m3_dp(density, hero ? 144.0f : (multi ? 112.0f : 96.0f));
    const int32_t radius = m3_dp(density, hero ? 28.0f : 16.0f);
    lv_obj_set_height(state->root, height);
    for (uint32_t i = 0; i < cfg->count; ++i) {
        m3_carousel_item_t *item = &state->items[i];
        const char *label = cfg->labels && cfg->labels[i] ? cfg->labels[i] : "";
        lv_obj_set_height(item->box, height);
        lv_obj_set_style_radius(item->box, radius, 0);
        lv_label_set_text(item->label, label);
        m3_type_apply(item->label, density, M3_LABEL_LARGE, hero);
    }
    layout_items(state);
}

static void root_delete(lv_event_t *event) {
    m3_tpl_carousel_state_t *state = lv_event_get_user_data(event);
    if (state->clock)
        lv_timer_delete(state->clock);
    lv_free(state->items);
    *state = (m3_tpl_carousel_state_t){0};
}

lv_obj_t *m3_tpl_carousel_create(lv_obj_t *parent, const m3_context_t *ctx,
                                 m3_tpl_carousel_state_t *state, const m3_tpl_carousel_cfg_t *cfg) {
    if (!parent || !ctx || !state || !cfg)
        return NULL;

    *state =
        (m3_tpl_carousel_state_t){.root = m3_box(parent), .ctx = ctx, .pressed_item = UINT32_MAX};
    lv_obj_t *root = state->root;
    if (!root)
        return NULL;

    lv_obj_set_width(root, lv_pct(100));
    lv_obj_set_style_pad_all(root, 0, 0);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_style_radius(root, 0, 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_TRANSP, 0);
    lv_obj_set_style_base_dir(root, LV_BASE_DIR_LTR, 0);
    lv_obj_set_overflow_visible(root, false);
    lv_obj_set_scrollable(root, false);
    lv_obj_set_clickable(root, true);
    lv_obj_set_click_focusable(root, true);
    lv_obj_add_event_cb(root, root_event, LV_EVENT_ALL, state);
    lv_obj_add_event_cb(root, root_delete, LV_EVENT_DELETE, state);
    state->clock = lv_timer_create(tick, 16, state);
    if (state->clock)
        lv_timer_pause(state->clock);
    m3_tpl_carousel_sync(state, cfg);
    if (state->cfg.count != cfg->count) {
        m3_tpl_carousel_destroy(state);
        return NULL;
    }
    return root;
}

void m3_tpl_carousel_destroy(m3_tpl_carousel_state_t *state) {
    if (state && state->root)
        lv_obj_delete(state->root);
}

static void demo_delete(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void demo_height(m3_tpl_carousel_state_t *state, int32_t height) {
    lv_obj_set_height(state->root, height);
    for (uint32_t i = 0; i < state->cfg.count; ++i) {
        lv_obj_set_height(state->items[i].box, height);
    }
    layout_items(state);
}

void m3_tpl_carousel_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const char *const browse[] = {"Forest", "Lake", "Dune", "Cliff", "Bay"};
    static const char *const uncontained[] = {"Local", "Regional", "Express", "Night"};
    static const char *const hero[] = {"Dawn", "Golden Hour", "Twilight", "Midnight"};
    m3_tpl_carousel_cfg_t previews[] = {
        {.variant = M3_CAROUSEL_MULTI_BROWSE, .labels = browse, .count = 5, .item_width_dp = 136},
        {.variant = M3_CAROUSEL_UNCONTAINED,
         .labels = uncontained,
         .count = 4,
         .item_width_dp = 132,
         .rtl = true},
        {.variant = M3_CAROUSEL_HERO, .labels = hero, .count = 4, .item_width_dp = 182},
    };
    const m3_density_t d = ctx->density;
    lv_display_t *display = lv_obj_get_display(stage);
    if (display != NULL) {
        lv_obj_t *screen = lv_display_get_screen_active(display);
        if (screen != NULL) {
            lv_obj_update_layout(screen);
        }
    }
    const int32_t resolution = display != NULL ? lv_display_get_horizontal_resolution(display) : 0;
    const m3_window_t window = m3_window_class(ctx->density, resolution);
    previews[2].item_width_dp =
        window == M3_COMPACT ? 116.0f : (window == M3_MEDIUM ? 150.0f : 182.0f);

    int32_t avail_h = lv_obj_get_content_height(stage);
    if (avail_h <= 0 && display != NULL) {
        avail_h = lv_display_get_vertical_resolution(display) - m3_dp(d, 56) -
                  lv_obj_get_style_pad_top(stage, LV_PART_MAIN) -
                  lv_obj_get_style_pad_bottom(stage, LV_PART_MAIN);
    }
    const int32_t base_heights[3] = {m3_dp(d, 112.0f), m3_dp(d, 96.0f), m3_dp(d, 144.0f)};
    const int32_t gap_full = lv_obj_get_style_pad_row(stage, LV_PART_MAIN);
    const int32_t full_total = base_heights[0] + base_heights[1] + base_heights[2] + gap_full * 2;
    const bool compact = avail_h > 0 && avail_h < full_total;
    int32_t compact_heights[3] = {base_heights[0], base_heights[1], base_heights[2]};
    lv_obj_t *stack = NULL;
    if (compact) {
        int32_t gap = m3_dp(d, 4.0f);
        if (gap * 2 >= avail_h) {
            gap = 0;
        }
        const int32_t full_sum = base_heights[0] + base_heights[1] + base_heights[2];
        int32_t usable = avail_h - gap * 2;
        if (usable > full_sum) {
            usable = full_sum;
        }
        for (unsigned i = 0; i < 3; ++i) {
            compact_heights[i] =
                (int32_t)(((int64_t)base_heights[i] * (int64_t)usable) / (int64_t)full_sum);
        }
        stack = m3_box(stage);
        lv_obj_set_width(stack, lv_pct(100));
        lv_obj_set_height(stack, avail_h);
        lv_obj_set_style_pad_all(stack, 0, 0);
        lv_obj_set_style_pad_row(stack, gap, 0);
        lv_obj_set_style_pad_column(stack, 0, 0);
        lv_obj_set_style_bg_opa(stack, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(stack, 0, 0);
        lv_obj_set_style_radius(stack, 0, 0);
        lv_obj_set_scrollable(stack, false);
        lv_obj_set_flex_flow(stack, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(stack, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    }
    lv_obj_t *parent = stack != NULL ? stack : stage;
    for (size_t i = 0; i < sizeof(previews) / sizeof(previews[0]); ++i) {
        m3_tpl_carousel_state_t *state = lv_malloc(sizeof(*state));
        if (!state)
            continue;
        lv_obj_t *root = m3_tpl_carousel_create(parent, ctx, state, &previews[i]);
        if (!root) {
            lv_free(state);
            continue;
        }
        lv_obj_add_event_cb(root, demo_delete, LV_EVENT_DELETE, state);
        if (previews[i].variant == M3_CAROUSEL_HERO) {
            state->focal = 1;
            m3_tpl_carousel_sync(state, &previews[i]);
        }
        if (compact) {
            demo_height(state, compact_heights[i]);
        }
    }
}

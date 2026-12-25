#include "m3_tpl_segmented_list_item.h"

#include <math.h>

static bool top_edge(m3_segmented_list_item_position_t position) {
    return position == M3_SEGMENTED_LIST_ITEM_SINGLE || position == M3_SEGMENTED_LIST_ITEM_FIRST;
}

static bool bottom_edge(m3_segmented_list_item_position_t position) {
    return position == M3_SEGMENTED_LIST_ITEM_SINGLE || position == M3_SEGMENTED_LIST_ITEM_LAST;
}

static bool actionable(const m3_tpl_segmented_list_item_state_t *state) {
    return state->cfg.interactive && !state->cfg.disabled;
}

static float height_dp(m3_segmented_list_item_size_t size) {
    switch (size) {
    case M3_SEGMENTED_LIST_ITEM_72:
        return 72.0f;
    case M3_SEGMENTED_LIST_ITEM_88:
        return 88.0f;
    default:
        return 56.0f;
    }
}

static float corner_dp(const m3_tpl_segmented_list_item_state_t *state) {
    if (state->pressed) {
        return 8.0f;
    }
    return state->cfg.selected ? 12.0f : 20.0f;
}

static void shape_face(m3_tpl_segmented_list_item_state_t *state) {
    const m3_density_t density = state->ctx->density;
    const bool top = top_edge(state->cfg.position);
    const bool bottom = bottom_edge(state->cfg.position);
    const int32_t height = m3_dp(density, height_dp(state->cfg.size));
    const int32_t radius = top || bottom ? m3_dp(density, fmaxf(0.0f, state->corner.position)) : 0;
    const int32_t above = top ? 0 : radius;
    const int32_t below = bottom ? 0 : radius;

    /* Extend rounded ends past the viewport wherever two segments meet. */
    lv_obj_set_y(state->face, -above);
    lv_obj_set_height(state->face, height + above + below);
    lv_obj_set_style_radius(state->face, radius, LV_PART_MAIN);
}

static bool corner_moving(const m3_tpl_segmented_list_item_state_t *state) {
    return fabsf(state->corner.target - state->corner.position) > 0.01f ||
           fabsf(state->corner.velocity) > 0.01f;
}

static void start_clock(m3_tpl_segmented_list_item_state_t *state) {
    if (state->clock && !state->ticking) {
        state->last_tick = lv_tick_get();
        state->ticking = true;
        lv_timer_reset(state->clock);
        lv_timer_resume(state->clock);
    }
}

static void update_corner(m3_tpl_segmented_list_item_state_t *state) {
    const float target = corner_dp(state);
    if (state->corner.target != target) {
        m3_spring_target(&state->corner, target, state->ctx->motion, M3_FAST_SPATIAL);
    }
    if (!state->clock || state->ctx->motion == M3_REDUCED ||
        state->cfg.position == M3_SEGMENTED_LIST_ITEM_MIDDLE) {
        state->corner.position = target;
        state->corner.velocity = 0.0f;
    } else if (corner_moving(state)) {
        start_clock(state);
    }
    shape_face(state);
}

static void tick(lv_timer_t *timer) {
    m3_tpl_segmented_list_item_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float elapsed = (float)(now - state->last_tick) / 1000.0f;
    state->last_tick = now;

    if (corner_moving(state)) {
        (void)m3_spring_step(&state->corner, fminf(elapsed, 0.05f));
        if (!corner_moving(state)) {
            state->corner.position = state->corner.target;
            state->corner.velocity = 0.0f;
        }
        shape_face(state);
    }

    (void)m3_ripple_tick(&state->ripple, now, state->ink, state->ctx->motion == M3_REDUCED);
    if (!corner_moving(state) && !state->ripple.active) {
        state->ticking = false;
        lv_timer_pause(timer);
    }
}

static void update_colors(m3_tpl_segmented_list_item_state_t *state) {
    const m3_colors_t *colors = &state->ctx->colors;
    lv_color_t fill =
        state->cfg.selected ? colors->secondary_container : colors->surface_container_low;
    state->ink = state->cfg.selected ? colors->on_secondary_container : colors->on_surface;
    lv_opa_t content_opa = LV_OPA_COVER;

    if (state->cfg.disabled) {
        state->ink = colors->on_surface;
        fill = lv_color_mix(state->ink, colors->surface, M3_DISABLED_CONTAINER);
        content_opa = M3_DISABLED_CONTENT;
    } else if (actionable(state)) {
        m3_interaction_t interaction = M3_REST;
        if (state->pressed) {
            interaction = M3_PRESS;
        } else if (state->focused) {
            interaction = M3_FOCUS;
        } else if (state->hover) {
            interaction = M3_HOVER;
        }
        fill = lv_color_mix(state->ink, fill, m3_state_alpha(interaction));
    }

    lv_obj_set_style_bg_color(state->face, fill, LV_PART_MAIN);
    lv_obj_set_style_text_color(state->label, state->ink, LV_PART_MAIN);
    lv_obj_set_style_text_opa(state->label, content_opa, LV_PART_MAIN);
    lv_obj_set_style_text_color(state->icon, state->ink, LV_PART_MAIN);
    lv_obj_set_style_image_recolor(state->icon, state->ink, LV_PART_MAIN);
    lv_obj_set_style_opa(state->icon, content_opa, LV_PART_MAIN);
    m3_focus_ring(state->row, state->ctx->density, colors->secondary,
                  state->focused && actionable(state));
}

static void release_press(m3_tpl_segmented_list_item_state_t *state) {
    if (state->pressed) {
        state->pressed = false;
        if (state->clock) {
            m3_ripple_release(&state->ripple, lv_tick_get());
            start_clock(state);
        }
    }
}

static void interaction_event(lv_event_t *event) {
    m3_tpl_segmented_list_item_state_t *state = lv_event_get_user_data(event);
    if (!actionable(state)) {
        return;
    }

    switch (lv_event_get_code(event)) {
    case LV_EVENT_PRESSED:
        state->pressed = true;
        if (state->clock) {
            m3_ripple_press(&state->ripple, lv_tick_get());
            start_clock(state);
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        release_press(state);
        break;
    case LV_EVENT_HOVER_OVER:
        state->hover = true;
        break;
    case LV_EVENT_HOVER_LEAVE:
        state->hover = false;
        break;
    case LV_EVENT_FOCUSED:
        state->focused = true;
        break;
    case LV_EVENT_DEFOCUSED:
        state->focused = false;
        release_press(state);
        break;
    case LV_EVENT_CLICKED:
        if (state->cfg.activate) {
            state->cfg.activate(state->cfg.row_id, state->cfg.user);
        }
        return;
    default:
        return;
    }
    update_colors(state);
    update_corner(state);
}

static void root_deleted(lv_event_t *event) {
    m3_tpl_segmented_list_item_state_t *state = lv_event_get_user_data(event);
    lv_obj_remove_event_cb(state->hit, interaction_event);
    if (state->clock) {
        lv_timer_delete(state->clock);
    }
    *state = (m3_tpl_segmented_list_item_state_t){0};
}

lv_obj_t *m3_tpl_segmented_list_item_create(lv_obj_t *parent, const m3_context_t *ctx,
                                            m3_tpl_segmented_list_item_state_t *state,
                                            const m3_tpl_segmented_list_item_cfg_t *cfg) {
    const m3_tpl_segmented_list_item_cfg_t initial = *cfg;
    const m3_density_t density = ctx->density;
    const int32_t icon_size = m3_dp(density, 20);
    const int32_t focus_inset = m3_dp(density, 4);
    *state = (m3_tpl_segmented_list_item_state_t){.ctx = ctx, .cfg = initial};
    state->corner.position = corner_dp(state);
    state->corner.target = state->corner.position;

    state->root = m3_box(parent);
    lv_obj_set_width(state->root, lv_pct(100));
    lv_obj_set_clickable(state->root, false);
    lv_obj_set_click_focusable(state->root, false);
    lv_obj_set_scrollable(state->root, false);

    state->hit = m3_box(state->root);
    lv_obj_set_width(state->hit, lv_pct(100));
    lv_obj_set_scrollable(state->hit, false);
    lv_obj_set_overflow_visible(state->hit, false);

    state->face = m3_box(state->hit);
    lv_obj_set_width(state->face, lv_pct(100));
    lv_obj_set_clickable(state->face, false);
    lv_obj_set_scrollable(state->face, false);
    lv_obj_set_style_clip_corner(state->face, true, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(state->face, LV_OPA_COVER, LV_PART_MAIN);
    m3_ripple_init(&state->ripple, state->face);
    lv_obj_set_clickable(state->ripple.dot, false);

    state->row = m3_box(state->hit);
    lv_obj_set_size(state->row, lv_pct(100), lv_pct(100));
    lv_obj_set_clickable(state->row, false);
    lv_obj_set_scrollable(state->row, false);
    lv_obj_set_flex_flow(state->row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(state->row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_left(state->row, m3_dp(density, 16), LV_PART_MAIN);
    lv_obj_set_style_pad_right(state->row, m3_dp(density, 16), LV_PART_MAIN);
    lv_obj_set_style_pad_column(state->row, m3_dp(density, 12), LV_PART_MAIN);
    lv_obj_set_style_radius(state->row, focus_inset, LV_PART_MAIN);

    state->icon = lv_image_create(state->row);
    lv_obj_set_size(state->icon, icon_size, icon_size);
    lv_image_set_inner_align(state->icon, LV_IMAGE_ALIGN_CONTAIN);
    lv_obj_set_clickable(state->icon, false);
    lv_obj_set_style_image_recolor_opa(state->icon, LV_OPA_COVER, LV_PART_MAIN);

    state->label = lv_label_create(state->row);
    lv_obj_set_clickable(state->label, false);
    lv_obj_set_flex_grow(state->label, 1);
    lv_label_set_long_mode(state->label, LV_LABEL_LONG_DOT);

    state->clock = lv_timer_create(tick, 16, state);
    if (state->clock) {
        lv_timer_pause(state->clock);
    }
    lv_obj_add_event_cb(state->hit, interaction_event, LV_EVENT_ALL, state);
    lv_obj_add_event_cb(state->root, root_deleted, LV_EVENT_DELETE, state);
    m3_tpl_segmented_list_item_sync(state, &initial);
    return state->root;
}

void m3_tpl_segmented_list_item_sync(m3_tpl_segmented_list_item_state_t *state,
                                     const m3_tpl_segmented_list_item_cfg_t *cfg) {
    if (!state->root) {
        return;
    }
    state->cfg = *cfg;
    const m3_density_t density = state->ctx->density;
    const int32_t height = m3_dp(density, height_dp(cfg->size));
    const int32_t gap = bottom_edge(cfg->position) ? 0 : m3_dp(density, 2);
    const bool enabled = actionable(state);

    if (!enabled) {
        release_press(state);
        state->hover = false;
        state->focused = false;
    }
    lv_obj_set_height(state->root, height + gap);
    lv_obj_set_height(state->hit, height);
    lv_obj_set_clickable(state->hit, enabled);
    lv_obj_set_click_focusable(state->hit, enabled);

    if (cfg->has_symbol) {
        const bool applied =
            m3_material_symbol_apply_sized(state->icon, cfg->symbol, density, state->ink, 20.0f);
        lv_obj_set_hidden(state->icon, !applied);
    } else {
        lv_image_set_src(state->icon, cfg->icon);
        lv_image_set_inner_align(state->icon, LV_IMAGE_ALIGN_CONTAIN);
        lv_obj_set_hidden(state->icon, cfg->icon == NULL);
    }
    m3_type_apply(state->label, density, M3_BODY_LARGE, false);
    lv_label_set_text(state->label, cfg->label ? cfg->label : "");

    update_colors(state);
    update_corner(state);

    lv_group_t *group = lv_obj_get_group(state->hit);
    if (enabled && !group && lv_group_get_default()) {
        lv_group_add_obj(lv_group_get_default(), state->hit);
    } else if (!enabled && group) {
        lv_group_remove_obj(state->hit);
    }
}

void m3_tpl_segmented_list_item_destroy(m3_tpl_segmented_list_item_state_t *state) {
    if (state->root) {
        lv_obj_delete(state->root);
    }
}

static void demo_free(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void demo_activate(uint32_t row_id, void *user) {
    m3_tpl_segmented_list_item_state_t *state = user;
    if (state->cfg.row_id == row_id) {
        m3_tpl_segmented_list_item_cfg_t cfg = state->cfg;
        cfg.selected = !cfg.selected;
        m3_tpl_segmented_list_item_sync(state, &cfg);
    }
}

static void demo_row(lv_obj_t *parent, const m3_context_t *ctx,
                     m3_tpl_segmented_list_item_cfg_t cfg) {
    m3_tpl_segmented_list_item_state_t *state = lv_malloc(sizeof(*state));
    if (state) {
        cfg.activate = demo_activate;
        cfg.user = state;
        lv_obj_t *root = m3_tpl_segmented_list_item_create(parent, ctx, state, &cfg);
        lv_obj_add_event_cb(root, demo_free, LV_EVENT_DELETE, state);
    }
}

void m3_tpl_segmented_list_item_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    lv_obj_t *column = m3_box(stage);
    if (column == NULL) {
        return;
    }
    lv_obj_set_size(column, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_scrollable(column, false);
    lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(column, m3_dp(ctx->density, 2.0f), LV_PART_MAIN);
    demo_row(column, ctx,
             (m3_tpl_segmented_list_item_cfg_t){
                 .position = M3_SEGMENTED_LIST_ITEM_SINGLE,
                 .size = M3_SEGMENTED_LIST_ITEM_56,
                 .label = "Storage",
                 .symbol = M3_MATERIAL_SYMBOL_FOLDER,
                 .has_symbol = true,
             });

    lv_obj_t *group = m3_box(column);
    lv_obj_set_size(group, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_scrollable(group, false);
    lv_obj_set_flex_flow(group, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(group, 0, LV_PART_MAIN);
    const m3_tpl_segmented_list_item_cfg_t rows[] = {
        {.position = M3_SEGMENTED_LIST_ITEM_FIRST,
         .size = M3_SEGMENTED_LIST_ITEM_56,
         .label = "Recent files",
         .symbol = M3_MATERIAL_SYMBOL_DESCRIPTION,
         .has_symbol = true,
         .row_id = 11,
         .interactive = true},
        {.position = M3_SEGMENTED_LIST_ITEM_MIDDLE,
         .size = M3_SEGMENTED_LIST_ITEM_72,
         .label = "Favorites",
         .symbol = M3_MATERIAL_SYMBOL_HOME,
         .has_symbol = true,
         .row_id = 24,
         .interactive = true,
         .selected = true},
        {.position = M3_SEGMENTED_LIST_ITEM_LAST,
         .size = M3_SEGMENTED_LIST_ITEM_88,
         .label = "Archived files",
         .symbol = M3_MATERIAL_SYMBOL_ARCHIVE,
         .has_symbol = true,
         .row_id = 37,
         .interactive = true,
         .disabled = true},
    };
    for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {
        demo_row(group, ctx, rows[i]);
    }
}

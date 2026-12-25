#include "m3_tpl_scroll_field.h"

#include <math.h>

static int32_t extent(const m3_tpl_scroll_field_state_t *state) {
    return (int32_t)state->count * state->row_height;
}

static int32_t clamp_offset(const m3_tpl_scroll_field_state_t *state, int32_t offset) {
    const int32_t limit = extent(state) - lv_obj_get_content_height(state->root);
    if (limit <= 0 || offset < 0) {
        return 0;
    }
    return offset > limit ? limit : offset;
}

static void apply_offset(m3_tpl_scroll_field_state_t *state, int32_t offset) {
    state->applying = true;
    lv_obj_scroll_to_y(state->root, clamp_offset(state, offset), LV_ANIM_OFF);
    state->applying = false;
}

static void wake_clock(m3_tpl_scroll_field_state_t *state) {
    state->last_tick = lv_tick_get();
    lv_timer_resume(state->clock);
}

static void move_to(m3_tpl_scroll_field_state_t *state, int32_t offset) {
    const int32_t current = lv_obj_get_scroll_y(state->root);
    state->target = clamp_offset(state, offset);
    if (state->ctx->motion == M3_REDUCED || current == state->target) {
        state->settling = false;
        apply_offset(state, state->target);
        return;
    }
    if (!state->settling) {
        state->settle.position = (float)current;
        state->settle.velocity = 0.0f;
    }
    m3_spring_target(&state->settle, (float)state->target, state->ctx->motion, M3_DEFAULT_SPATIAL);
    state->settling = true;
    wake_clock(state);
}

static void tick(lv_timer_t *timer) {
    m3_tpl_scroll_field_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float seconds = (float)(now - state->last_tick) / 1000.0f;
    state->last_tick = now;
    if (state->settling) {
        (void)m3_spring_step(&state->settle, seconds);
        state->settling = fabsf(state->settle.position - (float)state->target) > 0.5f ||
                          fabsf(state->settle.velocity) > 1.0f;
        const int32_t offset =
            state->settling ? (int32_t)lroundf(state->settle.position) : state->target;
        apply_offset(state, offset);
    }
    if (state->ripple.active) {
        (void)m3_ripple_tick(&state->ripple, now, state->ctx->colors.on_surface,
                             state->ctx->motion == M3_REDUCED);
    }
    if (!state->ripple.active) {
        lv_obj_set_hidden(state->feedback, true);
        if (!state->settling) {
            lv_timer_pause(timer);
        }
    }
}

static lv_obj_t *row_at(const m3_tpl_scroll_field_state_t *state, uint32_t index) {
    return lv_obj_get_child(state->content, (int32_t)index + 1);
}

static void paint_cursor(const m3_tpl_scroll_field_state_t *state, uint32_t index) {
    if (index >= state->count) {
        return;
    }
    lv_obj_t *label = lv_obj_get_child(row_at(state, index), 0);
    const lv_color_t color = state->focused && index == state->cursor
                                 ? state->ctx->colors.primary
                                 : state->ctx->colors.on_surface;
    lv_obj_set_style_text_color(label, color, LV_PART_MAIN);
}

static void reveal(m3_tpl_scroll_field_state_t *state, uint32_t index) {
    const uint32_t previous = state->cursor;
    state->cursor = index < state->count ? index : state->count - 1U;
    paint_cursor(state, previous);
    paint_cursor(state, state->cursor);

    const int32_t top = (int32_t)state->cursor * state->row_height;
    const int32_t height = lv_obj_get_content_height(state->root);
    const int32_t bottom = top + state->row_height;
    int32_t offset = state->settling ? state->target : lv_obj_get_scroll_y(state->root);
    if (top < offset || state->row_height > height) {
        offset = top;
    } else if (bottom - height > offset) {
        offset = bottom - height;
    }
    move_to(state, offset);
}

static void key_event(lv_event_t *event) {
    m3_tpl_scroll_field_state_t *state = lv_event_get_user_data(event);
    const uint32_t key = lv_event_get_key(event);
    if (state->count == 0U || lv_event_get_target(event) != state->root) {
        return;
    }
    uint32_t index = state->cursor;
    if (key == LV_KEY_UP || key == LV_KEY_DOWN) {
        const int32_t offset = state->settling ? state->target : lv_obj_get_scroll_y(state->root);
        const uint32_t first = (uint32_t)(clamp_offset(state, offset) / state->row_height);
        const int32_t bottom = offset + lv_obj_get_content_height(state->root);
        if (index < first || (int32_t)index * state->row_height >= bottom) {
            index = first;
        } else if (key == LV_KEY_UP && index > 0U) {
            --index;
        } else if (key == LV_KEY_DOWN && index + 1U < state->count) {
            ++index;
        }
    } else if (key == LV_KEY_HOME) {
        index = 0U;
    } else if (key == LV_KEY_END) {
        index = state->count - 1U;
    } else {
        return;
    }
    lv_event_stop_processing(event);
    reveal(state, index);
}

static void press_feedback(m3_tpl_scroll_field_state_t *state) {
    lv_indev_t *indev = lv_indev_active();
    if (indev == NULL || lv_indev_get_type(indev) != LV_INDEV_TYPE_POINTER || state->count == 0U) {
        return;
    }
    state->settling = false;
    lv_point_t point;
    lv_area_t bounds;
    lv_indev_get_point(indev, &point);
    lv_obj_get_coords(state->content, &bounds);
    const int32_t y = point.y - bounds.y1;
    if (y >= 0 && y < extent(state)) {
        const int32_t top = y / state->row_height * state->row_height;
        lv_obj_set_y(state->feedback, top);
        lv_obj_set_hidden(state->feedback, false);
        m3_ripple_press(&state->ripple, lv_tick_get());
        wake_clock(state);
    }
}

static void release_feedback(m3_tpl_scroll_field_state_t *state) {
    if (state->ripple.active && !state->ripple.lifting) {
        m3_ripple_release(&state->ripple, lv_tick_get());
        wake_clock(state);
    }
}

static void viewport_event(lv_event_t *event) {
    m3_tpl_scroll_field_state_t *state = lv_event_get_user_data(event);
    if (state->root != lv_event_get_target(event)) {
        return;
    }
    const lv_event_code_t code = lv_event_get_code(event);
    switch (code) {
    case LV_EVENT_PRESSED:
        press_feedback(state);
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        release_feedback(state);
        break;
    case LV_EVENT_SCROLL_BEGIN:
        if (!state->applying && lv_indev_active() != NULL &&
            lv_indev_get_type(lv_indev_active()) == LV_INDEV_TYPE_POINTER) {
            state->dragging = true;
            state->settling = false;
            release_feedback(state);
        }
        break;
    case LV_EVENT_SCROLL_END:
        if (state->dragging && !state->applying) {
            state->dragging = false;
            const int32_t offset = clamp_offset(state, lv_obj_get_scroll_y(state->root));
            const int32_t limit = extent(state) - lv_obj_get_content_height(state->root);
            if (offset > 0 && offset < limit) {
                const int32_t remainder = offset % state->row_height;
                const int32_t lower = offset - remainder;
                const int32_t upper = lower + state->row_height;
                const int32_t next = upper < limit ? upper : limit;
                move_to(state, remainder < next - offset ? lower : next);
            }
        }
        break;
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        state->focused = code == LV_EVENT_FOCUSED;
        m3_focus_ring(state->root, state->ctx->density, state->ctx->colors.primary, state->focused);
        paint_cursor(state, state->cursor);
        break;
    case LV_EVENT_DELETE:
        lv_timer_delete(state->clock);
        *state = (m3_tpl_scroll_field_state_t){0};
        break;
    default:
        break;
    }
}

static void make_passive(lv_obj_t *obj) {
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_click_focusable(obj, false);
}

static void sync_rows(m3_tpl_scroll_field_state_t *state) {
    uint32_t existing = lv_obj_get_child_count(state->content) - 1U;
    while (existing > state->count) {
        --existing;
        lv_obj_delete(row_at(state, existing));
    }
    const m3_density_t density = state->ctx->density;
    for (uint32_t i = 0; i < state->count; ++i) {
        lv_obj_t *row;
        lv_obj_t *label;
        if (i < existing) {
            row = row_at(state, i);
            label = lv_obj_get_child(row, 0);
        } else {
            row = m3_box(state->content);
            make_passive(row);
            lv_obj_set_width(row, lv_pct(100));
            lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);
            lv_obj_set_style_pad_left(row, m3_dp(density, 16), LV_PART_MAIN);
            lv_obj_set_style_pad_right(row, 0, LV_PART_MAIN);
            label = lv_label_create(row);
            make_passive(label);
            lv_obj_set_width(label, lv_pct(100));
            lv_obj_set_style_pad_right(label, m3_dp(density, 16), LV_PART_MAIN);
            lv_obj_align(label, LV_ALIGN_LEFT_MID, 0, 0);
            lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
            lv_obj_t *divider = m3_box(row);
            make_passive(divider);
            lv_obj_set_size(divider, lv_pct(100), m3_dp(density, 1));
            lv_obj_set_style_bg_color(divider, state->ctx->colors.outline_variant, LV_PART_MAIN);
            lv_obj_set_style_bg_opa(divider, LV_OPA_COVER, LV_PART_MAIN);
            lv_obj_align(divider, LV_ALIGN_BOTTOM_LEFT, 0, 0);
        }
        lv_obj_set_height(row, state->row_height);
        lv_obj_set_y(row, (int32_t)i * state->row_height);
        const char *text = state->cfg.rows[i];
        lv_label_set_text(label, text != NULL ? text : "");
        m3_type_apply(label, density, M3_BODY_LARGE, false);
        paint_cursor(state, i);
    }
}

lv_obj_t *m3_tpl_scroll_field_create(lv_obj_t *parent, const m3_context_t *ctx,
                                     m3_tpl_scroll_field_state_t *state,
                                     const m3_tpl_scroll_field_cfg_t *cfg) {
    *state = (m3_tpl_scroll_field_state_t){.ctx = ctx};
    state->root = m3_box(parent);
    lv_obj_set_clickable(state->root, true);
    lv_obj_set_click_focusable(state->root, true);
    lv_obj_set_overflow_visible(state->root, false);
    lv_obj_set_scroll_dir(state->root, LV_DIR_VER);
    lv_obj_set_scroll_elastic(state->root, false);
    lv_obj_set_scroll_momentum(state->root, false);
    lv_obj_set_scrollbar_mode(state->root, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_pad_all(state->root, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(state->root, m3_dp(ctx->density, 12), LV_PART_MAIN);
    lv_obj_set_style_clip_corner(state->root, true, LV_PART_MAIN);
    lv_obj_set_style_bg_color(state->root, ctx->colors.surface_container_low, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(state->root, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(state->root, ctx->colors.outline_variant, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(state->root, LV_OPA_60, LV_PART_SCROLLBAR);
    lv_obj_set_style_width(state->root, m3_dp(ctx->density, 3), LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(state->root, m3_dp(ctx->density, 1.5f), LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_right(state->root, m3_dp(ctx->density, 2), LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_top(state->root, m3_dp(ctx->density, 4), LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_bottom(state->root, m3_dp(ctx->density, 4), LV_PART_SCROLLBAR);

    state->content = m3_box(state->root);
    make_passive(state->content);
    lv_obj_set_overflow_visible(state->content, false);
    lv_obj_set_width(state->content, lv_pct(100));
    lv_obj_set_style_pad_all(state->content, 0, LV_PART_MAIN);
    state->feedback = m3_box(state->content);
    make_passive(state->feedback);
    lv_obj_set_overflow_visible(state->feedback, false);
    lv_obj_set_width(state->feedback, lv_pct(100));
    lv_obj_set_hidden(state->feedback, true);
    m3_ripple_init(&state->ripple, state->feedback);
    make_passive(state->ripple.dot);

    state->empty = lv_label_create(state->root);
    make_passive(state->empty);
    lv_obj_set_width(state->empty, lv_pct(100));
    lv_obj_center(state->empty);
    lv_label_set_long_mode(state->empty, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(state->empty, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_color(state->empty, ctx->colors.on_surface_variant, LV_PART_MAIN);
    state->clock = lv_timer_create(tick, 16, state);
    lv_timer_pause(state->clock);
    lv_obj_add_event_cb(state->root, viewport_event, LV_EVENT_ALL, state);
    lv_obj_add_event_cb(state->root, key_event,
                        (lv_event_code_t)(LV_EVENT_KEY | LV_EVENT_PREPROCESS), state);
    m3_tpl_scroll_field_sync(state, cfg);
    lv_group_t *group = lv_group_get_default();
    if (group != NULL) {
        lv_group_add_obj(group, state->root);
    }
    return state->root;
}

void m3_tpl_scroll_field_sync(m3_tpl_scroll_field_state_t *state,
                              const m3_tpl_scroll_field_cfg_t *cfg) {
    if (state->root == NULL) {
        return;
    }
    const int32_t offset = lv_obj_get_scroll_y(state->root);
    const int32_t pending = state->settling ? state->target : offset;
    state->settling = false;
    state->cfg = *cfg;
    const m3_density_t density = state->ctx->density;
    state->row_height = m3_dp(density, fmaxf(56.0f, cfg->row_height_dp));
    const uint32_t capacity =
        state->row_height > 0 ? (uint32_t)(LV_COORD_MAX / state->row_height) : 0U;
    state->count = cfg->rows != NULL ? cfg->row_count : 0U;
    if (state->count > capacity) {
        state->count = capacity;
    }
    if (state->cursor >= state->count) {
        state->cursor = state->count == 0U ? 0U : state->count - 1U;
    }

    const int32_t height = m3_dp(density, fmaxf(56.0f, cfg->height_dp));
    const int32_t width = cfg->width_dp > 0.0f ? m3_dp(density, cfg->width_dp) : lv_pct(100);
    lv_obj_set_size(state->root, width, height);
    lv_obj_set_style_min_height(state->root, m3_dp(density, 56), LV_PART_MAIN);
    lv_obj_set_height(state->content, extent(state));
    lv_obj_set_height(state->feedback, state->row_height);
    lv_obj_set_y(state->feedback, 0);
    lv_obj_set_hidden(state->feedback, true);
    release_feedback(state);
    sync_rows(state);
    lv_label_set_text(state->empty, cfg->empty_text != NULL ? cfg->empty_text : "No items");
    m3_type_apply(state->empty, density, M3_BODY_LARGE, false);
    lv_obj_set_hidden(state->empty, state->count != 0U);
    lv_obj_set_hidden(state->content, state->count == 0U);
    lv_obj_update_layout(state->root);
    apply_offset(state, offset);
    lv_obj_set_scrollable(state->root, clamp_offset(state, extent(state)) > 0);
    if (cfg->reveal_row && state->count != 0U) {
        reveal(state, cfg->row_index);
    } else if (!state->dragging) {
        move_to(state, pending);
    }
}

void m3_tpl_scroll_field_destroy(m3_tpl_scroll_field_state_t *state) {
    if (state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

static void free_preview(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void add_preview(lv_obj_t *stage, const m3_context_t *ctx,
                        const m3_tpl_scroll_field_cfg_t *cfg) {
    m3_tpl_scroll_field_state_t *state = lv_malloc(sizeof(*state));
    if (state != NULL) {
        lv_obj_t *root = m3_tpl_scroll_field_create(stage, ctx, state, cfg);
        lv_obj_add_event_cb(root, free_preview, LV_EVENT_DELETE, state);
    }
}

void m3_tpl_scroll_field_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const char *const rows[] = {
        "Overview", "Recent files", "Favorites", "Shared with you", "Archive",
    };
    add_preview(stage, ctx,
                &(m3_tpl_scroll_field_cfg_t){
                    .rows = rows,
                    .row_count = 5,
                    .height_dp = 124,
                });
    add_preview(stage, ctx,
                &(m3_tpl_scroll_field_cfg_t){
                    .rows = rows,
                    .row_count = 5,
                    .height_dp = 96,
                    .reveal_row = true,
                    .row_index = 4,
                });
    add_preview(stage, ctx, &(m3_tpl_scroll_field_cfg_t){.empty_text = "No recent files"});
}

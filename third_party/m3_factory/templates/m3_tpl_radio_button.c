#include "m3_tpl_radio_button.h"

#include <math.h>

static lv_obj_t *radio_circle(lv_obj_t *parent, int32_t touch, int32_t diameter) {
    lv_obj_t *circle = m3_box(parent);
    int32_t origin = touch / 2 - diameter / 2;
    lv_obj_set_size(circle, diameter, diameter);
    lv_obj_set_pos(circle, origin, origin);
    lv_obj_set_style_radius(circle, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_all(circle, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(circle, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(circle, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_clickable(circle, false);
    lv_obj_set_click_focusable(circle, false);
    lv_obj_set_scroll_dir(circle, LV_DIR_NONE);
    return circle;
}

static lv_color_t radio_ink(const m3_tpl_radio_button_state_t *state) {
    const m3_colors_t *colors = &state->ctx->colors;
    if (state->cfg.disabled) {
        return colors->on_surface;
    }
    return state->cfg.selected ? colors->primary : colors->on_surface;
}

static void paint_layer(m3_tpl_radio_button_state_t *state) {
    m3_interaction_t interaction = M3_REST;
    if (!state->cfg.disabled) {
        if (state->pressed) {
            interaction = state->ripple.active ? M3_REST : M3_PRESS;
        } else if (state->focused) {
            interaction = M3_FOCUS;
        } else if (state->hover) {
            interaction = M3_HOVER;
        }
    }
    lv_obj_set_style_bg_color(state->layer, radio_ink(state), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(state->layer, m3_state_alpha(interaction), LV_PART_MAIN);
}

static void paint_indicator(m3_tpl_radio_button_state_t *state) {
    const m3_colors_t *colors = &state->ctx->colors;
    float position = fminf(1.0f, fmaxf(0.0f, state->selection.position));
    lv_opa_t alpha = state->cfg.disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER;
    lv_opa_t dot_alpha = state->cfg.disabled ? M3_DISABLED_CONTAINER : LV_OPA_COVER;
    lv_color_t outline = state->cfg.disabled
                             ? colors->on_surface
                             : lv_color_mix(colors->primary, colors->on_surface_variant,
                                            (lv_opa_t)(position * (float)LV_OPA_COVER));
    lv_color_t fill = state->cfg.disabled ? colors->on_surface : colors->primary;
    lv_obj_set_style_border_color(state->ring, outline, LV_PART_MAIN);
    lv_obj_set_style_border_opa(state->ring, alpha, LV_PART_MAIN);
    lv_obj_set_style_bg_color(state->dot, fill, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(state->dot, (lv_opa_t)(position * (float)dot_alpha), LV_PART_MAIN);
}

static void refresh_focus(m3_tpl_radio_button_state_t *state) {
    m3_focus_ring(state->layer, state->ctx->density, state->ctx->colors.secondary,
                  state->focused && !state->cfg.disabled);
    paint_layer(state);
}

static bool selection_in_motion(const m3_spring_t *spring) {
    return spring->position != spring->target || spring->velocity != 0.0f;
}

static void start_clock(m3_tpl_radio_button_state_t *state) {
    if (state->clock != NULL && !state->ticking) {
        state->last_tick = lv_tick_get();
        state->ticking = true;
        lv_timer_reset(state->clock);
        lv_timer_resume(state->clock);
    }
}

static void clock_tick(lv_timer_t *timer) {
    m3_tpl_radio_button_state_t *state = lv_timer_get_user_data(timer);
    uint32_t now = lv_tick_get();
    if (selection_in_motion(&state->selection)) {
        float elapsed = fminf((float)(now - state->last_tick) / 1000.0f, 0.05f);
        (void)m3_spring_step(&state->selection, elapsed);
        if (fabsf(state->selection.position - state->selection.target) < 0.001f &&
            fabsf(state->selection.velocity) < 0.01f) {
            state->selection.position = state->selection.target;
            state->selection.velocity = 0.0f;
        }
        paint_indicator(state);
    }
    state->last_tick = now;
    if (state->ripple.active) {
        (void)m3_ripple_tick(&state->ripple, now, radio_ink(state),
                             state->ctx->motion == M3_REDUCED);
        if (!state->ripple.active) {
            paint_layer(state);
        }
    }
    if (!selection_in_motion(&state->selection) && !state->ripple.active) {
        state->ticking = false;
        lv_timer_pause(timer);
    }
}

static void apply_selection(m3_tpl_radio_button_state_t *state, bool selected) {
    float target = selected ? 1.0f : 0.0f;
    state->cfg.selected = selected;
    if (target != state->selection.target) {
        m3_spring_target(&state->selection, target, state->ctx->motion, M3_FAST_EFFECTS);
    }
    if (state->ctx->motion == M3_REDUCED || state->clock == NULL) {
        state->selection.position = target;
        state->selection.velocity = 0.0f;
    }
    if (selection_in_motion(&state->selection)) {
        start_clock(state);
    }
    paint_indicator(state);
    paint_layer(state);
}

static void set_selection(m3_tpl_radio_button_state_t *state, bool selected) {
    m3_radio_group_t *group = state->cfg.group;
    if (group != NULL && selected) {
        m3_tpl_radio_button_state_t *previous = group->selected;
        group->selected = state;
        if (previous != NULL && previous != state) {
            apply_selection(previous, false);
        }
    } else if (group != NULL && group->selected == state) {
        group->selected = NULL;
    }
    apply_selection(state, selected);
}

bool m3_tpl_radio_button_select(m3_tpl_radio_button_state_t *state) {
    if (state == NULL || state->root == NULL || state->cfg.disabled || state->cfg.selected) {
        return false;
    }
    set_selection(state, true);
    if (state->cfg.activate != NULL) {
        state->cfg.activate(state->cfg.user);
    }
    return true;
}

static void radio_event(lv_event_t *event) {
    m3_tpl_radio_button_state_t *state = lv_event_get_user_data(event);
    if (lv_event_get_target(event) != state->root) {
        return;
    }
    switch (lv_event_get_code(event)) {
    case LV_EVENT_DELETE:
        if (state->cfg.group != NULL && state->cfg.group->selected == state) {
            state->cfg.group->selected = NULL;
        }
        if (state->clock != NULL) {
            lv_timer_delete(state->clock);
        }
        state->clock = NULL;
        state->root = NULL;
        state->layer = NULL;
        state->ring = NULL;
        state->dot = NULL;
        state->ripple = (m3_ripple_t){0};
        state->ticking = false;
        break;
    case LV_EVENT_PRESSED:
        if (!state->cfg.disabled) {
            state->pressed = true;
            if (state->clock != NULL && state->ctx->motion != M3_REDUCED) {
                m3_ripple_press(&state->ripple, lv_tick_get());
                start_clock(state);
            }
            paint_layer(state);
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (state->pressed) {
            state->pressed = false;
            if (state->ripple.active) {
                m3_ripple_release(&state->ripple, lv_tick_get());
            }
            paint_layer(state);
        }
        break;
    case LV_EVENT_HOVER_OVER:
    case LV_EVENT_HOVER_LEAVE:
        state->hover = lv_event_get_code(event) == LV_EVENT_HOVER_OVER;
        paint_layer(state);
        break;
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        state->focused = lv_event_get_code(event) == LV_EVENT_FOCUSED;
        refresh_focus(state);
        break;
    case LV_EVENT_CLICKED:
        (void)m3_tpl_radio_button_select(state);
        break;
    case LV_EVENT_KEY:
        if (lv_event_get_key(event) == ' ') {
            (void)m3_tpl_radio_button_select(state);
        }
        break;
    default:
        break;
    }
}

lv_obj_t *m3_tpl_radio_button_create(lv_obj_t *parent, const m3_context_t *ctx,
                                     m3_tpl_radio_button_state_t *state,
                                     const m3_tpl_radio_button_cfg_t *cfg) {
    m3_tpl_radio_button_cfg_t initial = *cfg;
    m3_density_t d = ctx->density;
    int32_t touch = m3_dp(d, 48);
    *state = (m3_tpl_radio_button_state_t){.ctx = ctx};
    state->root = m3_box(parent);
    if (state->root == NULL) {
        return NULL;
    }
    lv_obj_set_size(state->root, touch, touch);
    lv_obj_set_style_pad_all(state->root, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(state->root, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(state->root, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_scroll_dir(state->root, LV_DIR_NONE);
    lv_obj_set_overflow_visible(state->root, true);
    const int32_t focus_extent =
        m3_dp(d, (float)M3_FOCUS_GAP_DP) + m3_dp(d, (float)M3_FOCUS_RING_DP);
    lv_obj_set_ext_draw_size(state->root, focus_extent);
    lv_obj_refresh_ext_draw_size(state->root);
    state->layer = radio_circle(state->root, touch, m3_dp(d, 40));
    lv_obj_set_style_clip_corner(state->layer, true, LV_PART_MAIN);
    m3_ripple_init(&state->ripple, state->layer);
    state->ring = radio_circle(state->root, touch, m3_dp(d, 20));
    lv_obj_set_style_border_width(state->ring, m3_dp(d, 2), LV_PART_MAIN);
    state->dot = radio_circle(state->root, touch, m3_dp(d, 10));
    state->selection.position = initial.selected ? 1.0f : 0.0f;
    state->selection.target = state->selection.position;
    state->clock = lv_timer_create(clock_tick, 16, state);
    if (state->clock != NULL) {
        lv_timer_pause(state->clock);
    }
    lv_obj_add_event_cb(state->root, radio_event, LV_EVENT_ALL, state);
    m3_tpl_radio_button_sync(state, &initial);
    lv_group_t *group = lv_group_get_default();
    if (group != NULL) {
        lv_group_add_obj(group, state->root);
    }
    return state->root;
}

void m3_tpl_radio_button_sync(m3_tpl_radio_button_state_t *state,
                              const m3_tpl_radio_button_cfg_t *cfg) {
    if (state == NULL || state->root == NULL || cfg == NULL) {
        return;
    }
    m3_radio_group_t *previous = state->cfg.group;
    if (previous != NULL && previous != cfg->group && previous->selected == state) {
        previous->selected = NULL;
    }
    state->cfg = *cfg;
    lv_obj_set_clickable(state->root, !state->cfg.disabled);
    lv_obj_set_click_focusable(state->root, !state->cfg.disabled);
    if (state->cfg.disabled) {
        lv_obj_add_state(state->root, LV_STATE_DISABLED);
        state->pressed = false;
        state->hover = false;
        state->ripple.active = false;
        state->ripple.lifting = false;
        if (state->ripple.dot != NULL) {
            lv_obj_set_hidden(state->ripple.dot, true);
        }
    } else {
        lv_obj_remove_state(state->root, LV_STATE_DISABLED);
    }
    set_selection(state, state->cfg.selected);
    refresh_focus(state);
}

void m3_tpl_radio_button_destroy(m3_tpl_radio_button_state_t *state) {
    if (state != NULL && state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

enum { RADIO_PREVIEW_COUNT = 7 };

typedef struct {
    m3_radio_group_t group;
    m3_tpl_radio_button_state_t states[RADIO_PREVIEW_COUNT];
    unsigned live;
} radio_preview_t;

static void preview_deleted(lv_event_t *event) {
    radio_preview_t *preview = lv_event_get_user_data(event);
    if (--preview->live == 0U) {
        lv_free(preview);
    }
}

void m3_tpl_radio_button_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const char *const labels[RADIO_PREVIEW_COUNT] = {
        "Selected", "Clear", "Disabled", "Disabled selected", "Focused", "Choice A", "Choice B",
    };
    m3_density_t d = ctx->density;
    radio_preview_t *preview = lv_malloc(sizeof(*preview));
    if (preview == NULL) {
        return;
    }
    *preview = (radio_preview_t){0};
    lv_obj_t *grid = m3_box(stage);
    if (grid == NULL) {
        lv_free(preview);
        return;
    }
    lv_obj_set_width(grid, lv_pct(100));
    lv_obj_set_height(grid, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(grid, m3_dp(d, 24), LV_PART_MAIN);
    lv_obj_t *columns[2] = {m3_box(grid), m3_box(grid)};
    if (columns[0] == NULL || columns[1] == NULL) {
        lv_obj_delete(grid);
        lv_free(preview);
        return;
    }
    for (unsigned column = 0; column < 2U; ++column) {
        lv_obj_set_size(columns[column], LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(columns[column], LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(columns[column], LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                              LV_FLEX_ALIGN_START);
        lv_obj_set_style_pad_row(columns[column], m3_dp(d, 4), LV_PART_MAIN);
    }
    for (unsigned i = 0; i < RADIO_PREVIEW_COUNT; ++i) {
        lv_obj_t *column = i < 4U ? columns[0] : columns[1];
        lv_obj_t *row = m3_box(column);
        lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_pad_all(row, m3_dp(d, 4), LV_PART_MAIN);
        lv_obj_set_style_pad_column(row, m3_dp(d, 8), LV_PART_MAIN);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        m3_tpl_radio_button_cfg_t cfg = {
            .group = i >= 5U ? &preview->group : NULL,
            .selected = i == 0U || i == 3U || i == 5U,
            .disabled = i == 2U || i == 3U,
        };
        lv_obj_t *radio = m3_tpl_radio_button_create(row, ctx, &preview->states[i], &cfg);
        if (radio != NULL) {
            ++preview->live;
            lv_obj_add_event_cb(radio, preview_deleted, LV_EVENT_DELETE, preview);
            if (i == 4U) {
                (void)lv_obj_send_event(radio, LV_EVENT_FOCUSED, NULL);
            }
        }
        lv_obj_t *label = lv_label_create(row);
        lv_label_set_text(label, labels[i]);
        m3_type_apply(label, d, M3_BODY_LARGE, false);
        lv_obj_set_style_text_color(label, ctx->colors.on_surface, LV_PART_MAIN);
        lv_obj_set_style_text_opa(label, cfg.disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER,
                                  LV_PART_MAIN);
    }
    if (preview->live == 0U) {
        lv_free(preview);
    }
}

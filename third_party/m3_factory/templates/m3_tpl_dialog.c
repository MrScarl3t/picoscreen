#include "m3_tpl_dialog.h"

#include <math.h>
#include <string.h>

enum { DIALOG_SCRIM_OPA = 82 };

struct m3_dialog_input {
    struct m3_dialog_input *next;
    lv_indev_t *device;
    lv_group_t *previous;
};

typedef struct {
    m3_tpl_dialog_state_t *dialog;
    m3_dialog_action_t action;
    lv_obj_t *label;
    m3_ripple_t ripple;
} action_view_t;

static void capture_inputs(m3_tpl_dialog_state_t *state) {
    lv_display_t *display = lv_obj_get_display(state->root);
    for (lv_indev_t *device = lv_indev_get_next(NULL); device; device = lv_indev_get_next(device)) {
        lv_indev_type_t type = lv_indev_get_type(device);
        if (lv_indev_get_display(device) != display ||
            (type != LV_INDEV_TYPE_KEYPAD && type != LV_INDEV_TYPE_ENCODER) ||
            lv_indev_get_group(device) == state->group) {
            continue;
        }
        m3_dialog_input_t *input = lv_malloc(sizeof(*input));
        if (!input) {
            continue;
        }
        *input = (m3_dialog_input_t){state->inputs, device, lv_indev_get_group(device)};
        state->inputs = input;
        lv_indev_set_group(device, state->group);
    }
}

static void restore_inputs(m3_tpl_dialog_state_t *state) {
    while (state->inputs) {
        m3_dialog_input_t *input = state->inputs;
        state->inputs = input->next;
        for (lv_indev_t *device = lv_indev_get_next(NULL); device;
             device = lv_indev_get_next(device)) {
            if (device == input->device && lv_indev_get_group(device) == state->group) {
                lv_indev_set_group(device, input->previous);
                break;
            }
        }
        lv_free(input);
    }
}

static void opener_deleted(lv_event_t *event) {
    m3_tpl_dialog_state_t *state = lv_event_get_user_data(event);
    state->opener = NULL;
}

static void focus_opener(m3_tpl_dialog_state_t *state) {
    lv_obj_t *opener = state->opener;
    state->opener = NULL;
    if (opener) {
        lv_obj_remove_event_cb_with_user_data(opener, opener_deleted, state);
        lv_group_focus_obj(opener);
    }
}

static void draw_motion(m3_tpl_dialog_state_t *state) {
    float position = state->motion.position;
    float alpha = fminf(1.0f, fmaxf(0.0f, position));
    lv_obj_set_style_bg_opa(
        state->root, state->cfg.modal ? (lv_opa_t)(alpha * (float)DIALOG_SCRIM_OPA) : LV_OPA_TRANSP,
        0);
    lv_obj_set_style_opa(state->panel, (lv_opa_t)(alpha * (float)LV_OPA_COVER), 0);
    if (state->expanded) {
        lv_obj_set_style_translate_y(state->panel,
                                     m3_dp(state->ctx->density, 16.0f * (1.0f - position)), 0);
    }
}

static void finish_close(m3_tpl_dialog_state_t *state) {
    state->visible = false;
    lv_timer_pause(state->clock);
    lv_obj_set_hidden(state->root, true);
    lv_obj_set_style_translate_y(state->panel, 0, 0);
    restore_inputs(state);
    focus_opener(state);
}

static void animation_tick(lv_timer_t *timer) {
    m3_tpl_dialog_state_t *state = lv_timer_get_user_data(timer);
    uint32_t now = lv_tick_get();
    float seconds = fminf((float)(now - state->last_tick) / 1000.0f, 0.05f);
    state->last_tick = now;
    if (state->motion.position != state->motion.target || state->motion.velocity != 0.0f) {
        (void)m3_spring_step(&state->motion, seconds);
        if (fabsf(state->motion.position - state->motion.target) < 0.001f &&
            fabsf(state->motion.velocity) < 0.01f) {
            state->motion.position = state->motion.target;
            state->motion.velocity = 0.0f;
        }
        draw_motion(state);
    }
    if (!state->expanded && state->motion.position == 0.0f && state->motion.velocity == 0.0f) {
        finish_close(state);
        return;
    }
    uint32_t count = lv_obj_get_child_count(state->actions);
    for (uint32_t index = 0; index < count; ++index) {
        lv_obj_t *button = lv_obj_get_child(state->actions, (int32_t)index);
        action_view_t *view = lv_obj_get_user_data(button);
        (void)m3_ripple_tick(&view->ripple, now, state->ctx->colors.primary,
                             state->ctx->motion == M3_REDUCED);
    }
}

static void transition(m3_tpl_dialog_state_t *state, bool open) {
    state->expanded = open;
    if (open && !state->visible) {
        state->visible = true;
        state->opener = state->cfg.opener;
        if (state->opener) {
            lv_obj_add_event_cb(state->opener, opener_deleted, LV_EVENT_DELETE, state);
        }
        if (state->cfg.modal) {
            lv_obj_move_to_index(state->root, -1);
        }
        lv_obj_set_hidden(state->root, false);
    }
    m3_spring_target(&state->motion, open ? 1.0f : 0.0f, state->ctx->motion,
                     open ? M3_DEFAULT_SPATIAL : M3_FAST_EFFECTS);
    if (state->ctx->motion == M3_REDUCED) {
        state->motion.position = state->motion.target;
        state->motion.velocity = 0.0f;
    }
    draw_motion(state);
    if (!open && state->motion.position == 0.0f && state->motion.velocity == 0.0f) {
        finish_close(state);
        return;
    }
    state->last_tick = lv_tick_get();
    lv_timer_resume(state->clock);
}

static void request_dismiss(m3_tpl_dialog_state_t *state) {
    if (!state->expanded || state->dismissed) {
        return;
    }
    void (*dismiss)(void *) = state->cfg.dismiss;
    void *user = state->cfg.user;
    state->dismissed = true;
    transition(state, false);
    if (dismiss) {
        dismiss(user);
    }
}

static void key_event(lv_event_t *event) {
    m3_tpl_dialog_state_t *state = lv_event_get_user_data(event);
    if (lv_event_get_key(event) == LV_KEY_ESC && state->cfg.dismiss_on_back) {
        request_dismiss(state);
    }
}

static void outside_event(lv_event_t *event) {
    m3_tpl_dialog_state_t *state = lv_event_get_user_data(event);
    if (lv_event_get_target(event) == state->root && state->cfg.modal &&
        state->cfg.dismiss_on_outside) {
        request_dismiss(state);
    }
}

static void action_event(lv_event_t *event) {
    action_view_t *view = lv_event_get_user_data(event);
    m3_tpl_dialog_state_t *state = view->dialog;
    lv_obj_t *button = lv_event_get_target(event);
    lv_event_code_t code = lv_event_get_code(event);
    switch (code) {
    case LV_EVENT_PRESSED:
        m3_ripple_press(&view->ripple, lv_tick_get());
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        m3_ripple_release(&view->ripple, lv_tick_get());
        break;
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        m3_focus_ring(button, state->ctx->density, state->ctx->colors.secondary,
                      code == LV_EVENT_FOCUSED);
        break;
    case LV_EVENT_CLICKED:
        if (state->expanded) {
            m3_dialog_action_t action = view->action;
            lv_obj_t *root = state->root;
            if (action.activate) {
                action.activate(action.user);
            }
            if (action.dismiss && lv_obj_is_valid(root)) {
                request_dismiss(state);
            }
        }
        break;
    case LV_EVENT_DELETE:
        lv_free(view);
        break;
    default:
        break;
    }
}

static void fit_actions(m3_tpl_dialog_state_t *state) {
    m3_density_t density = state->ctx->density;
    int32_t width = lv_obj_get_content_width(state->actions);
    if (width == state->actions_width) {
        return;
    }
    state->actions_width = width;
    int32_t label_width = width - 2 * m3_dp(density, 12.0f);
    if (label_width < m3_dp(density, 1.0f)) {
        label_width = m3_dp(density, 1.0f);
    }
    uint32_t count = lv_obj_get_child_count(state->actions);
    for (uint32_t index = 0; index < count; ++index) {
        lv_obj_t *button = lv_obj_get_child(state->actions, (int32_t)index);
        action_view_t *view = lv_obj_get_user_data(button);
        lv_obj_set_style_max_width(view->label, label_width, 0);
    }
}

static void actions_resized(lv_event_t *event) {
    fit_actions(lv_event_get_user_data(event));
}

static void build_actions(m3_tpl_dialog_state_t *state) {
    m3_density_t density = state->ctx->density;
    lv_obj_clean(state->actions);
    for (size_t index = 0; state->cfg.actions && index < state->cfg.action_count; ++index) {
        m3_dialog_action_t action = state->cfg.actions[index];
        action_view_t *view = lv_malloc(sizeof(*view));
        if (!view) {
            break;
        }
        *view = (action_view_t){.dialog = state, .action = action};
        lv_obj_t *button = m3_box(state->actions);
        lv_obj_set_user_data(button, view);
        lv_obj_set_size(button, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_min_height(button, m3_dp(density, 48.0f), 0);
        lv_obj_set_style_pad_all(button, 0, 0);
        lv_obj_set_style_pad_hor(button, m3_dp(density, 12.0f), 0);
        lv_obj_set_style_radius(button, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(button, LV_OPA_TRANSP, 0);
        lv_obj_set_clickable(button, true);
        lv_obj_set_click_focusable(button, true);
        lv_obj_set_scrollable(button, false);
        view->label = lv_label_create(button);
        m3_type_apply(view->label, density, M3_LABEL_LARGE, false);
        lv_label_set_long_mode(view->label, LV_LABEL_LONG_WRAP);
        lv_label_set_text(view->label, action.label ? action.label : "");
        lv_obj_set_style_text_color(view->label, state->ctx->colors.primary, 0);
        lv_obj_set_style_text_align(view->label, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_clickable(view->label, false);
        lv_obj_center(view->label);
        m3_ripple_init(&view->ripple, button);
        lv_obj_add_event_cb(button, action_event, LV_EVENT_ALL, view);
        lv_obj_add_event_cb(button, key_event, LV_EVENT_KEY, state);
    }
    lv_obj_set_hidden(state->actions, lv_obj_get_child_count(state->actions) == 0);
    state->actions_width = -1;
    fit_actions(state);
}

static void prepare_custom_keys(lv_obj_t *parent, m3_tpl_dialog_state_t *state) {
    uint32_t count = lv_obj_get_child_count(parent);
    for (uint32_t index = 0; index < count; ++index) {
        lv_obj_t *child = lv_obj_get_child(parent, (int32_t)index);
        if (lv_obj_is_click_focusable(child)) {
            lv_obj_add_event_cb(child, key_event, LV_EVENT_KEY, state);
        }
        prepare_custom_keys(child, state);
    }
}

static lv_obj_t *bind_children(lv_obj_t *parent, lv_group_t *group) {
    lv_obj_t *first = NULL;
    uint32_t count = lv_obj_get_child_count(parent);
    for (uint32_t index = 0; index < count; ++index) {
        lv_obj_t *child = lv_obj_get_child(parent, (int32_t)index);
        if (lv_obj_is_click_focusable(child)) {
            if (lv_obj_get_group(child) != group) {
                if (group) {
                    lv_group_add_obj(group, child);
                } else {
                    lv_group_remove_obj(child);
                }
            }
            if (!first && !lv_obj_is_hidden(child) && !lv_obj_has_state(child, LV_STATE_DISABLED)) {
                first = child;
            }
        }
        lv_obj_t *nested = bind_children(child, group);
        if (!first && !lv_obj_is_hidden(child)) {
            first = nested;
        }
    }
    return first;
}

static void bind_focus(m3_tpl_dialog_state_t *state, bool opening) {
    lv_group_t *group = state->group;
    if (!state->cfg.modal) {
        group = lv_group_get_default();
        if (state->opener) {
            group = lv_obj_get_group(state->opener);
        }
    }
    lv_obj_t *custom = bind_children(state->custom, group);
    lv_obj_t *action = bind_children(state->actions, group);
    lv_obj_t *first = custom ? custom : action;
    if (state->cfg.modal && !first) {
        if (lv_obj_get_group(state->panel) != group) {
            lv_group_add_obj(group, state->panel);
        }
        first = state->panel;
    } else if (lv_obj_get_group(state->panel)) {
        lv_group_remove_obj(state->panel);
    }
    if (first && (opening || (state->cfg.modal && !lv_group_get_focused(group)))) {
        lv_group_focus_obj(first);
    }
    if (state->cfg.modal) {
        capture_inputs(state);
    }
}

static void owner_deleted(lv_event_t *event) {
    m3_tpl_dialog_state_t *state = lv_event_get_user_data(event);
    state->owner = NULL;
    if (state->root) {
        lv_obj_delete(state->root);
    }
}

static void root_deleted(lv_event_t *event) {
    m3_tpl_dialog_state_t *state = lv_event_get_user_data(event);
    state->root = NULL;
    lv_timer_delete(state->clock);
    state->clock = NULL;
    restore_inputs(state);
    if (state->owner) {
        lv_obj_delete(state->owner);
    }
    lv_group_delete(state->group);
    state->group = NULL;
    state->visible = false;
    state->expanded = false;
    focus_opener(state);
}

static void center_modal_overlay(m3_tpl_dialog_state_t *state) {
    lv_obj_t *container = lv_obj_get_parent(state->owner);
    int32_t top = 0;
    int32_t bottom = 0;
    if (container != NULL && lv_obj_get_parent(container) != NULL) {
        lv_obj_update_layout(container);
        lv_area_t area;
        lv_obj_get_coords(container, &area);
        lv_display_t *display = lv_obj_get_display(state->root);
        const int32_t height = lv_display_get_vertical_resolution(display);
        if (area.y1 > 0)
            top = area.y1;
        if (height - 1 - area.y2 > 0)
            bottom = height - 1 - area.y2;
    }
    lv_obj_set_style_pad_top(state->root, top, 0);
    lv_obj_set_style_pad_bottom(state->root, bottom, 0);
}

static void configure_layout(m3_tpl_dialog_state_t *state) {
    m3_density_t density = state->ctx->density;
    bool modal = state->cfg.modal;
    lv_obj_t *parent = lv_obj_get_parent(state->owner);
    lv_obj_t *host = modal ? lv_display_get_layer_top(lv_obj_get_display(parent)) : parent;
    if (lv_obj_get_parent(state->root) != host) {
        lv_obj_set_parent(state->root, host);
    }
    lv_obj_set_size(state->root, lv_pct(100), modal ? lv_pct(100) : LV_SIZE_CONTENT);
    lv_obj_set_flex_align(state->root, modal ? LV_FLEX_ALIGN_CENTER : LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    if (modal) {
        center_modal_overlay(state);
    } else {
        lv_obj_set_style_pad_top(state->root, 0, 0);
        lv_obj_set_style_pad_bottom(state->root, 0, 0);
    }
    lv_obj_set_clickable(state->root, modal);
    lv_obj_set_click_focusable(state->root, false);
    float width = state->cfg.width_dp > 0.0f ? state->cfg.width_dp : 360.0f;
    width = fminf(560.0f, fmaxf(280.0f, width));
    lv_obj_set_width(state->panel, m3_dp(density, width));
    lv_obj_set_style_max_width(state->panel, lv_pct(100), 0);
    lv_obj_set_style_max_height(state->panel, modal ? lv_pct(100) : LV_COORD_MAX, 0);
}

static lv_obj_t *body_label(lv_obj_t *parent, const m3_context_t *ctx, m3_type_role_t role,
                            lv_color_t color) {
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_width(label, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(label, lv_pct(100), 0);
    lv_obj_set_clickable(label, false);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    m3_type_apply(label, ctx->density, role, false);
    lv_obj_set_style_text_color(label, color, 0);
    return label;
}

static bool warning_symbol(const void *icon) {
    if (!icon || lv_image_src_get_type(icon) != LV_IMAGE_SRC_SYMBOL) {
        return false;
    }
    return strcmp((const char *)icon, LV_SYMBOL_WARNING) == 0;
}

static lv_value_precise_t icon_point(int32_t origin, m3_density_t density, float dp) {
    return (lv_value_precise_t)(origin + m3_dp(density, dp));
}

static void draw_warning_icon(lv_event_t *event) {
    m3_tpl_dialog_state_t *state = lv_event_get_user_data(event);
    if (!state || !warning_symbol(state->cfg.icon)) {
        return;
    }
    lv_obj_t *icon = lv_event_get_target(event);
    lv_area_t bounds;
    lv_obj_get_coords(icon, &bounds);
    if (lv_area_get_width(&bounds) <= 0 || lv_area_get_height(&bounds) <= 0) {
        return;
    }
    m3_density_t density = state->ctx->density;
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = state->ctx->colors.secondary;
    line.opa = LV_OPA_COVER;
    line.width = m3_dp(density, 2.0f);
    line.round_start = 1;
    line.round_end = 1;
    lv_value_precise_t apex_x = icon_point(bounds.x1, density, 12.0f);
    lv_value_precise_t apex_y = icon_point(bounds.y1, density, 3.0f);
    lv_value_precise_t left_x = icon_point(bounds.x1, density, 3.0f);
    lv_value_precise_t right_x = icon_point(bounds.x1, density, 21.0f);
    lv_value_precise_t base_y = icon_point(bounds.y1, density, 20.5f);
    line.p1.x = apex_x;
    line.p1.y = apex_y;
    line.p2.x = left_x;
    line.p2.y = base_y;
    lv_draw_line(layer, &line);
    line.p1 = line.p2;
    line.p2.x = right_x;
    line.p2.y = base_y;
    lv_draw_line(layer, &line);
    line.p1 = line.p2;
    line.p2.x = apex_x;
    line.p2.y = apex_y;
    lv_draw_line(layer, &line);
    line.p1.x = apex_x;
    line.p1.y = icon_point(bounds.y1, density, 8.5f);
    line.p2.x = apex_x;
    line.p2.y = icon_point(bounds.y1, density, 13.5f);
    lv_draw_line(layer, &line);
    int32_t dot = m3_dp(density, 2.0f);
    int32_t center_x = bounds.x1 + m3_dp(density, 12.0f);
    int32_t center_y = bounds.y1 + m3_dp(density, 17.0f);
    lv_area_t dot_area = {.x1 = center_x - dot / 2,
                          .y1 = center_y - dot / 2,
                          .x2 = center_x - dot / 2 + dot - 1,
                          .y2 = center_y - dot / 2 + dot - 1};
    lv_draw_fill_dsc_t fill;
    lv_draw_fill_dsc_init(&fill);
    fill.color = state->ctx->colors.secondary;
    fill.opa = LV_OPA_COVER;
    fill.radius = LV_RADIUS_CIRCLE;
    lv_draw_fill(layer, &fill, &dot_area);
}

lv_obj_t *m3_tpl_dialog_create(lv_obj_t *parent, const m3_context_t *ctx,
                               m3_tpl_dialog_state_t *state, const m3_tpl_dialog_cfg_t *cfg) {
    *state = (m3_tpl_dialog_state_t){.ctx = ctx};
    state->owner = m3_box(parent);
    lv_obj_set_hidden(state->owner, true);
    lv_obj_add_event_cb(state->owner, owner_deleted, LV_EVENT_DELETE, state);
    state->root = m3_box(parent);
    lv_obj_set_hidden(state->root, true);
    lv_obj_set_scrollable(state->root, false);
    lv_obj_set_overflow_visible(state->root, true);
    lv_obj_set_style_pad_all(state->root, 0, 0);
    lv_obj_set_style_bg_color(state->root, ctx->colors.scrim, 0);
    lv_obj_set_flex_flow(state->root, LV_FLEX_FLOW_COLUMN);
    lv_obj_add_event_cb(state->root, outside_event, LV_EVENT_CLICKED, state);
    lv_obj_add_event_cb(state->root, root_deleted, LV_EVENT_DELETE, state);

    state->panel = m3_box(state->root);
    lv_obj_set_height(state->panel, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(state->panel, m3_dp(ctx->density, 24.0f), 0);
    lv_obj_set_style_pad_row(state->panel, m3_dp(ctx->density, 16.0f), 0);
    lv_obj_set_style_radius(state->panel, m3_dp(ctx->density, 28.0f), 0);
    lv_obj_set_style_bg_color(state->panel, ctx->colors.surface_container_high, 0);
    lv_obj_set_style_bg_opa(state->panel, LV_OPA_COVER, 0);
    lv_obj_set_style_shadow_color(state->panel, ctx->colors.shadow, 0);
    lv_obj_set_style_shadow_opa(state->panel, LV_OPA_30, 0);
    lv_obj_set_style_shadow_width(state->panel, m3_dp(ctx->density, 20.0f), 0);
    lv_obj_set_style_shadow_offset_y(state->panel, m3_dp(ctx->density, 4.0f), 0);
    lv_obj_set_clickable(state->panel, true);
    lv_obj_set_click_focusable(state->panel, false);
    lv_obj_set_scrollable(state->panel, true);
    lv_obj_set_scroll_dir(state->panel, LV_DIR_VER);
    lv_obj_set_flex_flow(state->panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(state->panel, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_START);
    lv_obj_add_event_cb(state->panel, key_event, LV_EVENT_KEY, state);

    state->icon = lv_image_create(state->panel);
    lv_obj_set_size(state->icon, m3_dp(ctx->density, 24.0f), m3_dp(ctx->density, 24.0f));
    lv_obj_set_style_text_color(state->icon, ctx->colors.secondary, 0);
    lv_obj_set_style_image_recolor(state->icon, ctx->colors.secondary, 0);
    lv_obj_set_style_image_recolor_opa(state->icon, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(state->icon, 0, 0);
    lv_obj_set_scrollable(state->icon, false);
    lv_obj_set_clickable(state->icon, false);
    lv_image_set_inner_align(state->icon, LV_IMAGE_ALIGN_CONTAIN);
    lv_obj_add_event_cb(state->icon, draw_warning_icon, LV_EVENT_DRAW_MAIN, state);
    state->headline = body_label(state->panel, ctx, M3_HEADLINE_SMALL, ctx->colors.on_surface);
    state->body = body_label(state->panel, ctx, M3_BODY_MEDIUM, ctx->colors.on_surface_variant);

    state->custom = m3_box(state->panel);
    lv_obj_set_size(state->custom, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_scrollable(state->custom, false);
    lv_obj_set_style_pad_all(state->custom, 0, 0);
    lv_obj_set_flex_flow(state->custom, LV_FLEX_FLOW_COLUMN);

    state->actions = m3_box(state->panel);
    lv_obj_set_size(state->actions, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_scrollable(state->actions, false);
    lv_obj_set_style_pad_all(state->actions, 0, 0);
    lv_obj_set_style_pad_top(state->actions, m3_dp(ctx->density, 8.0f), 0);
    lv_obj_set_style_pad_column(state->actions, m3_dp(ctx->density, 8.0f), 0);
    lv_obj_set_style_pad_row(state->actions, m3_dp(ctx->density, 4.0f), 0);
    lv_obj_set_overflow_visible(state->actions, true);
    lv_obj_set_flex_flow(state->actions, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(state->actions, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_START);
    lv_obj_add_event_cb(state->actions, actions_resized, LV_EVENT_SIZE_CHANGED, state);

    state->group = lv_group_create();
    state->clock = lv_timer_create(animation_tick, 16, state);
    lv_timer_pause(state->clock);
    m3_tpl_dialog_sync(state, cfg);
    return state->root;
}

void m3_tpl_dialog_sync(m3_tpl_dialog_state_t *state, const m3_tpl_dialog_cfg_t *cfg) {
    if (!state || !state->root || !cfg) {
        return;
    }
    bool mode_changed = state->cfg.modal != cfg->modal;
    bool custom_changed = state->cfg.build_content != cfg->build_content ||
                          state->cfg.content_user != cfg->content_user;
    if (mode_changed) {
        restore_inputs(state);
    }
    if (!cfg->open || !state->cfg.open) {
        state->dismissed = false;
    }
    state->cfg = *cfg;
    configure_layout(state);

    if (warning_symbol(cfg->icon)) {
        lv_image_set_src(state->icon, NULL);
    } else if (cfg->icon) {
        lv_image_set_src(state->icon, cfg->icon);
        lv_image_set_inner_align(state->icon, LV_IMAGE_ALIGN_CONTAIN);
    } else {
        lv_image_set_src(state->icon, NULL);
    }
    lv_obj_set_hidden(state->icon, !cfg->icon);
    lv_obj_set_style_text_align(state->headline,
                                cfg->icon ? LV_TEXT_ALIGN_CENTER : LV_TEXT_ALIGN_LEFT, 0);
    lv_label_set_text(state->headline, cfg->headline ? cfg->headline : "");
    lv_obj_set_hidden(state->headline, !cfg->headline || !*cfg->headline);
    lv_label_set_text(state->body, cfg->body ? cfg->body : "");
    lv_obj_set_hidden(state->body, !cfg->body || !*cfg->body);
    if (custom_changed) {
        lv_obj_clean(state->custom);
        if (cfg->build_content) {
            cfg->build_content(state->custom, cfg->content_user);
            prepare_custom_keys(state->custom, state);
        }
    }
    lv_obj_set_hidden(state->custom, !cfg->build_content);
    build_actions(state);

    bool open = cfg->open && !state->dismissed;
    bool opening = open && !state->expanded;
    if (open != state->expanded) {
        transition(state, open);
    } else {
        draw_motion(state);
    }
    if (state->visible) {
        bind_focus(state, opening || mode_changed);
    }
}

void m3_tpl_dialog_destroy(m3_tpl_dialog_state_t *state) {
    if (state && state->root) {
        lv_obj_delete(state->root);
    }
}

static void demo_deleted(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void demo_details(lv_obj_t *parent, void *user) {
    const m3_context_t *ctx = user;
    lv_obj_t *summary = m3_box(parent);
    lv_obj_set_size(summary, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(summary, m3_dp(ctx->density, 12.0f), 0);
    lv_obj_set_style_radius(summary, m3_dp(ctx->density, 12.0f), 0);
    lv_obj_set_style_bg_color(summary, ctx->colors.secondary_container, 0);
    lv_obj_set_style_bg_opa(summary, LV_OPA_COVER, 0);
    lv_obj_t *label = body_label(summary, ctx, M3_TITLE_SMALL, ctx->colors.on_secondary_container);
    lv_label_set_text(label, "Workshop printer\n0.20 mm layer height");
}

static void demo_create(lv_obj_t *stage, const m3_context_t *ctx, const m3_tpl_dialog_cfg_t *cfg) {
    m3_tpl_dialog_state_t *state = lv_malloc(sizeof(*state));
    if (state) {
        lv_obj_t *root = m3_tpl_dialog_create(stage, ctx, state, cfg);
        lv_obj_add_event_cb(root, demo_deleted, LV_EVENT_DELETE, state);
    }
}

void m3_tpl_dialog_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const m3_dialog_action_t actions[] = {
        {.label = "Keep current profile", .dismiss = true},
        {.label = "Use workshop settings", .dismiss = true},
    };
    const m3_tpl_dialog_cfg_t custom = {
        .headline = "Switch print profile?",
        .body = "Prints already in the queue will keep their saved settings.",
        .icon = LV_SYMBOL_WARNING,
        .build_content = demo_details,
        .content_user = (void *)ctx,
        .actions = actions,
        .action_count = sizeof(actions) / sizeof(actions[0]),
        .width_dp = 440.0f,
        .open = true,
        .modal = true,
        .dismiss_on_back = true,
        .dismiss_on_outside = true,
    };
    demo_create(stage, ctx, &custom);
}

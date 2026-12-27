#include "m3_tpl_snackbar_host.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

typedef struct m3_snackbar_host_entry {
    struct m3_snackbar_host_entry *next;
    m3_tpl_snackbar_host_item_t item;
    char text[];
} entry_t;

static entry_t *copy_entry(const m3_tpl_snackbar_host_item_t *item) {
    const char *message = item->message ? item->message : "";
    const char *action = item->action_label ? item->action_label : "";
    size_t message_size = strlen(message) + 1U;
    size_t action_size = strlen(action) + 1U;
    if (message_size > SIZE_MAX - sizeof(entry_t) ||
        action_size > SIZE_MAX - sizeof(entry_t) - message_size) {
        return NULL;
    }

    entry_t *entry = lv_malloc(sizeof(*entry) + message_size + action_size);
    if (entry) {
        entry->next = NULL;
        entry->item = *item;
        memcpy(entry->text, message, message_size);
        memcpy(entry->text + message_size, action, action_size);
        entry->item.message = entry->text;
        entry->item.action_label = entry->text + message_size;
    }
    return entry;
}

static entry_t *take_next(m3_tpl_snackbar_host_state_t *state) {
    entry_t *next = state->head;
    entry_t *previous = NULL;
    if (state->cfg.order == M3_SNACKBAR_HOST_PRIORITY) {
        for (entry_t *entry = next; entry->next; entry = entry->next) {
            if (entry->next->item.priority > next->item.priority) {
                previous = entry;
                next = entry->next;
            }
        }
    }

    if (previous) {
        previous->next = next->next;
    } else {
        state->head = next->next;
    }
    if (state->tail == next) {
        state->tail = previous;
    }
    next->next = NULL;
    --state->pending;
    return next;
}

static void size_action(m3_tpl_snackbar_host_state_t *state) {
    if (lv_obj_is_hidden(state->action)) {
        return;
    }
    m3_density_t d = state->ctx->density;
    lv_obj_t *label = state->action_label;
    lv_point_t measured;
    lv_text_get_size(
        &measured, lv_label_get_text(label), lv_obj_get_style_text_font(label, LV_PART_MAIN),
        lv_obj_get_style_text_letter_space(label, LV_PART_MAIN),
        lv_obj_get_style_text_line_space(label, LV_PART_MAIN), LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    int32_t available = lv_obj_get_content_width(state->root) - m3_dp(d, 4);
    if (!lv_obj_is_hidden(state->dismiss)) {
        available -= m3_dp(d, 44);
    }
    if (!lv_obj_is_hidden(state->badge)) {
        available -= m3_dp(d, 24);
    }
    int32_t inset = m3_dp(d, 8);
    int32_t minimum = m3_dp(d, 40);
    int32_t limit = LV_MAX(minimum, available * 2 / 5);
    int32_t width = LV_CLAMP(minimum, measured.x + 2 * inset, limit);
    int32_t label_width = width - 2 * inset;
    lv_obj_set_width(label, label_width);
    lv_obj_set_width(state->action, width);
}

static void on_resize(lv_event_t *event) {
    size_action(lv_event_get_user_data(event));
}

static void update_badge(m3_tpl_snackbar_host_state_t *state) {
    if (!state->badge) {
        return;
    }
    const bool show = state->cfg.queue_badge && state->pending > 0;
    lv_obj_set_hidden(state->badge, !show);
    if (!show) {
        return;
    }
    char text[sizeof("99+")];
    if (state->pending > 99) {
        memcpy(text, "99+", sizeof(text));
    } else {
        (void)snprintf(text, sizeof(text), "%lu", (unsigned long)state->pending);
    }
    lv_label_set_text(state->badge_label, text);
    const m3_density_t d = state->ctx->density;
    lv_point_t measured;
    lv_text_get_size(&measured, text, lv_obj_get_style_text_font(state->badge_label, LV_PART_MAIN),
                     lv_obj_get_style_text_letter_space(state->badge_label, LV_PART_MAIN),
                     lv_obj_get_style_text_line_space(state->badge_label, LV_PART_MAIN),
                     LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    const int32_t height = m3_dp(d, 20);
    const int32_t width = LV_MAX(height, measured.x + m3_dp(d, 8));
    lv_obj_set_size(state->badge, width, height);
    lv_obj_align(state->badge_label, LV_ALIGN_CENTER, 0, 0);
}

static void wake_clock(m3_tpl_snackbar_host_state_t *state) {
    if (state->clock && !state->ticking) {
        state->last_tick = lv_tick_get();
        state->ticking = true;
        lv_timer_reset(state->clock);
        lv_timer_resume(state->clock);
    }
}

static void apply_slide(m3_tpl_snackbar_host_state_t *state) {
    lv_obj_set_style_translate_y(state->root, (int32_t)lroundf(state->slide.position), 0);
    if (!state->active && !state->moving) {
        lv_obj_set_hidden(state->root, true);
    }
}

static void slide_to(m3_tpl_snackbar_host_state_t *state, float target) {
    m3_spring_target(&state->slide, target, state->ctx->motion, M3_DEFAULT_SPATIAL);
    state->moving = state->clock && state->ctx->motion != M3_REDUCED;
    if (state->moving) {
        wake_clock(state);
    } else {
        state->slide.position = target;
        state->slide.velocity = 0.0f;
    }
    apply_slide(state);
}

static void tick(lv_timer_t *timer) {
    m3_tpl_snackbar_host_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const uint32_t elapsed = now - state->last_tick;
    state->last_tick = now;
    if (state->moving) {
        const float seconds = (float)LV_MIN(elapsed, 50U) / 1000.0f;
        (void)m3_spring_step(&state->slide, seconds);
        if (fabsf(state->slide.position - state->slide.target) < 0.1f &&
            fabsf(state->slide.velocity) < 1.0f) {
            state->slide.position = state->slide.target;
            state->slide.velocity = 0.0f;
            state->moving = false;
        }
        apply_slide(state);
    }
    const bool reduced = state->ctx->motion == M3_REDUCED;
    if (state->action_ripple.active) {
        (void)m3_ripple_tick(&state->action_ripple, now, state->ctx->colors.inverse_primary,
                             reduced);
    }
    if (state->dismiss_ripple.active) {
        (void)m3_ripple_tick(&state->dismiss_ripple, now, state->ctx->colors.inverse_on_surface,
                             reduced);
    }
    if (!state->moving && !state->action_ripple.active && !state->dismiss_ripple.active) {
        state->ticking = false;
        lv_timer_pause(timer);
    }
}

static void present_next(m3_tpl_snackbar_host_state_t *state) {
    if (!state->head) {
        lv_label_set_text_static(state->message, "");
        lv_label_set_text_static(state->action_label, "");
        update_badge(state);
        slide_to(state, (float)m3_dp(state->ctx->density, 24));
        return;
    }

    state->active = take_next(state);
    const m3_tpl_snackbar_host_item_t *item = &state->active->item;
    bool has_action = item->action_label[0] != '\0';
    m3_density_t d = state->ctx->density;
    lv_label_set_text_static(state->message, item->message);
    lv_label_set_text_static(state->action_label, item->action_label);
    lv_obj_set_hidden(state->action, !has_action);
    lv_obj_set_hidden(state->dismiss, !item->dismissible);
    const int32_t height = m3_dp(d, item->multiline ? 68 : 48);
    lv_obj_set_height(state->root, height);
    lv_obj_set_style_min_height(state->root, height, 0);
    lv_obj_set_style_pad_right(state->root, m3_dp(d, has_action || item->dismissible ? 8 : 16), 0);
    update_badge(state);
    size_action(state);
    lv_obj_set_hidden(state->root, false);
    state->slide.position = (float)m3_dp(d, 24);
    state->slide.velocity = 0.0f;
    slide_to(state, 0.0f);

    if (item->timeout_ms) {
        lv_timer_set_period(state->timeout, item->timeout_ms);
        lv_timer_reset(state->timeout);
        lv_timer_resume(state->timeout);
    }
}

static bool finish(m3_tpl_snackbar_host_state_t *state, bool action) {
    entry_t *entry = state->active;
    if (!entry) {
        return false;
    }

    lv_timer_pause(state->timeout);
    state->active = NULL;
    const uint32_t now = lv_tick_get();
    if (state->action_ripple.active && !state->action_ripple.lifting) {
        m3_ripple_release(&state->action_ripple, now);
    }
    if (state->dismiss_ripple.active && !state->dismiss_ripple.lifting) {
        m3_ripple_release(&state->dismiss_ripple, now);
    }
    void (*callback)(void *) = action ? entry->item.action : entry->item.dismiss;
    void *user = entry->item.user;
    present_next(state);
    lv_free(entry);
    if (callback) {
        callback(user);
    }
    return true;
}

static void expire(lv_timer_t *timer) {
    (void)finish(lv_timer_get_user_data(timer), false);
}

static void control_event(lv_event_t *event) {
    m3_tpl_snackbar_host_state_t *state = lv_event_get_user_data(event);
    if (!state->ctx || !state->root) {
        return;
    }
    lv_obj_t *control = lv_event_get_current_target(event);
    const bool action = control == state->action;
    m3_ripple_t *ripple = action ? &state->action_ripple : &state->dismiss_ripple;
    const lv_color_t ink =
        action ? state->ctx->colors.inverse_primary : state->ctx->colors.inverse_on_surface;
    const lv_event_code_t code = lv_event_get_code(event);
    switch (code) {
    case LV_EVENT_PRESSED:
        if (state->active) {
            m3_ripple_press(ripple, lv_tick_get());
            wake_clock(state);
        }
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (ripple->active && !ripple->lifting) {
            m3_ripple_release(ripple, lv_tick_get());
            wake_clock(state);
        }
        break;
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        m3_focus_ring(control, state->ctx->density, ink, code == LV_EVENT_FOCUSED);
        break;
    case LV_EVENT_CLICKED:
        if (!lv_obj_is_hidden(control)) {
            (void)finish(state, action);
        }
        break;
    default:
        break;
    }
}

static void on_delete(lv_event_t *event) {
    m3_tpl_snackbar_host_state_t *state = lv_event_get_user_data(event);
    lv_obj_remove_event_cb(state->root, on_resize);
    if (state->action) {
        lv_obj_remove_event_cb(state->action, control_event);
    }
    if (state->dismiss) {
        lv_obj_remove_event_cb(state->dismiss, control_event);
    }
    if (state->timeout) {
        lv_timer_delete(state->timeout);
    }
    if (state->clock) {
        lv_timer_delete(state->clock);
    }
    if (state->active) {
        lv_label_set_text_static(state->message, "");
        lv_label_set_text_static(state->action_label, "");
        lv_free(state->active);
    }
    while (state->head) {
        entry_t *entry = state->head;
        state->head = entry->next;
        lv_free(entry);
    }
    *state = (m3_tpl_snackbar_host_state_t){0};
}

static lv_obj_t *make_control(m3_tpl_snackbar_host_state_t *state, m3_ripple_t *ripple) {
    m3_density_t d = state->ctx->density;
    lv_obj_t *control = m3_box(state->root);
    lv_obj_set_clickable(control, true);
    lv_obj_set_click_focusable(control, true);
    lv_obj_set_style_radius(control, m3_dp(d, 20), 0);
    lv_obj_set_style_clip_corner(control, true, 0);
    m3_ripple_init(ripple, control);
    lv_obj_add_event_cb(control, control_event, LV_EVENT_ALL, state);
    lv_group_t *group = lv_group_get_default();
    if (group) {
        lv_group_add_obj(group, control);
    }
    return control;
}

static lv_obj_t *make_label(lv_obj_t *parent, m3_density_t d, m3_type_role_t type, lv_color_t ink) {
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(label, ink, 0);
    m3_type_apply(label, d, type, false);
    return label;
}

lv_obj_t *m3_tpl_snackbar_host_create(lv_obj_t *parent, const m3_context_t *ctx,
                                      m3_tpl_snackbar_host_state_t *state,
                                      const m3_tpl_snackbar_host_cfg_t *cfg) {
    *state = (m3_tpl_snackbar_host_state_t){.ctx = ctx, .cfg = *cfg};
    lv_obj_t *root = state->root = m3_box(parent);
    m3_density_t d = ctx->density;
    lv_obj_set_size(root, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_hidden(root, true);
    lv_obj_set_style_bg_color(root, ctx->colors.inverse_surface, 0);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(root, m3_dp(d, 4), 0);
    lv_obj_set_style_pad_left(root, m3_dp(d, 16), 0);
    lv_obj_set_style_pad_right(root, m3_dp(d, 16), 0);
    lv_obj_set_style_pad_top(root, m3_dp(d, 4), 0);
    lv_obj_set_style_pad_bottom(root, m3_dp(d, 4), 0);
    lv_obj_set_style_pad_column(root, m3_dp(d, 4), 0);
    lv_obj_set_style_max_width(root, m3_dp(d, 600), 0);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    m3_elevation_apply(root, d, ctx->colors.shadow, M3_ELEVATION_6, false);

    state->message = make_label(root, d, M3_BODY_MEDIUM, ctx->colors.inverse_on_surface);
    lv_obj_set_flex_grow(state->message, 1);
    lv_obj_set_style_pad_top(state->message, 0, 0);
    lv_obj_set_style_pad_bottom(state->message, 0, 0);
    state->action = make_control(state, &state->action_ripple);
    lv_obj_set_height(state->action, m3_dp(d, 40));
    lv_obj_set_style_min_height(state->action, m3_dp(d, 40), 0);
    lv_obj_set_style_pad_top(state->action, 0, 0);
    lv_obj_set_style_pad_bottom(state->action, 0, 0);
    lv_obj_set_style_pad_left(state->action, 0, 0);
    lv_obj_set_style_pad_right(state->action, 0, 0);
    lv_obj_set_flex_flow(state->action, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(state->action, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    state->action_label = make_label(state->action, d, M3_LABEL_LARGE, ctx->colors.inverse_primary);
    lv_obj_set_style_text_align(state->action_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_pad_top(state->action_label, 0, 0);
    lv_obj_set_style_pad_bottom(state->action_label, 0, 0);

    state->badge = m3_box(root);
    lv_obj_set_size(state->badge, m3_dp(d, 20), m3_dp(d, 20));
    lv_obj_set_style_radius(state->badge, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(state->badge, ctx->colors.error, 0);
    lv_obj_set_style_bg_opa(state->badge, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_top(state->badge, 0, 0);
    lv_obj_set_style_pad_bottom(state->badge, 0, 0);
    lv_obj_set_style_pad_left(state->badge, 0, 0);
    lv_obj_set_style_pad_right(state->badge, 0, 0);
    lv_obj_set_clickable(state->badge, false);
    lv_obj_set_click_focusable(state->badge, false);
    state->badge_label = lv_label_create(state->badge);
    lv_obj_set_clickable(state->badge_label, false);
    lv_obj_set_style_base_dir(state->badge_label, LV_BASE_DIR_LTR, 0);
    m3_type_apply(state->badge_label, d, M3_LABEL_SMALL, false);
    lv_obj_set_style_text_color(state->badge_label, ctx->colors.on_error, 0);
    lv_obj_align(state->badge_label, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_hidden(state->badge, true);

    state->dismiss = make_control(state, &state->dismiss_ripple);
    lv_obj_set_size(state->dismiss, m3_dp(d, 40), m3_dp(d, 40));
    lv_obj_set_style_pad_top(state->dismiss, 0, 0);
    lv_obj_set_style_pad_bottom(state->dismiss, 0, 0);
    lv_obj_set_style_pad_left(state->dismiss, 0, 0);
    lv_obj_set_style_pad_right(state->dismiss, 0, 0);
    lv_obj_t *close = lv_image_create(state->dismiss);
    (void)m3_material_symbol_apply(close, M3_MATERIAL_SYMBOL_CLOSE, d,
                                   ctx->colors.inverse_on_surface);
    lv_obj_align(close, LV_ALIGN_CENTER, 0, 0);

    lv_obj_add_event_cb(root, on_resize, LV_EVENT_SIZE_CHANGED, state);
    lv_obj_add_event_cb(root, on_delete, LV_EVENT_DELETE, state);
    state->timeout = lv_timer_create(expire, 1, state);
    state->clock = lv_timer_create(tick, 16, state);
    if (!state->timeout || !state->clock) {
        lv_obj_delete(root);
        return NULL;
    }
    lv_timer_pause(state->timeout);
    lv_timer_pause(state->clock);
    state->slide.position = (float)m3_dp(d, 24);
    return root;
}

void m3_tpl_snackbar_host_sync(m3_tpl_snackbar_host_state_t *state,
                               const m3_tpl_snackbar_host_cfg_t *cfg) {
    if (state->root) {
        state->cfg = *cfg;
        update_badge(state);
    }
}

bool m3_tpl_snackbar_host_enqueue(m3_tpl_snackbar_host_state_t *state,
                                  const m3_tpl_snackbar_host_item_t *item) {
    if (!state->root || (state->cfg.max_pending && state->pending >= state->cfg.max_pending)) {
        return false;
    }
    entry_t *entry = copy_entry(item);
    if (!entry) {
        return false;
    }
    if (state->tail) {
        state->tail->next = entry;
    } else {
        state->head = entry;
    }
    state->tail = entry;
    ++state->pending;
    if (!state->active) {
        present_next(state);
    } else {
        update_badge(state);
    }
    return true;
}

bool m3_tpl_snackbar_host_dismiss(m3_tpl_snackbar_host_state_t *state) {
    return finish(state, false);
}

void m3_tpl_snackbar_host_destroy(m3_tpl_snackbar_host_state_t *state) {
    if (state->root) {
        lv_obj_delete(state->root);
    }
}

static void free_demo(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

void m3_tpl_snackbar_host_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    const struct {
        const char *heading;
        m3_tpl_snackbar_host_order_t order;
        m3_tpl_snackbar_host_item_t items[3];
    } examples[] = {
        {"Arrival order",
         M3_SNACKBAR_HOST_FIFO,
         {{.message = "Draft moved to trash", .dismissible = true},
          {.message = "Changes saved", .timeout_ms = 4000, .dismissible = true},
          {.message = "Export complete", .timeout_ms = 4000, .dismissible = true}}},
        {"Priority order",
         M3_SNACKBAR_HOST_PRIORITY,
         {{.message = "You're offline.\nUploads will resume on reconnect.",
           .action_label = "OK",
           .dismissible = true,
           .multiline = true},
          {.message = "Preferences saved", .timeout_ms = 4000, .dismissible = true},
          {.message = "Storage is almost full",
           .timeout_ms = 6000,
           .priority = 10,
           .dismissible = true}}},
    };

    for (size_t i = 0; i < sizeof(examples) / sizeof(examples[0]); ++i) {
        m3_tpl_snackbar_host_state_t *state = lv_malloc(sizeof(*state));
        if (!state) {
            continue;
        }
        lv_obj_t *section = m3_box(stage);
        m3_density_t d = ctx->density;
        lv_obj_set_size(section, lv_pct(100), LV_SIZE_CONTENT);
        lv_obj_set_style_pad_bottom(section, m3_dp(d, 12), 0);
        lv_obj_set_style_pad_row(section, m3_dp(d, 8), 0);
        lv_obj_set_flex_flow(section, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(section, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_t *heading = make_label(section, d, M3_TITLE_SMALL, ctx->colors.on_surface);
        lv_obj_set_width(heading, lv_pct(100));
        lv_label_set_text_static(heading, examples[i].heading);

        const m3_tpl_snackbar_host_cfg_t cfg = {.order = examples[i].order, .queue_badge = true};
        lv_obj_t *root = m3_tpl_snackbar_host_create(section, ctx, state, &cfg);
        if (!root) {
            lv_obj_delete(section);
            lv_free(state);
            continue;
        }
        lv_obj_add_event_cb(root, free_demo, LV_EVENT_DELETE, state);
        for (size_t j = 0; j < sizeof(examples[i].items) / sizeof(examples[i].items[0]); ++j) {
            (void)m3_tpl_snackbar_host_enqueue(state, &examples[i].items[j]);
        }
    }
}

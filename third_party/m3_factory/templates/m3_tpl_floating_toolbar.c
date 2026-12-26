#include "m3_tpl_floating_toolbar.h"

struct m3_floating_toolbar_item {
    m3_tpl_floating_toolbar_state_t *toolbar;
    lv_obj_t *root, *overlay, *icon, *label;
    m3_ripple_t ripple;
    lv_color_t ink;
    void (*activate)(void *user);
    void *user;
    bool pressed, hovered, focused, interactive;
};

static lv_obj_t *box(lv_obj_t *parent) {
    lv_obj_t *obj = m3_box(parent);
    if (obj != NULL) {
        lv_obj_set_scrollable(obj, false);
        lv_obj_set_clickable(obj, false);
        lv_obj_set_click_focusable(obj, false);
        lv_obj_set_style_pad_all(obj, 0, 0);
        lv_obj_set_style_border_width(obj, 0, 0);
    }
    return obj;
}

static float unit_interval(float value) {
    if (value < 0.0f) {
        return 0.0f;
    }
    if (value > 1.0f) {
        return 1.0f;
    }
    return value;
}

static void wake(m3_tpl_floating_toolbar_state_t *state) {
    state->last_tick = lv_tick_get();
    lv_timer_resume(state->clock);
}

static void paint_interaction(m3_floating_toolbar_item_t *item) {
    m3_interaction_t interaction = M3_REST;
    if (item->pressed) {
        interaction = M3_PRESS;
    } else if (item->focused) {
        interaction = M3_FOCUS;
    } else if (item->hovered) {
        interaction = M3_HOVER;
    }
    lv_obj_set_style_bg_opa(item->overlay, m3_state_alpha(interaction), 0);
    const m3_context_t *ctx = item->toolbar->ctx;
    m3_focus_ring(item->root, ctx->density, ctx->colors.outline, item->focused);
}

static void item_event(lv_event_t *event) {
    m3_floating_toolbar_item_t *item = lv_event_get_user_data(event);
    m3_tpl_floating_toolbar_state_t *state = item->toolbar;
    switch (lv_event_get_code(event)) {
    case LV_EVENT_PRESSED:
        if (!item->interactive) {
            return;
        }
        item->pressed = true;
        m3_ripple_press(&item->ripple, lv_tick_get());
        wake(state);
        break;
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (item->pressed) {
            item->pressed = false;
            m3_ripple_release(&item->ripple, lv_tick_get());
            wake(state);
        }
        break;
    case LV_EVENT_FOCUSED:
        item->focused = true;
        break;
    case LV_EVENT_DEFOCUSED:
        item->focused = false;
        break;
    case LV_EVENT_HOVER_OVER:
        item->hovered = true;
        break;
    case LV_EVENT_HOVER_LEAVE:
        item->hovered = false;
        break;
    case LV_EVENT_CLICKED:
        if (item->interactive && item->activate != NULL) {
            item->activate(item->user);
        }
        return;
    default:
        return;
    }
    paint_interaction(item);
}

static bool create_item(m3_tpl_floating_toolbar_state_t *state, m3_floating_toolbar_item_t *item,
                        lv_obj_t *parent) {
    item->toolbar = state;
    item->root = box(parent);
    if (item->root == NULL) {
        return false;
    }
    lv_obj_set_hidden(item->root, true);
    lv_obj_set_style_radius(item->root, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_clip_corner(item->root, true, 0);
    item->overlay = box(item->root);
    if (item->overlay == NULL) {
        return false;
    }
    lv_obj_set_size(item->overlay, lv_pct(100), lv_pct(100));
    m3_ripple_init(&item->ripple, item->root);
    item->icon = lv_image_create(item->root);
    if (item->icon == NULL) {
        return false;
    }
    lv_obj_set_clickable(item->icon, false);
    lv_obj_set_scrollable(item->icon, false);
    lv_obj_set_hidden(item->icon, true);
    lv_obj_center(item->icon);
    item->label = lv_label_create(item->root);
    if (item->label == NULL) {
        return false;
    }
    lv_obj_set_clickable(item->label, false);
    lv_obj_center(item->label);
    lv_obj_add_event_cb(item->root, item_event, LV_EVENT_ALL, item);
    lv_group_t *group = lv_group_get_default();
    if (group != NULL) {
        lv_group_add_obj(group, item->root);
    }
    return true;
}

static void release_items(m3_floating_toolbar_item_t *items, size_t count, bool delete_objects) {
    if (items == NULL) {
        return;
    }
    for (size_t i = 0; i < count; ++i) {
        lv_obj_t *obj = items[i].root;
        if (obj != NULL) {
            lv_obj_remove_event_cb(obj, item_event);
            if (delete_objects) {
                lv_obj_delete(obj);
            }
        }
    }
    lv_free(items);
}

static bool resize_items(m3_tpl_floating_toolbar_state_t *state, size_t count) {
    if (state->items != NULL && state->action_count == count) {
        return true;
    }
    if (count >= SIZE_MAX / sizeof(*state->items)) {
        return false;
    }
    m3_floating_toolbar_item_t *items = lv_malloc((count + 1U) * sizeof(*items));
    if (items == NULL) {
        return false;
    }
    for (size_t i = 0; i <= count; ++i) {
        items[i] = (m3_floating_toolbar_item_t){0};
        if (!create_item(state, &items[i], i == count ? state->root : state->bar)) {
            release_items(items, i + 1U, true);
            return false;
        }
    }
    release_items(state->items, state->action_count + 1U, true);
    state->items = items;
    state->action_count = count;
    state->fab = items[count].root;
    return true;
}

static void style_item(m3_floating_toolbar_item_t *item, const m3_floating_toolbar_action_t *action,
                       lv_color_t ink) {
    item->ink = ink;
    item->activate = action != NULL ? action->activate : NULL;
    item->user = action != NULL ? action->user : NULL;
    const char *text = action != NULL ? action->label : NULL;
    lv_label_set_text(item->label, text != NULL ? text : "");
    m3_type_apply(item->label, item->toolbar->ctx->density, M3_TITLE_MEDIUM, false);
    lv_obj_set_style_text_color(item->label, ink, 0);
    lv_obj_set_style_bg_color(item->overlay, ink, 0);
    bool symbol_shown = false;
    if (action != NULL && action->has_symbol) {
        symbol_shown = m3_material_symbol_apply_sized(item->icon, action->symbol,
                                                      item->toolbar->ctx->density, ink, 24.0f);
        if (symbol_shown) {
            lv_obj_center(item->icon);
        }
    }
    lv_obj_set_hidden(item->icon, !symbol_shown);
    lv_obj_set_hidden(item->label, symbol_shown);
    paint_interaction(item);
}

static void show_item(m3_floating_toolbar_item_t *item, bool visible, bool interactive) {
    if (!interactive && item->pressed) {
        item->pressed = false;
        m3_ripple_release(&item->ripple, lv_tick_get());
        wake(item->toolbar);
        paint_interaction(item);
    }
    item->interactive = interactive;
    lv_obj_set_clickable(item->root, interactive);
    lv_obj_set_click_focusable(item->root, interactive);
    lv_obj_set_hidden(item->root, !visible);
}

static void layout(m3_tpl_floating_toolbar_state_t *state) {
    m3_density_t density = state->ctx->density;
    int32_t cross = m3_dp(density, 64);
    int32_t action = m3_dp(density, 48);
    int32_t inset = m3_dp(density, 8);
    int32_t gap = m3_dp(density, 4);
    int32_t external = m3_dp(density, 16);
    int32_t count = (int32_t)state->action_count;
    int32_t expanded = count == 0 ? 0 : 2 * inset + count * action + (count - 1) * gap;
    int32_t collapsed = count != 0 && !state->has_fab ? 2 * inset + action : 0;
    float progress = unit_interval(state->expansion.position);
    int32_t bar = collapsed + (int32_t)((float)(expanded - collapsed) * progress + 0.5f);
    int32_t fab_offset = bar > 0 ? bar + gap : 0;
    int32_t length = state->has_fab ? fab_offset + cross : bar;
    int32_t major = state->docked ? lv_pct(100) : length;
    bool vertical = state->vertical;
    float shown = unit_interval(state->visibility.position);
    int32_t travel = (int32_t)((float)external * (1.0f - shown) + 0.5f);
    bool showing = shown > 0.0f && length > 0;
    bool entering = state->visibility.target > 0.0f;

    lv_obj_set_size(state->root, vertical ? cross : major, vertical ? major : cross);
    if (!state->docked) {
        lv_obj_align(state->root, vertical ? LV_ALIGN_RIGHT_MID : LV_ALIGN_BOTTOM_MID,
                     vertical ? -external : 0, vertical ? 0 : -external);
    }
    lv_obj_set_style_translate_x(state->root, vertical ? travel : 0, 0);
    lv_obj_set_style_translate_y(state->root, vertical ? 0 : travel, 0);
    lv_obj_set_style_opa(state->root, (lv_opa_t)(shown * (float)LV_OPA_COVER + 0.5f), 0);
    lv_obj_set_hidden(state->root, !showing);

    lv_obj_set_size(state->bar, vertical ? cross : bar, vertical ? bar : cross);
    lv_obj_set_hidden(state->bar, bar <= 0);
    for (size_t i = 0; i < state->action_count; ++i) {
        m3_floating_toolbar_item_t *item = &state->items[i];
        int32_t offset = inset + (int32_t)i * (action + gap);
        bool in_view = offset < bar - inset;
        bool fully_visible = offset + action <= bar - inset;
        lv_obj_set_size(item->root, action, action);
        lv_obj_set_pos(item->root, vertical ? inset : offset, vertical ? offset : inset);
        show_item(item, showing && in_view, showing && entering && fully_visible);
    }
    lv_obj_set_size(state->fab, cross, cross);
    lv_obj_set_pos(state->fab, vertical ? 0 : fab_offset, vertical ? fab_offset : 0);
    show_item(&state->items[state->action_count], showing && state->has_fab,
              showing && entering && state->has_fab);
}

static void toolbar_resized(lv_event_t *event) {
    m3_tpl_floating_toolbar_state_t *state = lv_event_get_user_data(event);
    if (state == NULL || state->resizing || state->root == NULL || state->bar == NULL ||
        state->ctx == NULL || state->items == NULL || state->fab == NULL) {
        return;
    }
    state->resizing = true;
    layout(state);
    state->resizing = false;
}

static void tick(lv_timer_t *timer) {
    m3_tpl_floating_toolbar_state_t *state = lv_timer_get_user_data(timer);
    uint32_t elapsed = lv_tick_elaps(state->last_tick);
    state->last_tick = lv_tick_get();
    float seconds = (float)elapsed / 1000.0f;
    bool moving = m3_spring_step(&state->expansion, seconds);
    moving = m3_spring_step(&state->visibility, seconds) || moving;
    layout(state);
    bool rippling = false;
    bool reduced = state->ctx->motion == M3_REDUCED;
    for (size_t i = 0; i <= state->action_count; ++i) {
        m3_floating_toolbar_item_t *item = &state->items[i];
        rippling = m3_ripple_tick(&item->ripple, state->last_tick, item->ink, reduced) || rippling;
    }
    if (!moving && !rippling) {
        lv_timer_pause(timer);
    }
}

static void deleted(lv_event_t *event) {
    m3_tpl_floating_toolbar_state_t *state = lv_event_get_user_data(event);
    lv_obj_t *root = state->root;
    lv_obj_t *parent = root != NULL ? lv_obj_get_parent(root) : NULL;
    if (state->size_event != NULL && root != NULL) {
        lv_obj_remove_event_dsc(root, state->size_event);
    }
    if (state->parent_size_event != NULL && parent != NULL) {
        lv_obj_remove_event_dsc(parent, state->parent_size_event);
    }
    if (state->clock != NULL) {
        lv_timer_delete(state->clock);
    }
    release_items(state->items, state->action_count + 1U, false);
    *state = (m3_tpl_floating_toolbar_state_t){0};
}

lv_obj_t *m3_tpl_floating_toolbar_create(lv_obj_t *parent, const m3_context_t *ctx,
                                         m3_tpl_floating_toolbar_state_t *state,
                                         const m3_tpl_floating_toolbar_cfg_t *cfg) {
    *state = (m3_tpl_floating_toolbar_state_t){.ctx = ctx, .root = box(parent)};
    if (state->root == NULL) {
        return NULL;
    }
    lv_obj_add_event_cb(state->root, deleted, LV_EVENT_DELETE, state);
    lv_obj_set_overflow_visible(state->root, true);
    state->bar = box(state->root);
    state->clock = lv_timer_create(tick, 16, state);
    if (state->bar == NULL || state->clock == NULL) {
        m3_tpl_floating_toolbar_destroy(state);
        return NULL;
    }
    lv_timer_pause(state->clock);
    lv_obj_set_style_clip_corner(state->bar, true, 0);
    m3_tpl_floating_toolbar_sync(state, cfg);
    if (state->items == NULL) {
        m3_tpl_floating_toolbar_destroy(state);
        return NULL;
    }
    state->size_event =
        lv_obj_add_event_cb(state->root, toolbar_resized, LV_EVENT_SIZE_CHANGED, state);
    if (state->size_event == NULL) {
        m3_tpl_floating_toolbar_destroy(state);
        return NULL;
    }
    lv_obj_t *parent_obj = lv_obj_get_parent(state->root);
    if (parent_obj != NULL) {
        state->parent_size_event =
            lv_obj_add_event_cb(parent_obj, toolbar_resized, LV_EVENT_SIZE_CHANGED, state);
        if (state->parent_size_event == NULL) {
            m3_tpl_floating_toolbar_destroy(state);
            return NULL;
        }
    }
    return state->root;
}

static void apply_shadow(lv_obj_t *obj, const m3_context_t *ctx, bool docked) {
    lv_obj_set_style_shadow_color(obj, ctx->colors.shadow, 0);
    lv_obj_set_style_shadow_width(obj, docked ? 0 : m3_dp(ctx->density, 12), 0);
    lv_obj_set_style_shadow_offset_y(obj, docked ? 0 : m3_dp(ctx->density, 4), 0);
    lv_obj_set_style_shadow_opa(obj, docked ? LV_OPA_TRANSP : LV_OPA_30, 0);
}

static void target(m3_spring_t *spring, float value, m3_motion_t motion, bool initial) {
    if (initial || motion == M3_REDUCED) {
        spring->position = value;
        spring->velocity = 0.0f;
    }
    m3_spring_target(spring, value, motion, M3_DEFAULT_SPATIAL);
}

void m3_tpl_floating_toolbar_sync(m3_tpl_floating_toolbar_state_t *state,
                                  const m3_tpl_floating_toolbar_cfg_t *cfg) {
    if (state->root == NULL || cfg == NULL) {
        return;
    }
    const m3_context_t *ctx = state->ctx;
    size_t count = cfg->actions != NULL ? cfg->action_count : 0;
    int32_t stride = m3_dp(ctx->density, 48) + m3_dp(ctx->density, 4);
    if (stride <= 0 || count > (size_t)((INT32_MAX / 2) / stride)) {
        return;
    }
    bool initial = state->items == NULL;
    if (!resize_items(state, count)) {
        return;
    }

    state->docked = cfg->docked;
    state->vertical = cfg->vertical;
    state->has_fab = cfg->fab != NULL;
    lv_obj_set_ignore_layout(state->root, !state->docked);
    if (state->docked) {
        lv_obj_align(state->root, LV_ALIGN_TOP_LEFT, 0, 0);
    } else {
        lv_obj_set_overflow_visible(lv_obj_get_parent(state->root), true);
    }

    bool vibrant = cfg->variant == M3_FLOATING_TOOLBAR_VIBRANT;
    lv_color_t fill = vibrant ? ctx->colors.primary_container : ctx->colors.surface_container;
    lv_color_t ink = vibrant ? ctx->colors.on_primary_container : ctx->colors.on_surface;
    lv_color_t fab_fill = vibrant ? ctx->colors.primary : ctx->colors.primary_container;
    lv_color_t fab_ink = vibrant ? ctx->colors.on_primary : ctx->colors.on_primary_container;
    lv_obj_set_style_bg_color(state->root, fill, 0);
    lv_obj_set_style_bg_opa(state->root, state->docked ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_color(state->bar, fill, 0);
    lv_obj_set_style_bg_opa(state->bar, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(state->bar, state->docked ? 0 : LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(state->fab, fab_fill, 0);
    lv_obj_set_style_bg_opa(state->fab, LV_OPA_COVER, 0);
    apply_shadow(state->bar, ctx, state->docked);
    apply_shadow(state->fab, ctx, state->docked);

    for (size_t i = 0; i < count; ++i) {
        style_item(&state->items[i], &cfg->actions[i], ink);
    }
    style_item(&state->items[count], cfg->fab, fab_ink);
    target(&state->expansion, cfg->collapsed ? 0.0f : 1.0f, ctx->motion, initial);
    target(&state->visibility, cfg->hidden ? 0.0f : 1.0f, ctx->motion, initial);
    layout(state);
    if (state->expansion.position != state->expansion.target || state->expansion.velocity != 0.0f ||
        state->visibility.position != state->visibility.target ||
        state->visibility.velocity != 0.0f) {
        wake(state);
    }
}

void m3_tpl_floating_toolbar_destroy(m3_tpl_floating_toolbar_state_t *state) {
    if (state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

static void free_preview(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void preview(lv_obj_t *parent, const m3_context_t *ctx,
                    const m3_tpl_floating_toolbar_cfg_t *cfg) {
    m3_tpl_floating_toolbar_state_t *state = lv_malloc(sizeof(*state));
    if (state == NULL) {
        return;
    }
    lv_obj_t *toolbar = m3_tpl_floating_toolbar_create(parent, ctx, state, cfg);
    if (toolbar != NULL) {
        lv_obj_add_event_cb(toolbar, free_preview, LV_EVENT_DELETE, state);
    } else {
        lv_free(state);
    }
}

static lv_obj_t *preview_card(lv_obj_t *stage, const m3_context_t *ctx, const char *title,
                              float height) {
    lv_obj_t *card = box(stage);
    lv_obj_set_size(card, lv_pct(100), m3_dp(ctx->density, height));
    lv_obj_set_overflow_visible(card, true);
    lv_obj_set_style_radius(card, m3_dp(ctx->density, 20), 0);
    lv_obj_set_style_bg_color(card, ctx->colors.surface_container_low, 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_t *caption = lv_label_create(card);
    lv_obj_set_clickable(caption, false);
    lv_label_set_text(caption, title);
    m3_type_apply(caption, ctx->density, M3_LABEL_MEDIUM, false);
    lv_obj_set_style_text_color(caption, ctx->colors.on_surface, 0);
    lv_obj_align(caption, LV_ALIGN_TOP_LEFT, m3_dp(ctx->density, 16), m3_dp(ctx->density, 2));
    return card;
}

void m3_tpl_floating_toolbar_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const m3_floating_toolbar_action_t actions[] = {
        {.symbol = M3_MATERIAL_SYMBOL_EDIT, .has_symbol = true},
        {.symbol = M3_MATERIAL_SYMBOL_CONTENT_COPY, .has_symbol = true},
        {.symbol = M3_MATERIAL_SYMBOL_SETTINGS, .has_symbol = true},
    };
    static const m3_floating_toolbar_action_t fab = {
        .symbol = M3_MATERIAL_SYMBOL_ADD,
        .has_symbol = true,
    };
    const m3_density_t d = ctx->density;
    lv_obj_t *row = box(stage);
    lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(row, m3_dp(d, 12), 0);

    lv_obj_t *left = box(row);
    lv_obj_set_width(left, lv_pct(42));
    lv_obj_set_height(left, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(left, LV_FLEX_FLOW_COLUMN);

    lv_obj_t *right = box(row);
    lv_obj_set_width(right, lv_pct(54));
    lv_obj_set_height(right, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(right, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(right, m3_dp(d, 4), 0);

    const m3_tpl_floating_toolbar_cfg_t vibrant = {
        .variant = M3_FLOATING_TOOLBAR_VIBRANT,
        .actions = actions,
        .action_count = 2,
        .fab = &fab,
        .vertical = true,
    };
    preview(preview_card(left, ctx, "Vibrant with FAB", 204.0f), ctx, &vibrant);

    const m3_tpl_floating_toolbar_cfg_t standard = {.actions = actions, .action_count = 3};
    preview(preview_card(right, ctx, "Standard toolbar", 100.0f), ctx, &standard);

    const m3_tpl_floating_toolbar_cfg_t collapsed = {
        .variant = M3_FLOATING_TOOLBAR_VIBRANT,
        .actions = actions,
        .action_count = 2,
        .fab = &fab,
        .collapsed = true,
    };
    preview(preview_card(right, ctx, "Collapsed toolbar", 100.0f), ctx, &collapsed);

    const m3_tpl_floating_toolbar_cfg_t docked = {
        .actions = actions,
        .action_count = 3,
        .docked = true,
    };
    preview(stage, ctx, &docked);
}

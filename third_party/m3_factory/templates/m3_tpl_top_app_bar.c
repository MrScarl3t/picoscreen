#include "m3_tpl_top_app_bar.h"

enum { ROW_DP = 64, CONTROL_DP = 48, EDGE_DP = 4, TITLE_INSET_DP = 16 };

static float unit(float value) {
    if (!(value > 0.0f)) {
        return 0.0f;
    }
    return value < 1.0f ? value : 1.0f;
}

static lv_opa_t opacity(float fraction) {
    return (lv_opa_t)((float)LV_OPA_COVER * unit(fraction) + 0.5f);
}

static m3_material_symbol_t symbol_for_icon(m3_top_app_bar_icon_t icon) {
    switch (icon) {
    case M3_TOP_APP_BAR_ICON_BACK:
        return M3_MATERIAL_SYMBOL_ARROW_BACK;
    case M3_TOP_APP_BAR_ICON_MENU:
        return M3_MATERIAL_SYMBOL_MENU;
    case M3_TOP_APP_BAR_ICON_SEARCH:
        return M3_MATERIAL_SYMBOL_SEARCH;
    case M3_TOP_APP_BAR_ICON_MORE:
        return M3_MATERIAL_SYMBOL_MORE_VERT;
    case M3_TOP_APP_BAR_ICON_NONE:
    default:
        return M3_MATERIAL_SYMBOL_MORE_VERT;
    }
}

static void control_event(lv_event_t *event) {
    lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST &&
        code != LV_EVENT_FOCUSED && code != LV_EVENT_DEFOCUSED && code != LV_EVENT_CLICKED) {
        return;
    }
    m3_top_app_bar_control_t *control = lv_event_get_user_data(event);
    if (code == LV_EVENT_FOCUSED || code == LV_EVENT_DEFOCUSED) {
        m3_focus_ring(control->hit, control->ctx->density, control->ctx->colors.primary,
                      code == LV_EVENT_FOCUSED);
    } else if (code == LV_EVENT_CLICKED) {
        if (control->action.activate != NULL) {
            control->action.activate(control->action.user);
        }
    } else {
        uint32_t now = lv_tick_get();
        if (code == LV_EVENT_PRESSED) {
            m3_ripple_press(&control->ripple, now);
        } else {
            m3_ripple_release(&control->ripple, now);
        }
        lv_timer_resume(control->clock);
    }
}

static void create_control(m3_tpl_top_app_bar_state_t *state, m3_top_app_bar_control_t *control,
                           lv_color_t ink) {
    m3_density_t d = state->ctx->density;
    control->ctx = state->ctx;
    control->clock = state->clock;
    control->ink = ink;
    control->hit = m3_box(state->root);
    lv_obj_set_size(control->hit, m3_dp(d, CONTROL_DP), m3_dp(d, CONTROL_DP));
    lv_obj_set_style_pad_all(control->hit, 0, 0);
    lv_obj_set_style_radius(control->hit, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_clip_corner(control->hit, true, 0);
    lv_obj_set_scrollable(control->hit, false);
    lv_obj_set_overflow_visible(control->hit, false);
    m3_ripple_init(&control->ripple, control->hit);
    control->glyph = lv_image_create(control->hit);
    lv_obj_center(control->glyph);
    lv_obj_set_clickable(control->glyph, false);
    lv_obj_set_scrollable(control->glyph, false);
    lv_obj_add_event_cb(control->hit, control_event, LV_EVENT_ALL, control);
}

static void sync_control(m3_top_app_bar_control_t *control, m3_top_app_bar_action_t action) {
    bool shown = action.icon != M3_TOP_APP_BAR_ICON_NONE;
    control->action = action;
    lv_obj_set_hidden(control->hit, !shown);
    lv_obj_set_clickable(control->hit, shown);
    lv_obj_set_click_focusable(control->hit, shown);
    if (shown && m3_material_symbol_apply(control->glyph, symbol_for_icon(action.icon),
                                          control->ctx->density, control->ink)) {
        lv_obj_center(control->glyph);
    }
    lv_obj_invalidate(control->glyph);
}

static void place_label(lv_obj_t *label, int32_t width, int32_t left, int32_t right, int32_t top) {
    int32_t available = width - left - right;
    lv_obj_set_width(label, available > 0 ? available : 0);
    lv_obj_align(label, LV_ALIGN_TOP_LEFT, left, top);
}

static void layout_titles(m3_tpl_top_app_bar_state_t *state) {
    m3_density_t d = state->ctx->density;
    int32_t width = lv_obj_get_content_width(state->root);
    int32_t inset = m3_dp(d, TITLE_INSET_DP);
    int32_t edge = m3_dp(d, EDGE_DP);
    int32_t row = m3_dp(d, ROW_DP);
    int32_t control = m3_dp(d, CONTROL_DP);
    int32_t left =
        state->navigation.action.icon == M3_TOP_APP_BAR_ICON_NONE ? inset : control + edge * 2;
    int32_t right = state->actions[0].action.icon == M3_TOP_APP_BAR_ICON_NONE ? inset : edge * 2;
    for (unsigned i = 0; i < M3_TOP_APP_BAR_MAX_ACTIONS; ++i) {
        if (state->actions[i].action.icon != M3_TOP_APP_BAR_ICON_NONE) {
            right += control;
        }
    }
    if (state->centered) {
        left = right = left > right ? left : right;
    }
    int32_t compact_line = m3_sp(d, m3_type(M3_TITLE_LARGE, false).line_height);
    place_label(state->title, width, left, right, (row - compact_line) / 2);

    if (state->expanded_height == row) {
        return;
    }
    float expanded = 1.0f - unit(state->collapse.position);
    int32_t title_line = m3_sp(d, m3_type(state->expanded_role, false).line_height);
    int32_t subtitle_line = m3_sp(d, m3_type(M3_BODY_MEDIUM, false).line_height);
    int32_t gap = m3_dp(d, 2);
    int32_t group = title_line + (state->has_subtitle ? subtitle_line + gap : 0);
    int32_t start = (row - title_line) / 2;
    int32_t end = state->expanded_height - inset - group;
    int32_t top = (int32_t)m3_lerp((float)start, (float)end, expanded);
    int32_t controls_bottom = (row + control) / 2;
    float clear = unit((float)(top - controls_bottom) / (float)(edge > 0 ? edge : 1));
    int32_t headline_left = (int32_t)m3_lerp((float)left, (float)inset, clear);
    int32_t headline_right = (int32_t)m3_lerp((float)right, (float)inset, clear);

    place_label(state->expanded_title, width, headline_left, headline_right, top);
    place_label(state->subtitle, width, headline_left, headline_right, top + title_line + gap);
    lv_obj_set_style_text_opa(state->title, opacity(1.0f - expanded), 0);
    lv_obj_set_style_text_opa(state->expanded_title, opacity(expanded), 0);
    lv_obj_set_style_text_opa(state->subtitle, opacity(expanded), 0);
}

static void apply_geometry(m3_tpl_top_app_bar_state_t *state) {
    int32_t row = m3_dp(state->ctx->density, ROW_DP);
    float collapsed = unit(state->collapse.position);
    float height = m3_lerp((float)state->expanded_height, (float)row, collapsed);
    int32_t rounded_height = (int32_t)(height + 0.5f);
    lv_obj_set_height(state->root, rounded_height);
    layout_titles(state);
}

static void apply_tone(m3_tpl_top_app_bar_state_t *state) {
    const m3_colors_t *colors = &state->ctx->colors;
    lv_color_t color =
        lv_color_mix(colors->surface_container, colors->surface, opacity(state->tone.position));
    lv_obj_set_style_bg_color(state->root, color, 0);
}

static void tick(lv_timer_t *clock) {
    m3_tpl_top_app_bar_state_t *state = lv_timer_get_user_data(clock);
    uint32_t now = lv_tick_get();
    uint32_t elapsed = now - state->last_tick;
    state->last_tick = now;
    float seconds = (float)(elapsed > 32 ? 32 : elapsed) / 1000.0f;
    float old_collapse = state->collapse.position;
    float old_tone = state->tone.position;
    bool active = m3_spring_step(&state->collapse, seconds);
    active |= m3_spring_step(&state->tone, seconds);
    if (state->collapse.position != old_collapse) {
        apply_geometry(state);
    }
    if (state->tone.position != old_tone) {
        apply_tone(state);
    }
    bool reduced = state->ctx->motion == M3_REDUCED;
    active |= m3_ripple_tick(&state->navigation.ripple, now, state->navigation.ink, reduced);
    for (unsigned i = 0; i < M3_TOP_APP_BAR_MAX_ACTIONS; ++i) {
        m3_top_app_bar_control_t *action = &state->actions[i];
        active |= m3_ripple_tick(&action->ripple, now, action->ink, reduced);
    }
    if (!active && state->collapse.position == state->collapse.target &&
        state->tone.position == state->tone.target) {
        lv_timer_pause(clock);
    }
}

static void bar_event(lv_event_t *event) {
    m3_tpl_top_app_bar_state_t *state = lv_event_get_user_data(event);
    if (lv_event_get_code(event) == LV_EVENT_DELETE) {
        lv_timer_delete(state->clock);
        *state = (m3_tpl_top_app_bar_state_t){0};
    } else if (state->initialized) {
        layout_titles(state);
    }
}

static lv_obj_t *create_label(lv_obj_t *parent, lv_color_t color) {
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_color(label, color, 0);
    lv_obj_set_clickable(label, false);
    return label;
}

lv_obj_t *m3_tpl_top_app_bar_create(lv_obj_t *parent, const m3_context_t *ctx,
                                    m3_tpl_top_app_bar_state_t *state,
                                    const m3_tpl_top_app_bar_cfg_t *cfg) {
    *state = (m3_tpl_top_app_bar_state_t){.ctx = ctx};
    state->root = m3_box(parent);
    if (state->root == NULL) {
        return NULL;
    }
    lv_obj_set_width(state->root, lv_pct(100));
    lv_obj_set_style_pad_all(state->root, 0, 0);
    lv_obj_set_style_border_width(state->root, 0, 0);
    lv_obj_set_style_bg_opa(state->root, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(state->root, false);
    lv_obj_set_clickable(state->root, false);
    lv_obj_set_overflow_visible(state->root, false);
    state->title = create_label(state->root, ctx->colors.on_surface);
    state->expanded_title = create_label(state->root, ctx->colors.on_surface);
    state->subtitle = create_label(state->root, ctx->colors.on_surface_variant);
    state->clock = lv_timer_create(tick, 16, state);
    create_control(state, &state->navigation, ctx->colors.on_surface);
    for (unsigned i = 0; i < M3_TOP_APP_BAR_MAX_ACTIONS; ++i) {
        create_control(state, &state->actions[i], ctx->colors.on_surface_variant);
    }
    lv_obj_add_event_cb(state->root, bar_event, LV_EVENT_SIZE_CHANGED, state);
    lv_obj_add_event_cb(state->root, bar_event, LV_EVENT_DELETE, state);
    m3_tpl_top_app_bar_sync(state, cfg);
    return state->root;
}

static void metrics(m3_tpl_top_app_bar_state_t *state, const m3_tpl_top_app_bar_cfg_t *cfg) {
    float height = ROW_DP;
    state->centered = cfg->variant == M3_TOP_APP_BAR_CENTERED;
    state->expanded_role = M3_HEADLINE_SMALL;
    bool flexible = cfg->variant == M3_TOP_APP_BAR_MEDIUM_FLEXIBLE ||
                    cfg->variant == M3_TOP_APP_BAR_LARGE_FLEXIBLE;
    state->has_subtitle = flexible && cfg->subtitle != NULL && cfg->subtitle[0] != '\0';
    switch (cfg->variant) {
    case M3_TOP_APP_BAR_MEDIUM:
        height = 112.0f;
        break;
    case M3_TOP_APP_BAR_LARGE:
        height = 152.0f;
        state->expanded_role = M3_HEADLINE_MEDIUM;
        break;
    case M3_TOP_APP_BAR_MEDIUM_FLEXIBLE:
        height = state->has_subtitle ? 136.0f : 112.0f;
        break;
    case M3_TOP_APP_BAR_LARGE_FLEXIBLE:
        height = state->has_subtitle ? 152.0f : 120.0f;
        state->expanded_role = M3_HEADLINE_MEDIUM;
        break;
    case M3_TOP_APP_BAR_SMALL:
    case M3_TOP_APP_BAR_CENTERED:
        break;
    }
    state->expanded_height = m3_dp(state->ctx->density, height);
}

void m3_tpl_top_app_bar_sync(m3_tpl_top_app_bar_state_t *state,
                             const m3_tpl_top_app_bar_cfg_t *cfg) {
    if (state->root == NULL) {
        return;
    }
    metrics(state, cfg);
    m3_density_t d = state->ctx->density;
    bool expandable = state->expanded_height > m3_dp(d, ROW_DP);
    const char *title = cfg->title != NULL ? cfg->title : "";
    lv_label_set_text(state->title, title);
    lv_label_set_text(state->expanded_title, title);
    lv_label_set_text(state->subtitle, state->has_subtitle ? cfg->subtitle : "");
    m3_type_apply(state->title, d, M3_TITLE_LARGE, false);
    m3_type_apply(state->expanded_title, d, state->expanded_role, false);
    m3_type_apply(state->subtitle, d, M3_BODY_MEDIUM, false);
    lv_obj_set_style_text_align(state->title,
                                state->centered ? LV_TEXT_ALIGN_CENTER : LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_opa(state->title, LV_OPA_COVER, 0);
    lv_obj_set_hidden(state->expanded_title, !expandable);
    lv_obj_set_hidden(state->subtitle, !state->has_subtitle);

    int32_t top = (m3_dp(d, ROW_DP) - m3_dp(d, CONTROL_DP)) / 2;
    int32_t edge = m3_dp(d, EDGE_DP);
    sync_control(&state->navigation, cfg->navigation);
    lv_obj_align(state->navigation.hit, LV_ALIGN_TOP_LEFT, edge, top);
    unsigned visible = 0;
    for (unsigned i = M3_TOP_APP_BAR_MAX_ACTIONS; i > 0; --i) {
        unsigned index = i - 1;
        m3_top_app_bar_control_t *action = &state->actions[index];
        sync_control(action, cfg->actions[index]);
        if (action->action.icon != M3_TOP_APP_BAR_ICON_NONE) {
            lv_obj_align(action->hit, LV_ALIGN_TOP_RIGHT,
                         -edge - m3_dp(d, (float)visible * (float)CONTROL_DP), top);
            ++visible;
        }
    }

    m3_motion_t motion = state->ctx->motion;
    float collapse = expandable ? unit(cfg->collapse) : 0.0f;
    float tone = cfg->scrolled || collapse > 0.0f ? 1.0f : 0.0f;
    if (!state->initialized || motion == M3_REDUCED || !expandable) {
        state->collapse.position = collapse;
        state->collapse.velocity = 0.0f;
    }
    if (!state->initialized || motion == M3_REDUCED) {
        state->tone.position = tone;
        state->tone.velocity = 0.0f;
    }
    m3_spring_target(&state->collapse, collapse, motion, M3_DEFAULT_SPATIAL);
    m3_spring_target(&state->tone, tone, motion, M3_FAST_EFFECTS);
    state->initialized = true;
    state->last_tick = lv_tick_get();
    apply_geometry(state);
    apply_tone(state);
    lv_timer_resume(state->clock);
}

void m3_tpl_top_app_bar_destroy(m3_tpl_top_app_bar_state_t *state) {
    if (state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

static void free_preview(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

typedef struct {
    m3_tpl_top_app_bar_state_t bar;
    m3_tpl_top_app_bar_cfg_t cfg;
} preview_t;

static void preview_back(void *user) {
    preview_t *preview = user;
    preview->cfg.collapse = 0.0f;
    preview->cfg.scrolled = false;
    m3_tpl_top_app_bar_sync(&preview->bar, &preview->cfg);
}

static void preview_toggle(void *user) {
    preview_t *preview = user;
    preview->cfg.collapse = preview->cfg.collapse > 0.0f ? 0.0f : 1.0f;
    preview->cfg.scrolled = preview->cfg.collapse > 0.0f;
    m3_tpl_top_app_bar_sync(&preview->bar, &preview->cfg);
}

void m3_tpl_top_app_bar_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const m3_tpl_top_app_bar_cfg_t examples[] = {
        {.variant = M3_TOP_APP_BAR_MEDIUM_FLEXIBLE,
         .title = "Collections",
         .subtitle = "Available offline"},
        {.variant = M3_TOP_APP_BAR_LARGE_FLEXIBLE,
         .title = "Reading list",
         .subtitle = "12 saved articles"},
    };
    lv_obj_set_style_pad_all(stage, 0, 0);
    for (unsigned i = 0; i < sizeof(examples) / sizeof(examples[0]); ++i) {
        preview_t *preview = lv_malloc(sizeof(*preview));
        if (preview == NULL) {
            return;
        }
        preview->cfg = examples[i];
        if (preview->cfg.variant != M3_TOP_APP_BAR_CENTERED) {
            preview->cfg.navigation = (m3_top_app_bar_action_t){
                .icon = i == 0 ? M3_TOP_APP_BAR_ICON_MENU : M3_TOP_APP_BAR_ICON_BACK,
                .activate = preview_back,
                .user = preview,
            };
        }
        preview->cfg.actions[0] =
            (m3_top_app_bar_action_t){M3_TOP_APP_BAR_ICON_MORE, preview_toggle, preview};
        if (preview->cfg.variant == M3_TOP_APP_BAR_CENTERED) {
            preview->cfg.actions[0].icon = M3_TOP_APP_BAR_ICON_SEARCH;
            preview->cfg.actions[1] =
                (m3_top_app_bar_action_t){M3_TOP_APP_BAR_ICON_MORE, preview_toggle, preview};
        }
        lv_obj_t *root = m3_tpl_top_app_bar_create(stage, ctx, &preview->bar, &preview->cfg);
        if (root == NULL) {
            lv_free(preview);
            continue;
        }
        lv_obj_add_event_cb(root, free_preview, LV_EVENT_DELETE, preview);
    }
}

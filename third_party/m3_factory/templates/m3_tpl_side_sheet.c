#include "m3_tpl_side_sheet.h"

struct m3_side_sheet_input {
    lv_indev_t *device;
    lv_group_t *previous;
    struct m3_side_sheet_input *next;
};

static m3_tpl_side_sheet_state_t *active_modals;

static void capture_input(m3_tpl_side_sheet_state_t *state) {
    lv_display_t *display = lv_obj_get_display(state->root);
    lv_group_add_obj(state->modal_group, state->cfg.dismiss ? state->close : state->panel);
    for (lv_indev_t *device = lv_indev_get_next(NULL); device; device = lv_indev_get_next(device)) {
        const lv_indev_type_t type = lv_indev_get_type(device);
        if (lv_indev_get_display(device) != display ||
            (type != LV_INDEV_TYPE_KEYPAD && type != LV_INDEV_TYPE_ENCODER)) {
            continue;
        }
        struct m3_side_sheet_input *input = lv_malloc(sizeof(*input));
        if (input == NULL) {
            continue;
        }
        *input = (struct m3_side_sheet_input){
            .device = device,
            .previous = lv_indev_get_group(device),
            .next = state->inputs,
        };
        state->inputs = input;
        lv_indev_set_group(device, state->modal_group);
    }
    state->next_modal = active_modals;
    active_modals = state;
    state->modal_active = true;
}

static void restore_input(m3_tpl_side_sheet_state_t *state) {
    m3_tpl_side_sheet_state_t **link = &active_modals;
    while (*link != state) {
        link = &(*link)->next_modal;
    }
    *link = state->next_modal;
    state->next_modal = NULL;

    while (state->inputs) {
        struct m3_side_sheet_input *input = state->inputs;
        state->inputs = input->next;
        /* A newer modal may still own the device when this sheet closes. */
        for (m3_tpl_side_sheet_state_t *modal = active_modals; modal; modal = modal->next_modal) {
            for (struct m3_side_sheet_input *other = modal->inputs; other; other = other->next) {
                if (other->device == input->device && other->previous == state->modal_group) {
                    other->previous = input->previous;
                }
            }
        }
        for (lv_indev_t *device = lv_indev_get_next(NULL); device;
             device = lv_indev_get_next(device)) {
            if (device == input->device && lv_indev_get_group(device) == state->modal_group) {
                lv_indev_set_group(device, input->previous);
                break;
            }
        }
        lv_free(input);
    }
    lv_group_remove_all_objs(state->modal_group);
    state->modal_active = false;
}

static void update_sheet(m3_tpl_side_sheet_state_t *state) {
    const bool modal = state->cfg.variant == M3_SIDE_SHEET_MODAL;
    const bool visible = state->cfg.open || state->moving;
    const bool trap = visible && modal;
    const bool anchor_right = (state->cfg.edge == M3_SIDE_SHEET_END) != state->cfg.rtl;
    const float progress = state->slide.position < 0.0f ? 0.0f : state->slide.position;
    const float reveal = progress > 1.0f ? 1.0f : progress;
    const int32_t available = lv_obj_get_content_width(state->root);
    const int32_t desired = m3_dp(state->ctx->density, modal ? 360.0f : 256.0f);
    const int32_t width = available < desired ? available : desired;
    const int32_t shown = (int32_t)((float)width * reveal + 0.5f);
    const int32_t x = anchor_right ? available - shown : shown - width;

    lv_obj_set_width(state->panel, width);
    lv_obj_set_x(state->panel, x);
    lv_obj_set_hidden(state->panel, !visible);
    lv_obj_set_hidden(state->barrier, !trap);
    lv_obj_set_clickable(state->barrier, trap);
    lv_obj_set_style_bg_opa(
        state->barrier, state->cfg.scrim ? (lv_opa_t)(reveal * (float)LV_OPA_40) : LV_OPA_TRANSP,
        0);

    if (trap && !state->modal_active) {
        lv_obj_move_foreground(state->root);
        capture_input(state);
    } else if (!trap && state->modal_active) {
        restore_input(state);
    }
}

static void wake_clock(m3_tpl_side_sheet_state_t *state) {
    if (!state->moving && !state->ripple.active) {
        state->last_tick = lv_tick_get();
    }
    lv_timer_resume(state->clock);
}

static void tick(lv_timer_t *timer) {
    m3_tpl_side_sheet_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    if (state->moving) {
        const float seconds = (float)(now - state->last_tick) / 1000.0f;
        state->moving = m3_spring_step(&state->slide, seconds);
        update_sheet(state);
    }
    state->last_tick = now;
    const bool ripple = m3_ripple_tick(&state->ripple, now, state->ctx->colors.primary,
                                       state->ctx->motion == M3_REDUCED);
    if (!state->moving && !ripple) {
        lv_timer_pause(timer);
    }
}

static void action_event(lv_event_t *event) {
    m3_tpl_side_sheet_state_t *state = lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_CLICKED && state->cfg.open && state->cfg.dismiss) {
        state->cfg.dismiss(state->cfg.user);
    } else if (lv_event_get_target(event) == state->close) {
        if (code == LV_EVENT_PRESSED) {
            wake_clock(state);
            m3_ripple_press(&state->ripple, lv_tick_get());
        } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
            m3_ripple_release(&state->ripple, lv_tick_get());
        } else if (code == LV_EVENT_FOCUSED || code == LV_EVENT_DEFOCUSED) {
            m3_focus_ring(state->close, state->ctx->density, state->ctx->colors.primary,
                          code == LV_EVENT_FOCUSED);
        }
    }
}

static void root_event(lv_event_t *event) {
    m3_tpl_side_sheet_state_t *state = lv_event_get_user_data(event);
    if (lv_event_get_target(event) != state->root) {
        return;
    }
    if (lv_event_get_code(event) == LV_EVENT_SIZE_CHANGED) {
        update_sheet(state);
    } else if (lv_event_get_code(event) == LV_EVENT_DELETE) {
        /* The owner can free state before LVGL deletes the root's children. */
        lv_obj_remove_event_cb(state->close, action_event);
        lv_obj_remove_event_cb(state->barrier, action_event);
        if (state->modal_active) {
            restore_input(state);
        }
        lv_timer_delete(state->clock);
        lv_group_delete(state->modal_group);
        *state = (m3_tpl_side_sheet_state_t){0};
    }
}

lv_obj_t *m3_tpl_side_sheet_create(lv_obj_t *parent, const m3_context_t *ctx,
                                   m3_tpl_side_sheet_state_t *state,
                                   const m3_tpl_side_sheet_cfg_t *cfg) {
    const m3_density_t density = ctx->density;
    *state = (m3_tpl_side_sheet_state_t){.ctx = ctx};
    state->root = m3_box(parent);
    lv_obj_set_size(state->root, lv_pct(100), lv_pct(100));
    lv_obj_align(state->root, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_set_floating(state->root, true);
    lv_obj_set_scrollable(state->root, false);
    lv_obj_set_clickable(state->root, false);
    lv_obj_set_click_focusable(state->root, false);
    lv_obj_set_overflow_visible(state->root, false);
    lv_obj_set_style_base_dir(state->root, LV_BASE_DIR_LTR, 0);

    state->barrier = m3_box(state->root);
    lv_obj_set_size(state->barrier, lv_pct(100), lv_pct(100));
    lv_obj_set_click_focusable(state->barrier, false);
    lv_obj_set_scrollable(state->barrier, false);
    lv_obj_set_scroll_chain_hor(state->barrier, false);
    lv_obj_set_scroll_chain_ver(state->barrier, false);
    lv_obj_set_style_bg_color(state->barrier, ctx->colors.scrim, 0);

    state->panel = m3_box(state->root);
    lv_obj_set_height(state->panel, lv_pct(100));
    lv_obj_align(state->panel, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_set_clickable(state->panel, true);
    lv_obj_set_click_focusable(state->panel, false);
    lv_obj_set_scrollable(state->panel, false);
    lv_obj_set_scroll_chain_hor(state->panel, false);
    lv_obj_set_scroll_chain_ver(state->panel, false);
    lv_obj_set_style_pad_all(state->panel, m3_dp(density, 16), 0);
    lv_obj_set_style_pad_row(state->panel, m3_dp(density, 16), 0);
    lv_obj_set_style_bg_opa(state->panel, LV_OPA_COVER, 0);
    lv_obj_set_flex_flow(state->panel, LV_FLEX_FLOW_COLUMN);

    state->header = m3_box(state->panel);
    lv_obj_set_size(state->header, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(state->header, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(state->header, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(state->header, m3_dp(density, 8), 0);
    lv_obj_set_overflow_visible(state->header, true);
    lv_obj_set_ext_draw_size(state->header, m3_dp(density, 8));
    lv_obj_refresh_ext_draw_size(state->header);
    lv_obj_set_ext_draw_size(state->root, m3_dp(density, 8));
    lv_obj_refresh_ext_draw_size(state->root);

    state->title = lv_label_create(state->header);
    lv_obj_set_flex_grow(state->title, 1);
    lv_obj_set_style_text_color(state->title, ctx->colors.on_surface, 0);
    m3_type_apply(state->title, density, M3_TITLE_LARGE, false);

    state->close = m3_box(state->header);
    lv_obj_set_size(state->close, m3_dp(density, 48), m3_dp(density, 48));
    lv_obj_set_style_radius(state->close, m3_dp(density, 24), 0);
    lv_obj_set_clickable(state->close, true);
    lv_obj_set_click_focusable(state->close, true);
    lv_obj_set_scrollable(state->close, false);
    m3_ripple_init(&state->ripple, state->close);
    lv_obj_t *icon = lv_image_create(state->close);
    (void)m3_material_symbol_apply(icon, M3_MATERIAL_SYMBOL_CLOSE, density,
                                   ctx->colors.on_surface_variant);
    lv_obj_center(icon);

    state->content = m3_box(state->panel);
    lv_obj_set_width(state->content, lv_pct(100));
    lv_obj_set_flex_grow(state->content, 1);
    lv_obj_set_scroll_dir(state->content, LV_DIR_VER);
    lv_obj_set_scroll_chain_hor(state->content, false);
    lv_obj_set_scroll_chain_ver(state->content, false);

    state->modal_group = lv_group_create();
    state->clock = lv_timer_create(tick, 16, state);
    lv_timer_pause(state->clock);
    lv_obj_add_event_cb(state->root, root_event, LV_EVENT_SIZE_CHANGED, state);
    lv_obj_add_event_cb(state->root, root_event, LV_EVENT_DELETE, state);
    lv_obj_add_event_cb(state->barrier, action_event, LV_EVENT_CLICKED, state);
    lv_obj_add_event_cb(state->close, action_event, LV_EVENT_ALL, state);
    state->slide.position = cfg->open ? 1.0f : 0.0f;
    m3_tpl_side_sheet_sync(state, cfg);
    return state->root;
}

void m3_tpl_side_sheet_sync(m3_tpl_side_sheet_state_t *state, const m3_tpl_side_sheet_cfg_t *cfg) {
    if (state->root == NULL) {
        return;
    }
    const bool had_close = state->cfg.dismiss != NULL;
    state->cfg = *cfg;
    const bool has_close = cfg->dismiss != NULL;
    const float target = cfg->open ? 1.0f : 0.0f;
    const m3_context_t *ctx = state->ctx;
    lv_label_set_text(state->title, cfg->title ? cfg->title : "");
    lv_obj_set_hidden(state->close, !has_close);
    lv_obj_set_style_base_dir(state->panel, cfg->rtl ? LV_BASE_DIR_RTL : LV_BASE_DIR_LTR, 0);
    lv_obj_set_style_bg_color(state->panel,
                              cfg->variant == M3_SIDE_SHEET_MODAL
                                  ? ctx->colors.surface_container_high
                                  : ctx->colors.surface_container_low,
                              0);
    const bool is_modal = cfg->variant == M3_SIDE_SHEET_MODAL;
    lv_obj_set_overflow_visible(state->panel, true);
    m3_elevation_apply(state->panel, ctx->density, ctx->colors.shadow, M3_ELEVATION_6, !is_modal);
    if (state->modal_active && had_close != has_close) {
        lv_group_remove_all_objs(state->modal_group);
        lv_group_add_obj(state->modal_group, has_close ? state->close : state->panel);
    }

    if (ctx->motion == M3_REDUCED || target != state->slide.target) {
        m3_spring_target(&state->slide, target, ctx->motion, M3_DEFAULT_SPATIAL);
        if (ctx->motion == M3_REDUCED) {
            state->slide.position = target;
            state->slide.velocity = 0.0f;
        }
        if (state->slide.position != target || state->slide.velocity != 0.0f) {
            wake_clock(state);
            state->moving = true;
        } else {
            state->moving = false;
        }
    }
    update_sheet(state);
}

void m3_tpl_side_sheet_destroy(m3_tpl_side_sheet_state_t *state) {
    if (state->root) {
        lv_obj_delete(state->root);
    }
}

static void demo_free(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void demo_close(void *user) {
    m3_tpl_side_sheet_state_t *state = user;
    m3_tpl_side_sheet_cfg_t cfg = state->cfg;
    cfg.open = false;
    m3_tpl_side_sheet_sync(state, &cfg);
}

static void demo_toggle(lv_event_t *event) {
    m3_tpl_side_sheet_state_t *state = lv_event_get_user_data(event);
    m3_tpl_side_sheet_cfg_t cfg = state->cfg;
    cfg.open = !cfg.open;
    m3_tpl_side_sheet_sync(state, &cfg);
}

void m3_tpl_side_sheet_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    const m3_density_t density = ctx->density;
    const int32_t shadow_extent = m3_dp(density, 8);
    lv_obj_t *layout = m3_box(stage);
    lv_obj_set_size(layout, lv_pct(100), lv_pct(100));
    lv_obj_set_flex_flow(layout, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(layout, m3_dp(density, 8), 0);
    lv_obj_set_ext_draw_size(layout, shadow_extent);
    lv_obj_refresh_ext_draw_size(layout);
    lv_obj_t *triggers = m3_box(layout);
    lv_obj_set_size(triggers, lv_pct(100), m3_dp(density, 24));
    lv_obj_set_flex_flow(triggers, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(triggers, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(triggers, m3_dp(density, 12), 0);
    lv_obj_t *columns = m3_box(layout);
    lv_obj_set_size(columns, lv_pct(100), 0);
    lv_obj_set_flex_grow(columns, 1);
    lv_obj_set_flex_flow(columns, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(columns, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(columns, m3_dp(density, 12), 0);
    lv_obj_set_ext_draw_size(columns, shadow_extent);
    lv_obj_refresh_ext_draw_size(columns);
    for (unsigned index = 0; index < 2; ++index) {
        const bool modal = index == 0;
        m3_tpl_side_sheet_state_t *state = lv_malloc(sizeof(*state));
        if (state == NULL) {
            return;
        }
        lv_obj_t *trigger = lv_label_create(triggers);
        lv_obj_set_size(trigger, 0, LV_SIZE_CONTENT);
        lv_obj_set_flex_grow(trigger, 1);
        lv_label_set_text(trigger, modal ? "Print settings" : "Layer preview");
        lv_obj_set_style_text_color(trigger, ctx->colors.primary, 0);
        lv_obj_set_style_text_align(trigger, modal ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_RIGHT, 0);
        m3_type_apply(trigger, density, M3_LABEL_LARGE, false);
        lv_obj_set_clickable(trigger, true);
        lv_obj_add_event_cb(trigger, demo_toggle, LV_EVENT_CLICKED, state);

        lv_obj_t *viewport = m3_box(columns);
        lv_obj_set_size(viewport, 0, lv_pct(100));
        lv_obj_set_flex_grow(viewport, 1);
        lv_obj_set_scrollable(viewport, false);
        lv_obj_set_style_bg_color(viewport, ctx->colors.surface, 0);
        lv_obj_set_style_bg_opa(viewport, LV_OPA_COVER, 0);
        lv_obj_set_ext_draw_size(viewport, shadow_extent);
        lv_obj_refresh_ext_draw_size(viewport);

        const m3_tpl_side_sheet_cfg_t cfg = {
            .variant = modal ? M3_SIDE_SHEET_MODAL : M3_SIDE_SHEET_DOCKED,
            .edge = modal ? M3_SIDE_SHEET_END : M3_SIDE_SHEET_START,
            .title = modal ? "Print settings" : "Layers",
            .dismiss = demo_close,
            .user = state,
            .open = true,
            .scrim = modal,
        };
        lv_obj_t *root = m3_tpl_side_sheet_create(viewport, ctx, state, &cfg);
        lv_obj_add_event_cb(root, demo_free, LV_EVENT_DELETE, state);
        lv_obj_t *summary = lv_label_create(state->content);
        lv_obj_set_width(summary, lv_pct(100));
        lv_label_set_text(summary, modal ? "Quality\nSupports and adhesion"
                                         : "Top surface\nInfill\nFirst layer");
        lv_obj_set_style_text_color(summary, ctx->colors.on_surface_variant, 0);
        m3_type_apply(summary, density, M3_BODY_MEDIUM, false);
    }
}

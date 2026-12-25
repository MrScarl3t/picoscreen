#include "m3_tpl_list_item.h"

#include <math.h>

static int32_t smaller(int32_t first, int32_t second) {
    return first < second ? first : second;
}

static float minimum_height(m3_list_item_lines_t lines) {
    switch (lines) {
    case M3_LIST_ITEM_THREE_LINES:
        return 88.0f;
    case M3_LIST_ITEM_TWO_LINES:
        return 72.0f;
    default:
        return 56.0f;
    }
}

static int32_t slot_width(m3_density_t density, m3_list_item_slot_kind_t kind) {
    switch (kind) {
    case M3_LIST_ITEM_SLOT_ICON:
        return m3_dp(density, 20.0f);
    case M3_LIST_ITEM_SLOT_AVATAR:
        return m3_dp(density, 40.0f);
    case M3_LIST_ITEM_SLOT_IMAGE:
    case M3_LIST_ITEM_SLOT_TEXT:
        return m3_dp(density, 56.0f);
    default:
        return 0;
    }
}

static bool can_activate(const m3_tpl_list_item_state_t *state) {
    return state->cfg.interactive && !state->cfg.disabled;
}

static lv_obj_t *make_box(lv_obj_t *parent) {
    lv_obj_t *obj = m3_box(parent);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_click_focusable(obj, false);
    lv_obj_set_scrollable(obj, false);
    return obj;
}

static lv_obj_t *make_text(lv_obj_t *parent) {
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_width(label, lv_pct(100));
    lv_obj_set_clickable(label, false);
    return label;
}

static m3_list_item_slot_view_t make_slot(lv_obj_t *parent) {
    m3_list_item_slot_view_t slot;
    slot.box = make_box(parent);
    slot.label = make_text(slot.box);
    slot.image = lv_image_create(slot.box);
    lv_obj_set_clickable(slot.image, false);
    lv_obj_set_size(slot.image, lv_pct(100), lv_pct(100));
    lv_image_set_inner_align(slot.image, LV_IMAGE_ALIGN_CONTAIN);
    lv_obj_center(slot.image);
    lv_obj_center(slot.label);
    lv_label_set_long_mode(slot.label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_clip_corner(slot.box, true, 0);
    return slot;
}

static void sync_slot(m3_tpl_list_item_state_t *state, m3_list_item_slot_view_t *view,
                      const m3_list_item_slot_t *slot, bool trailing) {
    const m3_context_t *ctx = state->ctx;
    const bool avatar = slot->kind == M3_LIST_ITEM_SLOT_AVATAR;
    const bool artwork = slot->kind == M3_LIST_ITEM_SLOT_IMAGE;
    const bool metadata = slot->kind == M3_LIST_ITEM_SLOT_TEXT;
    const bool symbol =
        slot->has_symbol && slot->kind != M3_LIST_ITEM_SLOT_NONE && !avatar && !metadata;
    const bool has_image = slot->image != NULL && !metadata && slot->kind != M3_LIST_ITEM_SLOT_NONE;
    const bool show_picture = has_image || symbol;
    lv_color_t ink = state->ink;
    lv_color_t background = ctx->colors.surface_container_high;
    if (avatar) {
        background = ctx->colors.tertiary_container;
        ink = ctx->colors.on_tertiary_container;
    } else if (artwork) {
        ink = ctx->colors.on_surface_variant;
    } else if (metadata && !state->cfg.selected) {
        ink = ctx->colors.on_surface_variant;
    }
    if (state->cfg.disabled) {
        ink = ctx->colors.on_surface;
        background = ctx->colors.on_surface;
    }

    const int32_t radius = avatar    ? m3_dp(ctx->density, 20.0f)
                           : artwork ? m3_dp(ctx->density, 12.0f)
                                     : 0;
    lv_obj_set_style_radius(view->box, radius, 0);
    lv_obj_set_style_bg_color(view->box, background, 0);
    lv_obj_set_style_bg_opa(view->box,
                            avatar || artwork
                                ? (state->cfg.disabled ? M3_DISABLED_CONTAINER : LV_OPA_COVER)
                                : LV_OPA_TRANSP,
                            0);
    lv_obj_set_style_image_opa(view->image,
                               state->cfg.disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(view->label, ink, 0);
    lv_obj_set_style_text_opa(view->label, state->cfg.disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER,
                              0);
    lv_obj_set_style_text_align(
        view->label, metadata && trailing ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_CENTER, 0);
    m3_type_apply(view->label, ctx->density, metadata ? M3_LABEL_SMALL : M3_BODY_LARGE, false);
    lv_label_set_text(view->label, slot->text ? slot->text : "");
    lv_obj_set_hidden(view->label, show_picture);
    lv_obj_set_hidden(view->image, !show_picture);
    if (symbol) {
        const float glyph_dp = slot->kind == M3_LIST_ITEM_SLOT_ICON ? 20.0f : 24.0f;
        const bool applied =
            m3_material_symbol_apply_sized(view->image, slot->symbol, ctx->density, ink, glyph_dp);
        if (applied) {
            lv_obj_center(view->image);
        }
        lv_obj_set_hidden(view->image, !applied);
        lv_obj_set_hidden(view->label, applied);
    } else if (has_image) {
        lv_obj_set_size(view->image, lv_pct(100), lv_pct(100));
        lv_image_set_inner_align(view->image, LV_IMAGE_ALIGN_CONTAIN);
        lv_image_set_src(view->image, slot->image);
    }
}

static void layout_slot(const m3_list_item_slot_view_t *view, m3_list_item_slot_kind_t kind,
                        int32_t width) {
    lv_obj_set_hidden(view->box, width == 0);
    lv_obj_set_width(view->box, width);
    lv_obj_set_height(view->box, kind == M3_LIST_ITEM_SLOT_TEXT ? LV_SIZE_CONTENT : width);
}

static void layout_row(m3_tpl_list_item_state_t *state) {
    const m3_density_t density = state->ctx->density;
    const int32_t width = lv_obj_get_content_width(state->root);
    const int32_t edge = smaller(m3_dp(density, 16.0f), width > 0 ? width / 4 : 0);
    const int32_t inner = width > 0 ? width - 2 * edge : 0;
    const int32_t leading = slot_width(density, state->cfg.leading.kind);
    const int32_t trailing = slot_width(density, state->cfg.trailing.kind);
    const int32_t slots = (leading > 0 ? 1 : 0) + (trailing > 0 ? 1 : 0);
    const int32_t reserve = smaller(inner, m3_dp(density, 48.0f));
    const int32_t gap =
        slots > 0 ? smaller(m3_dp(density, 16.0f), (inner - reserve) / (2 * slots)) : 0;
    const int32_t budget = inner - reserve - slots * gap;
    int32_t lead_width = leading;
    int32_t trail_width = trailing;
    if (budget < leading + trailing) {
        lead_width = (int32_t)(((int64_t)budget * leading) / (leading + trailing));
        trail_width = budget - lead_width;
    }

    const int32_t used_gaps = (lead_width > 0 ? gap : 0) + (trail_width > 0 ? gap : 0);
    lv_obj_set_style_pad_hor(state->row, edge, 0);
    lv_obj_set_style_pad_column(state->row, gap, 0);
    layout_slot(&state->leading, state->cfg.leading.kind, lead_width);
    layout_slot(&state->trailing, state->cfg.trailing.kind, trail_width);
    lv_obj_set_width(state->text_column, inner - lead_width - trail_width - used_gaps);
}

static void row_size_changed(lv_event_t *event) {
    m3_tpl_list_item_state_t *state = lv_event_get_user_data(event);
    if (state->root) {
        lv_obj_set_height(state->root, lv_obj_get_height(state->row));
    }
}

static void effect_tick(lv_timer_t *timer) {
    m3_tpl_list_item_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float elapsed = (float)(now - state->last_tick) * 0.001f;
    state->last_tick = now;
    if (elapsed > 0.0f) {
        (void)m3_spring_step(&state->effect, fminf(elapsed, 0.05f));
    }
    const bool settled = fabsf(state->effect.position - state->effect.target) < 0.5f &&
                         fabsf(state->effect.velocity) < 0.5f;
    if (settled) {
        state->effect.position = state->effect.target;
        state->effect.velocity = 0.0f;
    }
    const float opacity = fminf(fmaxf(state->effect.position, 0.0f), (float)LV_OPA_COVER);
    lv_obj_set_style_bg_opa(state->face, (lv_opa_t)opacity, 0);
    (void)m3_ripple_tick(&state->ripple, now, state->ink, state->ctx->motion == M3_REDUCED);
    if (settled && !state->ripple.active) {
        lv_timer_pause(timer);
    }
}

static void update_effect(m3_tpl_list_item_state_t *state) {
    m3_interaction_t interaction = M3_REST;
    if (state->pressed) {
        interaction = M3_PRESS;
    } else if (state->focused) {
        interaction = M3_FOCUS;
    } else if (state->hover) {
        interaction = M3_HOVER;
    }
    const float alpha = interaction == M3_REST ? 0.0f : (float)m3_state_alpha(interaction);
    m3_spring_target(&state->effect, alpha, state->ctx->motion, M3_FAST_EFFECTS);
    m3_focus_ring(state->root, state->ctx->density, state->ctx->colors.primary, state->focused);
    if (state->ctx->motion == M3_REDUCED) {
        state->effect.position = alpha;
        state->effect.velocity = 0.0f;
    }
    state->last_tick = lv_tick_get();
    lv_timer_resume(state->clock);
    lv_timer_ready(state->clock);
}

static void root_event(lv_event_t *event) {
    m3_tpl_list_item_state_t *state = lv_event_get_user_data(event);
    if (lv_event_get_target(event) != state->root) {
        return;
    }
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_DELETE) {
        lv_timer_delete(state->clock);
        *state = (m3_tpl_list_item_state_t){0};
        return;
    }
    if (code == LV_EVENT_SIZE_CHANGED) {
        layout_row(state);
        return;
    }
    if (!can_activate(state)) {
        return;
    }
    switch (code) {
    case LV_EVENT_PRESSED:
        state->pressed = true;
        m3_ripple_press(&state->ripple, lv_tick_get());
        break;
    case LV_EVENT_PRESS_LOST:
    case LV_EVENT_RELEASED:
        state->pressed = false;
        m3_ripple_release(&state->ripple, lv_tick_get());
        break;
    case LV_EVENT_HOVER_OVER:
    case LV_EVENT_HOVER_LEAVE:
        state->hover = code == LV_EVENT_HOVER_OVER;
        break;
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        state->focused = code == LV_EVENT_FOCUSED;
        break;
    case LV_EVENT_CLICKED:
        if (state->cfg.activate) {
            state->cfg.activate(state->cfg.user);
        }
        return;
    default:
        return;
    }
    update_effect(state);
}

lv_obj_t *m3_tpl_list_item_create(lv_obj_t *parent, const m3_context_t *ctx,
                                  m3_tpl_list_item_state_t *state,
                                  const m3_tpl_list_item_cfg_t *cfg) {
    *state = (m3_tpl_list_item_state_t){.ctx = ctx};
    state->root = make_box(parent);
    lv_obj_set_width(state->root, lv_pct(100));
    lv_obj_set_height(state->root, m3_dp(ctx->density, minimum_height(cfg->lines)));
    lv_obj_set_overflow_visible(state->root, true);

    state->face = make_box(state->root);
    lv_obj_set_size(state->face, lv_pct(100), lv_pct(100));
    lv_obj_set_overflow_visible(state->face, false);
    lv_obj_set_style_clip_corner(state->face, true, 0);
    m3_ripple_init(&state->ripple, state->face);
    if (state->ripple.dot) {
        lv_obj_set_clickable(state->ripple.dot, false);
    }

    state->row = make_box(state->root);
    lv_obj_set_size(state->row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_ver(state->row, m3_dp(ctx->density, 8.0f), 0);
    lv_obj_set_flex_flow(state->row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(state->row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    state->leading = make_slot(state->row);
    state->text_column = make_box(state->row);
    lv_obj_set_height(state->text_column, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(state->text_column, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(state->text_column, m3_dp(ctx->density, 4.0f), 0);
    state->headline = make_text(state->text_column);
    state->supporting = make_text(state->text_column);
    state->trailing = make_slot(state->row);

    state->clock = lv_timer_create(effect_tick, 16, state);
    lv_timer_pause(state->clock);
    lv_obj_add_event_cb(state->row, row_size_changed, LV_EVENT_SIZE_CHANGED, state);
    lv_obj_add_event_cb(state->root, root_event, LV_EVENT_ALL, state);
    m3_tpl_list_item_sync(state, cfg);
    return state->root;
}

void m3_tpl_list_item_sync(m3_tpl_list_item_state_t *state, const m3_tpl_list_item_cfg_t *cfg) {
    if (!state->root) {
        return;
    }
    state->cfg = *cfg;
    const m3_context_t *ctx = state->ctx;
    const bool interactive = can_activate(state);
    const bool selected = cfg->selected && !cfg->disabled;
    const lv_color_t supporting =
        cfg->disabled || selected
            ? (cfg->disabled ? ctx->colors.on_surface : ctx->colors.on_secondary_container)
            : ctx->colors.on_surface_variant;
    const lv_opa_t content_opa = cfg->disabled ? M3_DISABLED_CONTENT : LV_OPA_COVER;
    state->ink = selected ? ctx->colors.on_secondary_container : ctx->colors.on_surface;
    lv_obj_set_style_bg_color(state->root,
                              selected
                                  ? ctx->colors.secondary_container
                                  : (cfg->selected ? ctx->colors.on_surface : ctx->colors.surface),
                              0);
    lv_obj_set_style_bg_opa(
        state->root, cfg->disabled && cfg->selected ? M3_DISABLED_CONTAINER : LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(state->face, state->ink, 0);
    lv_obj_set_style_min_height(state->row, m3_dp(ctx->density, minimum_height(cfg->lines)), 0);
    lv_obj_set_clickable(state->root, interactive);
    lv_obj_set_click_focusable(state->root, interactive);

    m3_type_apply(state->headline, ctx->density, M3_BODY_LARGE, false);
    m3_type_apply(state->supporting, ctx->density, M3_BODY_MEDIUM, false);
    lv_obj_set_style_text_color(state->headline, state->ink, 0);
    lv_obj_set_style_text_color(state->supporting, supporting, 0);
    lv_obj_set_style_text_opa(state->headline, content_opa, 0);
    lv_obj_set_style_text_opa(state->supporting, content_opa, 0);
    lv_label_set_text(state->headline, cfg->headline ? cfg->headline : "");
    lv_label_set_text(state->supporting, cfg->supporting ? cfg->supporting : "");
    lv_obj_set_hidden(state->supporting, cfg->lines == M3_LIST_ITEM_ONE_LINE || !cfg->supporting ||
                                             !cfg->supporting[0]);
    sync_slot(state, &state->leading, &cfg->leading, false);
    sync_slot(state, &state->trailing, &cfg->trailing, true);
    layout_row(state);

    if (interactive) {
        state->focused = lv_obj_has_state(state->root, LV_STATE_FOCUSED);
        update_effect(state);
    } else {
        state->pressed = false;
        state->hover = false;
        state->focused = false;
        state->effect = (m3_spring_t){0};
        state->ripple.active = false;
        state->ripple.lifting = false;
        if (state->ripple.dot) {
            lv_obj_set_hidden(state->ripple.dot, true);
        }
        lv_obj_set_style_bg_opa(state->face, LV_OPA_TRANSP, 0);
        m3_focus_ring(state->root, ctx->density, ctx->colors.primary, false);
        lv_timer_pause(state->clock);
    }
}

void m3_tpl_list_item_destroy(m3_tpl_list_item_state_t *state) {
    if (state && state->root) {
        lv_obj_delete(state->root);
    }
}

static void demo_release(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void demo_toggle(void *user) {
    m3_tpl_list_item_state_t *state = user;
    m3_tpl_list_item_cfg_t cfg = state->cfg;
    cfg.selected = !cfg.selected;
    m3_tpl_list_item_sync(state, &cfg);
}

void m3_tpl_list_item_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const m3_tpl_list_item_cfg_t rows[] = {
        {
            .headline = "Inbox",
            .leading = {.kind = M3_LIST_ITEM_SLOT_ICON,
                        .symbol = M3_MATERIAL_SYMBOL_MAIL,
                        .has_symbol = true},
            .trailing = {.kind = M3_LIST_ITEM_SLOT_TEXT, .text = "12 new"},
        },
        {
            .lines = M3_LIST_ITEM_TWO_LINES,
            .headline = "Maya Chen",
            .supporting = "Sent a note about the weekend trip",
            .leading = {.kind = M3_LIST_ITEM_SLOT_AVATAR, .text = "MC"},
            .trailing = {.kind = M3_LIST_ITEM_SLOT_ICON,
                         .symbol = M3_MATERIAL_SYMBOL_CHEVRON_RIGHT,
                         .has_symbol = true},
            .interactive = true,
        },
        {
            .lines = M3_LIST_ITEM_THREE_LINES,
            .headline = "Coastal trail",
            .supporting = "North entrance\nOpen until sunset",
            .leading = {.kind = M3_LIST_ITEM_SLOT_IMAGE,
                        .symbol = M3_MATERIAL_SYMBOL_IMAGE,
                        .has_symbol = true},
            .trailing = {.kind = M3_LIST_ITEM_SLOT_TEXT, .text = "4.2 km"},
            .interactive = true,
            .selected = true,
        },
        {
            .lines = M3_LIST_ITEM_TWO_LINES,
            .headline = "Offline maps",
            .supporting = "Available when connected",
            .leading = {.kind = M3_LIST_ITEM_SLOT_ICON,
                        .symbol = M3_MATERIAL_SYMBOL_DOWNLOAD,
                        .has_symbol = true},
            .interactive = true,
            .disabled = true,
        },
    };

    for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {
        m3_tpl_list_item_state_t *state = lv_malloc(sizeof(*state));
        if (state) {
            m3_tpl_list_item_cfg_t cfg = rows[i];
            cfg.activate = demo_toggle;
            cfg.user = state;
            lv_obj_t *root = m3_tpl_list_item_create(stage, ctx, state, &cfg);
            lv_obj_add_event_cb(root, demo_release, LV_EVENT_DELETE, state);
        }
    }
}

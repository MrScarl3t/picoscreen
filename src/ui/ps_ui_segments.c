/*
 * Purpose: segmented pill bars, chip labels, and status tags and badges.
 * Ownership: creates children of the caller's parent; caller owns the tree.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: borrowed LVGL objects; template state is freed with each widget.
 * Related: ui/ps_ui_util.h, ui/widgets/ps_ui_inputs.h
 */
#include "ui/ps_ui_util.h"

#include "m3_tpl_badge.h"
#include "m3_tpl_tabs.h"
#include "src/misc/lv_timer_private.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_m3.h"
#include "ui/widgets/ps_ui_widgets.h"

#include <string.h>

static const lv_style_const_prop_t s_chip_props[] = {
    LV_STYLE_CONST_BG_OPA(LV_OPA_COVER),
    LV_STYLE_CONST_BORDER_WIDTH(0),
    LV_STYLE_CONST_RADIUS(LV_RADIUS_CIRCLE),
    LV_STYLE_CONST_PROPS_END,
};
static LV_STYLE_CONST_INIT(s_chip_style, s_chip_props);

lv_obj_t *ps_ui_chip(lv_obj_t *parent, const char *text, ps_ui_m3_role_t bg_role,
                     ps_ui_m3_role_t fg_role) {
    lv_obj_t *chip = lv_obj_create(parent);
    if (!chip)
        return NULL;
    lv_obj_set_size(chip, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_scrollable(chip, false);
    lv_obj_set_clickable(chip, false);
    lv_obj_set_flex_flow(chip, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(chip, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_m3_style_apply_fill(chip, bg_role);
    lv_obj_add_style(chip, &s_chip_style, 0);
    ps_ui_pad(chip, ps_ui_m3_space(1), 0, 0);
    ps_ui_pad_horizontal(chip, ps_ui_m3_space(2));

    lv_obj_t *label = ps_ui_m3_label_create(chip, text ? text : "", PS_UI_M3_TEXT_CAPTION, fg_role);
    if (!label) {
        lv_obj_delete(chip);
        return NULL;
    }
    ps_ui_text_font(label, ps_ui_m3_font_base(12));
    return chip;
}

lv_obj_t *ps_ui_text_tag(lv_obj_t *parent, const char *text, ps_ui_m3_role_t bg_role,
                         ps_ui_m3_role_t fg_role) {
    lv_obj_t *tag = lv_obj_create(parent);
    if (!tag)
        return NULL;
    lv_obj_set_size(tag, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_scrollable(tag, false);
    lv_obj_set_clickable(tag, false);
    lv_obj_set_event_bubble(tag, true);
    lv_obj_set_flex_flow(tag, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tag, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_m3_style_apply_fill(tag, bg_role);
    lv_obj_add_style(tag, &s_chip_style, 0);
    ps_ui_pad(tag, ps_ui_m3_space(1), 0, 0);
    ps_ui_pad_horizontal(tag, ps_ui_m3_space(2));

    lv_obj_t *label = ps_ui_m3_label_create(tag, text, PS_UI_M3_TEXT_MICRO, fg_role);
    if (!label) {
        lv_obj_delete(tag);
        return NULL;
    }
    lv_obj_set_event_bubble(label, true);
    return tag;
}

static void status_badge_deleted(lv_event_t *e) {
    m3_tpl_badge_state_t *state = lv_event_get_user_data(e);
    /* The template's earlier delete callback clears its root and timer. */
    m3_tpl_badge_destroy(state);
    lv_free(state);
}

lv_obj_t *ps_ui_status_badge(lv_obj_t *parent, bool dot, uint32_t count) {
    m3_tpl_badge_state_t *state = lv_malloc_zeroed(sizeof(*state));
    if (!state)
        return NULL;
    const m3_tpl_badge_cfg_t cfg = {.variant = dot ? M3_BADGE_DOT : M3_BADGE_COUNT, .count = count};
    lv_obj_t *badge = m3_tpl_badge_create(parent, ps_ui_m3_context(), state, &cfg);
    if (!badge || !lv_obj_add_event_cb(badge, status_badge_deleted, LV_EVENT_DELETE, state)) {
        m3_tpl_badge_destroy(state);
        lv_free(state);
        return NULL;
    }
    if (!dot && count == 0) {
        ps_ui_m3_role(badge, LV_STYLE_BG_COLOR, PS_UI_M3_ROLE_SURFACE_CONTAINER, 0);
        ps_ui_m3_role(state->label, LV_STYLE_TEXT_COLOR, PS_UI_M3_ROLE_ON_SURFACE_VARIANT, 0);
    }
    return badge;
}

typedef struct {
    m3_tpl_tabs_state_t tpl;
    lv_timer_cb_t tick;
    m3_tabs_item_t items[];
} tabs_state_t;

static void tabs_sync(m3_tpl_tabs_state_t *state, const m3_tpl_tabs_cfg_t *cfg, bool animate) {
    const m3_context_t *ctx = state->ctx;
    m3_context_t reduced;
    if (!animate) {
        reduced = *ctx;
        reduced.motion = M3_REDUCED;
        state->ctx = &reduced;
    }
    m3_tpl_tabs_sync(state, cfg);
    state->ctx = ctx;
}

static void tabs_tick(lv_timer_t *timer) {
    tabs_state_t *state = lv_timer_get_user_data(timer);
    m3_tpl_tabs_state_t *tpl = &state->tpl;
    bool quiet = ps_ui_m3_motion_suspended() || !lv_obj_is_visible(tpl->root);
    if (quiet && (tpl->start.position != tpl->start.target || tpl->start.velocity != 0.0f ||
                  tpl->end.position != tpl->end.target || tpl->end.velocity != 0.0f))
        tabs_sync(tpl, &tpl->cfg, false);
    /* Let the template finish any pending layout before pausing its effects. */
    state->tick(timer);
    if (quiet) {
        tpl->ticking = false;
        lv_timer_pause(timer);
    }
}

static void tabs_deleted(lv_event_t *event) {
    m3_tpl_tabs_state_t *state = lv_event_get_user_data(event);
    lv_obj_set_user_data(lv_event_get_current_target(event), NULL);
    m3_tpl_tabs_destroy(state);
    lv_free(state);
}

lv_obj_t *ps_ui_segment_item(lv_obj_t *bar, uint32_t index) {
    if (!bar)
        return NULL;
    m3_tpl_tabs_state_t *state = lv_obj_get_user_data(bar);
    if (!state)
        return lv_obj_get_child(bar, (int32_t)index);
    if (index >= state->cfg.count)
        return NULL;
    /* The template places the divider first and the indicator after the tabs. */
    return lv_obj_get_child(state->rail, (int32_t)index + 1);
}

static void tabs_update_checked(m3_tpl_tabs_state_t *state) {
    for (uint32_t i = 0; i < state->cfg.count; i++)
        lv_obj_set_state(ps_ui_segment_item(state->root, i), LV_STATE_CHECKED,
                         i == state->cfg.selected);
}

static void tabs_guard_disabled_click(lv_event_t *event) {
    if (lv_obj_has_state(lv_event_get_current_target(event), LV_STATE_DISABLED))
        lv_event_stop_processing(event);
}

static void tabs_selected(size_t index, void *user) {
    (void)index;
    tabs_update_checked(user);
}

static lv_obj_t *segment_create(lv_obj_t *parent, const char *const *labels, size_t count,
                                uint32_t active, lv_event_cb_t cb, bool compact) {
    if (!parent || (count && !labels) || count >= INT32_MAX ||
        count > (SIZE_MAX - sizeof(tabs_state_t)) / sizeof(m3_tabs_item_t))
        return NULL;
    size_t items_size = count * sizeof(m3_tabs_item_t);
    size_t bytes = sizeof(tabs_state_t) + items_size;
    for (uint32_t i = 0; i < count; i++) {
        size_t length = labels[i] ? strlen(labels[i]) + 1 : 0;
        if (length > SIZE_MAX - bytes)
            return NULL;
        bytes += length;
    }

    tabs_state_t *owner = lv_malloc(bytes);
    if (!owner)
        return NULL;
    m3_tpl_tabs_state_t *state = &owner->tpl;
    /* Sync reads the original strings again, including labels passed from the stack. */
    m3_tabs_item_t *items = owner->items;
    char *text = (char *)items + items_size;
    for (uint32_t i = 0; i < count; i++) {
        items[i] = (m3_tabs_item_t){0};
        if (labels[i]) {
            size_t length = strlen(labels[i]) + 1;
            memcpy(text, labels[i], length);
            items[i].label = text;
            text += length;
        }
    }

    const m3_context_t *ctx = ps_ui_m3_context();
    const m3_tpl_tabs_cfg_t cfg = {
        .variant = M3_TABS_SECONDARY,
        .items = items,
        .count = count,
        .selected = active < count ? active : M3_TABS_NO_SELECTION,
        .select = tabs_selected,
        .user = state,
    };
    lv_obj_t *bar = m3_tpl_tabs_create(parent, ctx, state, &cfg);
    if (!bar || !lv_obj_add_event_cb(bar, tabs_deleted, LV_EVENT_DELETE, state)) {
        m3_tpl_tabs_destroy(state);
        lv_free(state);
        return NULL;
    }
    lv_obj_set_user_data(bar, state);
    owner->tick = state->clock->timer_cb;
    lv_timer_set_cb(state->clock, tabs_tick);
    tabs_update_checked(state);

    int32_t tab_width = m3_dp(ctx->density, 48);
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *tab = ps_ui_segment_item(bar, i);
        /* Each face contains the ripple, content and focus ring in that order. */
        lv_obj_t *content = lv_obj_get_child(tab, 1);
        lv_obj_t *label = lv_obj_get_child(content, 1);
        ps_ui_text_font(label, ps_ui_m3_font_base(14));
        if (compact && items[i].label) {
            const lv_font_t *font = lv_obj_get_style_text_font(label, 0);
            int32_t tracking = lv_obj_get_style_text_letter_space(label, 0);
            lv_point_t size;
            lv_text_get_size(&size, items[i].label, font, tracking, 0, LV_COORD_MAX,
                             LV_TEXT_FLAG_NONE);
            tab_width = LV_MAX(tab_width, size.x + 2 * m3_dp(ctx->density, 12));
        }
        if (!lv_obj_add_event_cb(tab, tabs_guard_disabled_click,
                                 LV_EVENT_CLICKED | LV_EVENT_PREPROCESS, NULL) ||
            (cb && !lv_obj_add_event_cb(tab, cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i))) {
            m3_tpl_tabs_destroy(state);
            return NULL;
        }
    }
    if (compact) {
        lv_obj_set_width(bar, (int32_t)LV_MIN((int64_t)tab_width * count, LV_COORD_MAX));
        ps_ui_m3_num(bar, LV_STYLE_MAX_WIDTH, LV_PCT(100), 0);
    }
    m3_tpl_tabs_sync(state, &cfg);
    return bar;
}

lv_obj_t *ps_ui_segment(lv_obj_t *parent, const char *const *labels, uint32_t count,
                        uint32_t active, lv_event_cb_t cb) {
    return segment_create(parent, labels, count, active, cb, false);
}

void ps_ui_segment_fill(lv_obj_t *bar) {
    if (bar)
        lv_obj_set_width(bar, LV_PCT(100));
}

lv_obj_t *ps_ui_segment_compact(lv_obj_t *parent, const char *const *labels, uint8_t count,
                                uint8_t selected, lv_event_cb_t cb) {
    return segment_create(parent, labels, count, selected, cb, true);
}

static void option_style_item(lv_obj_t *item, bool checked) {
    lv_obj_set_state(item, LV_STATE_CHECKED, checked);
    ps_ui_m3_num(item, LV_STYLE_BG_OPA, checked ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    if (checked)
        ps_ui_m3_role(item, LV_STYLE_BG_COLOR, PS_UI_M3_ROLE_SECONDARY_CONTAINER, 0);
    lv_obj_t *label = lv_obj_get_child(item, 0);
    if (label) {
        lv_obj_set_state(label, LV_STATE_CHECKED, checked);
        ps_ui_m3_role(
            label, LV_STYLE_TEXT_COLOR,
            checked ? PS_UI_M3_ROLE_ON_SECONDARY_CONTAINER : PS_UI_M3_ROLE_ON_SURFACE_VARIANT, 0);
    }
}

static void option_clicked(lv_event_t *event) {
    lv_obj_t *item = lv_event_get_current_target(event);
    lv_obj_t *bar = lv_obj_get_parent(item);
    if (!bar)
        return;
    uint32_t count = lv_obj_get_child_count(bar);
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *sibling = lv_obj_get_child(bar, (int32_t)i);
        option_style_item(sibling, sibling == item);
    }
}

lv_obj_t *ps_ui_option_bar(lv_obj_t *parent, const char *const *labels, uint32_t count,
                           uint32_t active, lv_event_cb_t cb) {
    if (!parent || (count && !labels))
        return NULL;
    lv_obj_t *bar = lv_obj_create(parent);
    if (!bar)
        return NULL;
    lv_obj_set_user_data(bar, NULL);
    lv_obj_set_size(bar, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_scrollable(bar, false);
    lv_obj_set_clickable(bar, false);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_m3_style_apply_fill(bar, PS_UI_M3_ROLE_SURFACE_LOW);
    ps_ui_m3_num(bar, LV_STYLE_BORDER_WIDTH, 1, 0);
    ps_ui_m3_num(bar, LV_STYLE_BORDER_OPA, LV_OPA_COVER, 0);
    ps_ui_m3_role(bar, LV_STYLE_BORDER_COLOR, PS_UI_M3_ROLE_OUTLINE_VARIANT, 0);
    ps_ui_m3_num(bar, LV_STYLE_RADIUS, ps_ui_m3_scale_px(16), 0);
    ps_ui_pad(bar, ps_ui_m3_space(1), ps_ui_m3_space(1), 2);
    int32_t height = ps_ui_m3_scale_px(ps_ui_m3_compact() ? 28 : 34);
    for (uint32_t i = 0; i < count; i++) {
        lv_obj_t *item = lv_obj_create(bar);
        if (!item)
            break;
        lv_obj_set_size(item, 0, height);
        lv_obj_set_flex_grow(item, 1);
        lv_obj_set_scrollable(item, false);
        lv_obj_set_clickable(item, true);
        lv_obj_set_flex_flow(item, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(item, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        ps_ui_m3_num(item, LV_STYLE_BORDER_WIDTH, 0, 0);
        ps_ui_m3_num(item, LV_STYLE_RADIUS, LV_RADIUS_CIRCLE, 0);
        ps_ui_m3_num(item, LV_STYLE_OPA, M3_DISABLED_CONTENT, LV_STATE_DISABLED);
        ps_ui_pad(item, 0, 0, 0);
        lv_obj_t *label =
            ps_ui_m3_label_create(item, labels[i] ? labels[i] : "", PS_UI_M3_TEXT_CAPTION,
                                  PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
        if (label) {
            lv_obj_set_width(label, LV_PCT(100));
            ps_ui_text_font(label, ps_ui_m3_font_base(12));
            ps_ui_text_center(label);
            ps_ui_fit(label);
        }
        option_style_item(item, i == active);
        lv_obj_add_event_cb(item, tabs_guard_disabled_click, LV_EVENT_CLICKED | LV_EVENT_PREPROCESS,
                            NULL);
        lv_obj_add_event_cb(item, option_clicked, LV_EVENT_CLICKED, NULL);
        if (cb)
            lv_obj_add_event_cb(item, cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    }
    return bar;
}

void ps_ui_segment_set_disabled(lv_obj_t *bar, uint32_t index, bool disabled) {
    if (!bar)
        return;
    m3_tpl_tabs_state_t *state = lv_obj_get_user_data(bar);
    if (!state) {
        lv_obj_t *item = lv_obj_get_child(bar, (int32_t)index);
        if (!item)
            return;
        lv_obj_set_state(item, LV_STATE_DISABLED, disabled);
        lv_obj_t *label = lv_obj_get_child(item, 0);
        if (label)
            lv_obj_set_state(label, LV_STATE_DISABLED, disabled);
        uint32_t count = lv_obj_get_child_count(bar);
        bool all_disabled = count > 0;
        for (uint32_t i = 0; i < count; i++) {
            if (!lv_obj_has_state(lv_obj_get_child(bar, (int32_t)i), LV_STATE_DISABLED)) {
                all_disabled = false;
                break;
            }
        }
        lv_obj_set_state(bar, LV_STATE_DISABLED, all_disabled);
        return;
    }
    if (index >= state->cfg.count)
        return;
    m3_tabs_item_t *items = ((tabs_state_t *)state)->items;
    if (items[index].disabled == disabled)
        return;
    items[index].disabled = disabled;
    m3_tpl_tabs_sync(state, &state->cfg);
}

static uint32_t tab_motion_duration(void) {
    const ps_ui_model *model = ps_ui_model_get();
    if (!model || !model->animations || model->motion_level == 0)
        return 0;
    return ps_ui_m3_motion_duration(PS_UI_M3_SPRING_EFFECTS, 160);
}

void ps_ui_segment_select(lv_obj_t *bar, uint32_t previous, uint32_t active) {
    if (!bar)
        return;
    m3_tpl_tabs_state_t *state = lv_obj_get_user_data(bar);
    /* Selection callbacks may pass the tab's immediate parent, the template rail. */
    if (!state && lv_obj_get_parent(bar)) {
        state = lv_obj_get_user_data(lv_obj_get_parent(bar));
        if (state && state->rail != bar)
            return;
    }
    if (!state || active >= state->cfg.count || active == state->cfg.selected)
        return;
    m3_tpl_tabs_cfg_t cfg = state->cfg;
    cfg.selected = active;
    tabs_sync(state, &cfg, previous != active && tab_motion_duration() != 0);
    tabs_update_checked(state);
}

static void pane_fade(void *pane, int32_t progress) {
    int32_t tx = (LV_OPA_COVER - progress) / 32;
    ps_ui_m3_num(pane, LV_STYLE_OPA, progress, 0);
    if (lv_obj_get_style_translate_x(pane, 0) != tx)
        ps_ui_m3_num(pane, LV_STYLE_TRANSLATE_X, tx, 0);
}

void ps_ui_tab_transition(lv_obj_t *pane) {
    if (!pane)
        return;
    lv_anim_delete(pane, pane_fade);
    uint32_t duration = tab_motion_duration();
    if (!duration) {
        if (lv_obj_get_style_opa(pane, 0) != LV_OPA_COVER)
            ps_ui_m3_num(pane, LV_STYLE_OPA, LV_OPA_COVER, 0);
        if (lv_obj_get_style_translate_x(pane, 0) != 0)
            ps_ui_m3_num(pane, LV_STYLE_TRANSLATE_X, 0, 0);
        return;
    }
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, pane);
    lv_anim_set_exec_cb(&anim, pane_fade);
    lv_anim_set_values(&anim, LV_OPA_70, LV_OPA_COVER);
    lv_anim_set_duration(&anim, duration);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_start(&anim);
}

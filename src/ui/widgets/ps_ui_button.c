/*
 * Purpose: Implements Material 3 buttons, bars, hold, split, and toolbar widgets.
 * Ownership: LVGL parent tree owns widgets; caller owns callbacks and toolbar descriptors.
 * Threading: Single UI thread.
 * Allocation/lifetime: Template and hold state are freed with the LVGL root.
 * Related: ui/widgets/ps_ui_button.h, ui/ps_ui_m3.h
 */
#include "ui/widgets/ps_ui_button.h"

#include "m3_tpl_button.h"
#include "m3_tpl_button_group.h"
#include "m3_tpl_floating_toolbar.h"
#include "m3_tpl_icon_button.h"
#include "m3_tpl_split_button.h"
#include "m3_tpl_toggle_button.h"
#include "src/core/lv_obj_event_private.h"
#include "src/misc/lv_timer_private.h"

static void set_pad_hor(lv_obj_t *obj, int32_t value, lv_style_selector_t sel) {
    ps_ui_m3_num(obj, LV_STYLE_PAD_LEFT, value, sel);
    ps_ui_m3_num(obj, LV_STYLE_PAD_RIGHT, value, sel);
}

static void set_pad_all(lv_obj_t *obj, int32_t value, lv_style_selector_t sel) {
    set_pad_hor(obj, value, sel);
    ps_ui_m3_num(obj, LV_STYLE_PAD_TOP, value, sel);
    ps_ui_m3_num(obj, LV_STYLE_PAD_BOTTOM, value, sel);
}

static void template_free(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

typedef struct {
    lv_obj_t *root;
    lv_timer_cb_t tick;
    void *state;
    void (*settle)(void *state);
} button_clock_t;

static void button_clock_tick(lv_timer_t *clock) {
    button_clock_t *gate = lv_timer_get_user_data(clock);
    bool suspend = ps_ui_m3_motion_suspended() || !lv_obj_is_visible(gate->root);
    if (suspend) {
        lv_timer_pause(clock);
        if (!gate->settle)
            return;
        gate->settle(gate->state);
    }

    /* The template ticks use their own state as timer user data. */
    lv_timer_set_user_data(clock, gate->state);
    gate->tick(clock);
    lv_timer_set_user_data(clock, gate);
}

static bool gate_button_clock(lv_obj_t *root, lv_timer_t *clock, void (*settle)(void *)) {
    if (!clock)
        return true;
    button_clock_t *gate = lv_malloc(sizeof(*gate));
    if (!gate)
        return false;
    *gate = (button_clock_t){root, clock->timer_cb, lv_timer_get_user_data(clock), settle};
    if (!lv_obj_add_event_cb(root, template_free, LV_EVENT_DELETE, gate)) {
        lv_free(gate);
        return false;
    }
    lv_timer_set_user_data(clock, gate);
    lv_timer_set_cb(clock, button_clock_tick);
    return true;
}

static void settle_ripple(m3_ripple_t *ripple) {
    ripple->active = false;
    ripple->lifting = false;
    if (ripple->dot)
        lv_obj_set_hidden(ripple->dot, true);
}

static void settle_spring(m3_spring_t *spring) {
    spring->position = spring->target;
    spring->velocity = 0;
}

static void button_settle(void *state) {
    m3_tpl_button_state_t *tpl = state;
    settle_spring(&tpl->corner);
    settle_ripple(&tpl->ripple);
}

static void icon_settle(void *state) {
    m3_tpl_icon_button_state_t *tpl = state;
    settle_spring(&tpl->corner);
    settle_ripple(&tpl->ripple);
}

static void toggle_settle(void *state) {
    m3_tpl_toggle_button_state_t *tpl = state;
    settle_spring(&tpl->corner);
    settle_ripple(&tpl->ripple);
}

static void group_settle(void *state) {
    m3_tpl_button_group_state_t *tpl = state;
    for (unsigned i = 0; i < tpl->cfg.count; ++i) {
        settle_spring(&tpl->segments[i].selection);
        settle_ripple(&tpl->segments[i].ripple);
    }
}

static void split_settle(void *state) {
    m3_tpl_split_button_state_t *tpl = state;
    settle_spring(&tpl->leading.joint);
    settle_spring(&tpl->trailing.joint);
    settle_ripple(&tpl->leading.ripple);
    settle_ripple(&tpl->trailing.ripple);
    lv_obj_invalidate(tpl->leading.face);
    lv_obj_invalidate(tpl->trailing.face);
}

static void child_draw_extent(lv_event_t *event) {
    int32_t *extent = lv_event_get_param(event);
    *extent = LV_MAX(*extent, ps_ui_m3_scale_px(8));
}

static void allow_child_draw(lv_obj_t *root) {
    lv_obj_set_overflow_visible(root, true);
    lv_obj_add_event_cb(root, child_draw_extent, LV_EVENT_REFR_EXT_DRAW_SIZE, NULL);
    lv_obj_refresh_ext_draw_size(root);
}

static void *button_event_data(lv_obj_t *obj, lv_event_cb_t callback) {
    for (uint32_t i = 0; i < lv_obj_get_event_count(obj); ++i) {
        lv_event_dsc_t *event = lv_obj_get_event_dsc(obj, i);
        if (lv_event_dsc_get_cb(event) == callback)
            return lv_event_dsc_get_user_data(event);
    }
    return NULL;
}

static void guard_disabled_click(lv_event_t *event) {
    if (lv_obj_has_state(lv_event_get_current_target(event), LV_STATE_DISABLED))
        lv_event_stop_processing(event);
}

static void draw_button_face(lv_event_t *event) {
    lv_obj_t *face = lv_event_get_user_data(event);
    lv_obj_redraw(lv_event_get_layer(event), face);
}

static void fit_button_face(lv_event_t *event) {
    lv_obj_t *root = lv_event_get_current_target(event);
    lv_obj_t *face = lv_event_get_user_data(event);
    lv_obj_set_size(face, lv_obj_get_width(root), lv_obj_get_height(root));
}

static void expose_button_label(lv_obj_t *root, lv_obj_t *face, lv_obj_t *label) {
    /* Existing callers use child zero for the label, and style and resize the touch root.
     * Paint the template face in the root's draw pass so it stays behind that label. */
    lv_obj_set_parent(label, root);
    lv_obj_move_to_index(label, 0);
    lv_obj_center(label);
    lv_obj_set_floating(face, true);
    ps_ui_m3_num(face, LV_STYLE_OPA_LAYERED, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(root, draw_button_face, LV_EVENT_DRAW_MAIN_END, face);
    lv_obj_add_event_cb(root, fit_button_face, LV_EVENT_SIZE_CHANGED, face);
    allow_child_draw(root);
}

static m3_button_variant_t button_variant(ps_ui_m3_button_variant_t variant) {
    switch (variant) {
    case PS_UI_M3_BUTTON_TONAL:
    case PS_UI_M3_BUTTON_STANDARD:
        return M3_BUTTON_TONAL;
    case PS_UI_M3_BUTTON_OUTLINED:
        return M3_BUTTON_OUTLINED;
    case PS_UI_M3_BUTTON_TEXT:
        return M3_BUTTON_TEXT;
    default:
        return M3_BUTTON_FILLED;
    }
}

static void apply_button_overrides(m3_tpl_button_state_t *tpl, ps_ui_m3_button_variant_t variant) {
    lv_obj_t *face = tpl->face;
    lv_obj_t *label = tpl->label;
    bool danger = variant == PS_UI_M3_BUTTON_DANGER || variant == PS_UI_M3_BUTTON_ESTOP;
    if (danger) {
        ps_ui_m3_role(face, LV_STYLE_BG_COLOR, PS_UI_M3_ROLE_ERROR, LV_STATE_USER_1);
        ps_ui_m3_role(label, LV_STYLE_TEXT_COLOR, PS_UI_M3_ROLE_ON_ERROR, LV_STATE_USER_1);
        ps_ui_m3_num(face, LV_STYLE_OUTLINE_WIDTH, 0, LV_STATE_USER_1);
        ps_ui_m3_num(face, LV_STYLE_BORDER_WIDTH, 1, LV_STATE_USER_1);
        ps_ui_m3_color(face, LV_STYLE_BORDER_COLOR,
                       lv_color_mix(lv_color_black(), tpl->ctx->colors.error, LV_OPA_30),
                       LV_STATE_USER_1);
    } else if (variant == PS_UI_M3_BUTTON_STANDARD) {
        ps_ui_m3_role(face, LV_STYLE_BG_COLOR, PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH,
                      LV_STATE_USER_1);
        ps_ui_m3_role(face, LV_STYLE_BORDER_COLOR, PS_UI_M3_ROLE_OUTLINE_VARIANT, LV_STATE_USER_1);
        ps_ui_m3_num(face, LV_STYLE_BORDER_WIDTH, 1, LV_STATE_USER_1);
        ps_ui_m3_role(label, LV_STYLE_TEXT_COLOR, PS_UI_M3_ROLE_ON_SURFACE, LV_STATE_USER_1);
    }
    if (danger || variant == PS_UI_M3_BUTTON_STANDARD) {
        lv_obj_add_state(face, LV_STATE_USER_1);
        lv_obj_add_state(label, LV_STATE_USER_1);
    }

    if (!danger) {
        bool tonal = variant == PS_UI_M3_BUTTON_TONAL;
        ps_ui_m3_role(face, LV_STYLE_BG_COLOR,
                      tonal ? PS_UI_M3_ROLE_PRIMARY : PS_UI_M3_ROLE_PRIMARY_CONTAINER,
                      LV_STATE_CHECKED);
        ps_ui_m3_num(face, LV_STYLE_BG_OPA, LV_OPA_COVER, LV_STATE_CHECKED);
        ps_ui_m3_role(label, LV_STYLE_TEXT_COLOR,
                      tonal ? PS_UI_M3_ROLE_ON_PRIMARY : PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER,
                      LV_STATE_CHECKED);
    }

    ps_ui_m3_role(face, LV_STYLE_BG_COLOR, PS_UI_M3_ROLE_ON_SURFACE,
                  LV_STATE_DISABLED | LV_STATE_USER_1);
    ps_ui_m3_num(face, LV_STYLE_BG_OPA,
                 tpl->cfg.variant == M3_BUTTON_OUTLINED || tpl->cfg.variant == M3_BUTTON_TEXT
                     ? LV_OPA_TRANSP
                     : M3_DISABLED_CONTAINER,
                 LV_STATE_DISABLED);
    ps_ui_m3_role(face, LV_STYLE_BG_COLOR, PS_UI_M3_ROLE_ON_SURFACE, LV_STATE_DISABLED);
    ps_ui_m3_role(face, LV_STYLE_BORDER_COLOR, PS_UI_M3_ROLE_ON_SURFACE, LV_STATE_DISABLED);
    ps_ui_m3_role(face, LV_STYLE_BORDER_COLOR, PS_UI_M3_ROLE_ON_SURFACE,
                  LV_STATE_DISABLED | LV_STATE_USER_1);
    ps_ui_m3_num(face, LV_STYLE_BORDER_OPA, M3_DISABLED_CONTAINER, LV_STATE_DISABLED);
    ps_ui_m3_role(label, LV_STYLE_TEXT_COLOR, PS_UI_M3_ROLE_ON_SURFACE, LV_STATE_DISABLED);
    ps_ui_m3_role(label, LV_STYLE_TEXT_COLOR, PS_UI_M3_ROLE_ON_SURFACE,
                  LV_STATE_DISABLED | LV_STATE_USER_1);
    ps_ui_m3_num(label, LV_STYLE_TEXT_OPA, LV_OPA_70, LV_STATE_DISABLED);
}

static void button_state_changed(lv_event_t *event) {
    m3_tpl_button_state_t *tpl = lv_event_get_user_data(event);
    lv_obj_t *root = tpl->root;
    tpl->cfg.disabled = lv_obj_has_state(root, LV_STATE_DISABLED);
    bool checked = lv_obj_has_state(root, LV_STATE_CHECKED);
    lv_obj_set_state(tpl->face, LV_STATE_DISABLED, tpl->cfg.disabled);
    lv_obj_set_state(tpl->face, LV_STATE_CHECKED, checked);
    lv_obj_set_state(tpl->label, LV_STATE_DISABLED, tpl->cfg.disabled);
    lv_obj_set_state(tpl->label, LV_STATE_CHECKED, checked);
}

lv_obj_t *ps_ui_m3_button_create(lv_obj_t *parent, const char *label,
                                 ps_ui_m3_button_variant_t variant) {
    if (!parent)
        return NULL;
    m3_tpl_button_state_t *tpl = lv_malloc(sizeof(*tpl));
    if (!tpl)
        return NULL;
    bool compact = ps_ui_m3_compact();
    bool estop = variant == PS_UI_M3_BUTTON_ESTOP;
    bool emphasis = variant == PS_UI_M3_BUTTON_FILLED || variant == PS_UI_M3_BUTTON_PILL ||
                    variant == PS_UI_M3_BUTTON_DANGER || estop;
    const m3_tpl_button_cfg_t cfg = {
        .variant = button_variant(variant),
        .size = compact ? M3_BUTTON_XS : M3_BUTTON_S,
        .label = label,
    };
    lv_obj_t *root = m3_tpl_button_create(parent, ps_ui_m3_context(), tpl, &cfg);
    if (!root || !lv_obj_add_event_cb(root, template_free, LV_EVENT_DELETE, tpl)) {
        m3_tpl_button_destroy(tpl);
        lv_free(tpl);
        return NULL;
    }

    if (!tpl->clock || !gate_button_clock(root, tpl->clock, button_settle)) {
        m3_tpl_button_destroy(tpl);
        return NULL;
    }

    /* Keep PicoScreen's compact geometry and its bitmap font fallback for LV_SYMBOL glyphs. */
    lv_obj_set_height(root, LV_SIZE_CONTENT);
    int32_t min_height = estop ? (compact ? 44 : 48) : (compact ? 32 : 44);
    ps_ui_m3_num(root, LV_STYLE_MIN_HEIGHT, ps_ui_m3_scale_px(min_height), 0);
    ps_ui_m3_num(root, LV_STYLE_MIN_WIDTH, ps_ui_m3_scale_px(compact ? 40 : 64), 0);
    set_pad_all(root, ps_ui_m3_scale_px(compact ? 4 : 8), 0);
    set_pad_hor(root, ps_ui_m3_scale_px(compact ? 8 : 16), 0);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scroll_on_focus(root, true);
    lv_obj_set_ext_click_area(root, ps_ui_m3_scale_px(compact ? 8 : 6));
    expose_button_label(root, tpl->face, tpl->label);
    ps_ui_m3_ptr(tpl->label, LV_STYLE_TEXT_FONT,
                 ps_ui_m3_font_resolve(ps_ui_m3_font_base(compact    ? 10
                                                          : emphasis ? 16
                                                                     : 14)),
                 0);
    apply_button_overrides(tpl, variant);
    lv_obj_add_event_cb(root, button_state_changed, LV_EVENT_STATE_CHANGED, tpl);
    lv_obj_add_event_cb(root, guard_disabled_click, LV_EVENT_CLICKED | LV_EVENT_PREPROCESS, NULL);
    lv_timer_pause(tpl->clock);
    return root;
}

void ps_ui_m3_button_set_label(lv_obj_t *button, const char *label) {
    if (!button)
        return;
    lv_obj_t *text = lv_obj_get_child(button, 0);
    if (text)
        lv_label_set_text(text, label ? label : "");
}

lv_obj_t *ps_ui_m3_button_face(lv_obj_t *button) {
    m3_tpl_button_state_t *tpl = button ? button_event_data(button, button_state_changed) : NULL;
    return tpl ? tpl->face : button;
}

void ps_ui_m3_button_set_checked(lv_obj_t *button, bool checked) {
    if (!button)
        return;
    lv_obj_t *text = lv_obj_get_child(button, 0);
    lv_obj_set_state(button, LV_STATE_CHECKED, checked);
    if (text)
        lv_obj_set_state(text, LV_STATE_CHECKED, checked);
}

bool ps_ui_m3_button_get_checked(const lv_obj_t *button) {
    return button && lv_obj_has_state((lv_obj_t *)button, LV_STATE_CHECKED);
}

static void icon_disabled_changed(lv_event_t *event) {
    m3_tpl_icon_button_state_t *tpl = lv_event_get_user_data(event);
    bool disabled = lv_obj_has_state(tpl->root, LV_STATE_DISABLED);
    if (tpl->cfg.disabled != disabled) {
        m3_tpl_icon_button_cfg_t cfg = tpl->cfg;
        int32_t width = lv_obj_get_style_width(tpl->root, 0);
        int32_t height = lv_obj_get_style_height(tpl->root, 0);
        cfg.disabled = disabled;
        m3_tpl_icon_button_sync(tpl, &cfg);
        lv_obj_set_size(tpl->root, width, height);
    }
}

lv_obj_t *ps_ui_m3_icon_button_create(lv_obj_t *parent, m3_material_symbol_t symbol,
                                      ps_ui_m3_button_variant_t variant) {
    if (!parent || (unsigned)symbol >= M3_MATERIAL_SYMBOL_COUNT)
        return NULL;
    m3_tpl_icon_button_state_t *tpl = lv_malloc(sizeof(*tpl));
    if (!tpl)
        return NULL;
    m3_icon_button_variant_t style = M3_ICON_BUTTON_STANDARD;
    switch (variant) {
    case PS_UI_M3_BUTTON_TONAL:
        style = M3_ICON_BUTTON_TONAL;
        break;
    case PS_UI_M3_BUTTON_OUTLINED:
        style = M3_ICON_BUTTON_OUTLINED;
        break;
    case PS_UI_M3_BUTTON_FILLED:
        style = M3_ICON_BUTTON_FILLED;
        break;
    default:
        break;
    }
    m3_tpl_icon_button_cfg_t cfg = {
        .variant = style, .size = M3_ICON_BUTTON_S, .width = M3_ICON_BUTTON_DEFAULT};
    const m3_context_t *ctx = ps_ui_m3_context();
    lv_obj_t *root = m3_tpl_icon_button_create(parent, ctx, tpl, &cfg);
    if (!root || !lv_obj_add_event_cb(root, template_free, LV_EVENT_DELETE, tpl)) {
        m3_tpl_icon_button_destroy(tpl);
        lv_free(tpl);
        return NULL;
    }
    if (!gate_button_clock(root, tpl->clock, icon_settle)) {
        m3_tpl_icon_button_destroy(tpl);
        return NULL;
    }
    if (m3_material_symbol_apply_sized(tpl->icon, symbol, ctx->density, tpl->ink, 24)) {
        cfg.icon = lv_image_get_src(tpl->icon);
        m3_tpl_icon_button_sync(tpl, &cfg);
    }
    lv_obj_add_event_cb(root, icon_disabled_changed, LV_EVENT_STATE_CHANGED, tpl);
    lv_obj_add_event_cb(root, guard_disabled_click, LV_EVENT_CLICKED | LV_EVENT_PREPROCESS, NULL);
    return root;
}

static void toggle_changed(bool checked, void *user) {
    m3_tpl_toggle_button_state_t *tpl = user;
    lv_obj_set_state(tpl->root, LV_STATE_CHECKED, checked);
}

static void toggle_state_changed(lv_event_t *event) {
    m3_tpl_toggle_button_state_t *tpl = lv_event_get_user_data(event);
    lv_obj_t *root = tpl->root;
    bool checked = lv_obj_has_state(root, LV_STATE_CHECKED);
    bool disabled = lv_obj_has_state(root, LV_STATE_DISABLED);
    if (tpl->cfg.checked == checked && tpl->cfg.disabled == disabled)
        return;

    int32_t width = lv_obj_get_style_width(root, 0);
    int32_t height = lv_obj_get_style_height(root, 0);
    int32_t face_width = lv_obj_get_style_width(tpl->face, 0);
    int32_t face_height = lv_obj_get_style_height(tpl->face, 0);
    const lv_font_t *font = lv_obj_get_style_text_font(tpl->label, 0);
    m3_tpl_toggle_button_cfg_t cfg = tpl->cfg;
    cfg.label = lv_label_get_text(tpl->label);
    cfg.checked = checked;
    cfg.disabled = disabled;
    m3_tpl_toggle_button_sync(tpl, &cfg);
    tpl->cfg.label = NULL;
    lv_obj_set_size(root, width, height);
    lv_obj_set_size(tpl->face, face_width, face_height);
    ps_ui_m3_ptr(tpl->label, LV_STYLE_TEXT_FONT, font, 0);
}

lv_obj_t *ps_ui_m3_toggle_button_create(lv_obj_t *parent, const char *label, bool checked) {
    if (!parent)
        return NULL;
    m3_tpl_toggle_button_state_t *tpl = lv_malloc(sizeof(*tpl));
    if (!tpl)
        return NULL;
    const m3_tpl_toggle_button_cfg_t cfg = {
        .variant = M3_TOGGLE_BUTTON_OUTLINED,
        .size = M3_TOGGLE_BUTTON_XS,
        .label = label,
        .change = toggle_changed,
        .user = tpl,
        .square = true,
        .checked = checked,
    };
    lv_obj_t *root = m3_tpl_toggle_button_create(parent, ps_ui_m3_context(), tpl, &cfg);
    if (!root || !lv_obj_add_event_cb(root, template_free, LV_EVENT_DELETE, tpl)) {
        m3_tpl_toggle_button_destroy(tpl);
        lv_free(tpl);
        return NULL;
    }
    if (!gate_button_clock(root, tpl->clock, toggle_settle)) {
        m3_tpl_toggle_button_destroy(tpl);
        return NULL;
    }
    expose_button_label(root, tpl->face, tpl->label);
    lv_obj_set_state(root, LV_STATE_CHECKED, checked);
    lv_obj_add_event_cb(root, toggle_state_changed, LV_EVENT_STATE_CHANGED, tpl);
    lv_obj_add_event_cb(root, guard_disabled_click, LV_EVENT_CLICKED | LV_EVENT_PREPROCESS, NULL);
    return root;
}

static void connected_segment_state(lv_event_t *event);

static void group_detach_segments(lv_event_t *event) {
    m3_tpl_button_group_state_t *tpl = lv_event_get_user_data(event);
    for (unsigned i = 0; i < tpl->cfg.count; ++i)
        lv_obj_remove_event_cb(tpl->segments[i].touch, connected_segment_state);
}

static lv_obj_t *group_create(lv_obj_t *parent, m3_button_group_variant_t variant) {
    if (!parent)
        return NULL;
    m3_tpl_button_group_state_t *tpl = lv_malloc(sizeof(*tpl));
    if (!tpl)
        return NULL;
    const m3_tpl_button_group_cfg_t cfg = {.variant = variant};
    lv_obj_t *group = m3_tpl_button_group_create(parent, ps_ui_m3_context(), tpl, &cfg);
    if (!group || !lv_obj_add_event_cb(group, template_free, LV_EVENT_DELETE, tpl)) {
        m3_tpl_button_group_destroy(tpl);
        lv_free(tpl);
        return NULL;
    }
    if (!gate_button_clock(group, tpl->clock, group_settle)) {
        m3_tpl_button_group_destroy(tpl);
        return NULL;
    }
    if (!lv_obj_add_event_cb(group, group_detach_segments, LV_EVENT_DELETE | LV_EVENT_PREPROCESS,
                             tpl)) {
        m3_tpl_button_group_destroy(tpl);
        return NULL;
    }
    lv_obj_set_size(group, variant == M3_BUTTON_GROUP_CONNECTED ? LV_PCT(100) : LV_SIZE_CONTENT,
                    LV_SIZE_CONTENT);
    ps_ui_m3_num(group, LV_STYLE_PAD_COLUMN,
                 ps_ui_m3_scale_px(variant == M3_BUTTON_GROUP_CONNECTED ? 2 : 8), 0);
    ps_ui_m3_num(group, LV_STYLE_PAD_ROW, ps_ui_m3_space(2), 0);
    lv_obj_set_flex_flow(group, variant == M3_BUTTON_GROUP_CONNECTED ? LV_FLEX_FLOW_ROW
                                                                     : LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(group, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return group;
}

lv_obj_t *ps_ui_m3_button_group_create(lv_obj_t *parent) {
    /* The spaced API accepts existing buttons, so its children use the LVGL flex layout. */
    return group_create(parent, M3_BUTTON_GROUP_SPACED);
}

void ps_ui_m3_button_group_add(lv_obj_t *group, lv_obj_t *button) {
    if (group && button && lv_obj_get_parent(button) != group)
        lv_obj_set_parent(button, group);
}

lv_obj_t *ps_ui_m3_split_button_create(lv_obj_t *parent, const char *label,
                                       const char *menu_label) {
    if (!parent)
        return NULL;
    m3_tpl_split_button_state_t *tpl = lv_malloc(sizeof(*tpl));
    if (!tpl)
        return NULL;
    const m3_tpl_split_button_cfg_t cfg = {
        .variant = M3_SPLIT_BUTTON_FILLED,
        .size = ps_ui_m3_compact() ? M3_SPLIT_BUTTON_XS : M3_SPLIT_BUTTON_S,
        .label = label,
    };
    lv_obj_t *root = m3_tpl_split_button_create(parent, ps_ui_m3_context(), tpl, &cfg);
    if (!root || !lv_obj_add_event_cb(root, template_free, LV_EVENT_DELETE, tpl)) {
        m3_tpl_split_button_destroy(tpl);
        lv_free(tpl);
        return NULL;
    }
    if (!gate_button_clock(root, tpl->clock, split_settle)) {
        m3_tpl_split_button_destroy(tpl);
        return NULL;
    }
    lv_obj_t *menu = tpl->trailing.face;
    ps_ui_m3_num(menu, LV_STYLE_MIN_WIDTH, ps_ui_m3_scale_px(48), 0);
    lv_obj_add_event_cb(tpl->leading.face, guard_disabled_click,
                        LV_EVENT_CLICKED | LV_EVENT_PREPROCESS, NULL);
    lv_obj_add_event_cb(menu, guard_disabled_click, LV_EVENT_CLICKED | LV_EVENT_PREPROCESS, NULL);
    if (menu_label) {
        lv_obj_t *text =
            ps_ui_m3_label_create(menu, menu_label, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_PRIMARY);
        if (!text) {
            m3_tpl_split_button_destroy(tpl);
            return NULL;
        }
        lv_obj_center(text);
        lv_obj_set_hidden(tpl->chevron, true);
    }
    lv_timer_pause(tpl->clock);
    return root;
}

/* Hold-to-confirm state and callbacks. */
#define PS_UI_BUTTON_HOLD_MS 450U

typedef struct {
    lv_event_cb_t cb;
    uint32_t pressed_at;
    bool suppress_click;
} hold_state_t;

static void hold_apply_cb(lv_event_t *e) {
    hold_state_t *st = lv_event_get_user_data(e);
    bool held = st && st->cb && lv_tick_elaps(st->pressed_at) >= PS_UI_BUTTON_HOLD_MS;
    /* Stop the wobble before invoking caller code: the callback may delete the
     * button. */
    lv_event_cb_t cb = held ? st->cb : NULL;
    if (held && st)
        st->suppress_click = true;
    if (cb)
        cb(e);
}

static void hold_click_cb(lv_event_t *e) {
    hold_state_t *st = lv_event_get_user_data(e);
    if (!st || !st->suppress_click)
        return;
    lv_event_stop_processing(e);
}

static void hold_press_cb(lv_event_t *e) {
    hold_state_t *st = lv_event_get_user_data(e);
    if (st) {
        st->pressed_at = lv_tick_get();
        st->suppress_click = false;
    }
}

static void hold_delete_cb(lv_event_t *e) {
    hold_state_t *st = lv_event_get_user_data(e);
    if (st)
        lv_free(st);
}

static hold_state_t *hold_state(lv_obj_t *btn) {
    hold_state_t *st = button_event_data(btn, hold_delete_cb);
    if (!st) {
        st = lv_malloc(sizeof(*st));
        if (!st)
            return NULL;
        st->cb = NULL;
        st->pressed_at = 0;
        st->suppress_click = false;
        if (!lv_obj_add_event_cb(btn, hold_delete_cb, LV_EVENT_DELETE, st)) {
            lv_free(st);
            return NULL;
        }
        lv_obj_add_event_cb(btn, hold_press_cb, LV_EVENT_PRESSED, st);
        lv_obj_add_event_cb(btn, hold_apply_cb, LV_EVENT_RELEASED, st);
        lv_obj_add_event_cb(btn, hold_click_cb, LV_EVENT_CLICKED | LV_EVENT_PREPROCESS, st);
        lv_obj_add_event_cb(btn, hold_click_cb, LV_EVENT_SHORT_CLICKED | LV_EVENT_PREPROCESS, st);
    }
    return st;
}

lv_obj_t *ps_ui_m3_hold_button_create(lv_obj_t *parent, const char *label,
                                      lv_event_cb_t on_complete) {
    lv_obj_t *btn = ps_ui_m3_button_create(parent, label, PS_UI_M3_BUTTON_FILLED);
    if (!btn)
        return NULL;
    hold_state_t *st = hold_state(btn);
    if (st)
        st->cb = on_complete;
    return btn;
}

void ps_ui_m3_hold_button_set_cb(lv_obj_t *button, lv_event_cb_t on_complete) {
    if (!button)
        return;
    hold_state_t *st = hold_state(button);
    if (st)
        st->cb = on_complete;
}

static void toolbar_bind_action(lv_obj_t *button, const ps_ui_m3_toolbar_action_t *action) {
    lv_obj_set_state(button, LV_STATE_DISABLED, action->disabled);
    if (action->clicked)
        lv_obj_add_event_cb(button, action->clicked, LV_EVENT_CLICKED, action->user_data);
}

lv_obj_t *ps_ui_m3_floating_toolbar_create(lv_obj_t *parent,
                                           const ps_ui_m3_toolbar_action_t *actions, uint32_t count,
                                           const ps_ui_m3_toolbar_action_t *fab) {
    if (!parent)
        return NULL;
    if (!actions)
        count = 0;
    if (count > INT32_MAX / 64U)
        return NULL;
    m3_tpl_floating_toolbar_state_t *tpl = lv_malloc(sizeof(*tpl));
    m3_floating_toolbar_action_t *items = count ? lv_malloc(count * sizeof(*items)) : NULL;
    if (!tpl || (count && !items)) {
        lv_free(tpl);
        lv_free(items);
        return NULL;
    }
    lv_obj_t *outer = m3_box(parent);
    lv_obj_set_size(outer, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(outer, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(outer, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_m3_num(outer, LV_STYLE_PAD_COLUMN, ps_ui_m3_space(2), 0);
    ps_ui_m3_num(outer, LV_STYLE_PAD_ROW, ps_ui_m3_space(2), 0);
    for (uint32_t i = 0; i < count; ++i)
        items[i] = (m3_floating_toolbar_action_t){.label = actions[i].icon};

    const m3_tpl_floating_toolbar_cfg_t cfg = {
        .variant = M3_FLOATING_TOOLBAR_STANDARD,
        .actions = items,
        .action_count = count,
    };
    lv_obj_t *root = m3_tpl_floating_toolbar_create(outer, ps_ui_m3_context(), tpl, &cfg);
    lv_free(items);
    if (!root || !lv_obj_add_event_cb(root, template_free, LV_EVENT_DELETE, tpl)) {
        m3_tpl_floating_toolbar_destroy(tpl);
        lv_obj_delete(outer);
        lv_free(tpl);
        return NULL;
    }
    if (!gate_button_clock(root, tpl->clock, NULL)) {
        lv_obj_delete(outer);
        return NULL;
    }
    /* Include the floating bar in the card's flex layout while retaining its elevation. */
    lv_obj_set_ignore_layout(root, false);
    lv_obj_set_align(root, LV_ALIGN_DEFAULT);
    allow_child_draw(root);
    allow_child_draw(outer);
    for (uint32_t i = 0; i < count; ++i) {
        lv_obj_t *item = lv_obj_get_child(tpl->bar, (int32_t)i);
        lv_obj_t *label = lv_obj_get_child(item, -1);
        ps_ui_m3_ptr(label, LV_STYLE_TEXT_FONT, ps_ui_m3_font_resolve(ps_ui_m3_font_base(16)), 0);
        if (actions[i].emphasized && !actions[i].disabled) {
            ps_ui_m3_style_apply_fill(item, PS_UI_M3_ROLE_SECONDARY_CONTAINER);
            ps_ui_m3_role(label, LV_STYLE_TEXT_COLOR, PS_UI_M3_ROLE_ON_SECONDARY_CONTAINER, 0);
        }
        ps_ui_m3_num(item, LV_STYLE_OPA, M3_DISABLED_CONTENT, LV_STATE_DISABLED);
        lv_obj_add_event_cb(item, guard_disabled_click, LV_EVENT_CLICKED | LV_EVENT_PREPROCESS,
                            NULL);
        toolbar_bind_action(item, &actions[i]);
    }
    if (fab) {
        /* The paired action can wrap below the bar on narrow print cards. */
        lv_obj_t *button = ps_ui_m3_button_create(outer, fab->icon, PS_UI_M3_BUTTON_PILL);
        if (button) {
            int32_t size = ps_ui_m3_scale_px(48);
            lv_obj_set_size(button, size, size);
            ps_ui_m3_num(button, LV_STYLE_MIN_WIDTH, size, 0);
            set_pad_all(button, 0, 0);
            lv_obj_set_ext_click_area(button, 0);
            toolbar_bind_action(button, fab);
        }
    }
    return outer;
}

/* Connected tabs and stable-width filter chip bars. */
static void radius_exec(void *var, int32_t radius) {
    lv_obj_t *obj = var;
    ps_ui_m3_num(obj, LV_STYLE_RADIUS, radius, 0);
    ps_ui_m3_num(obj, LV_STYLE_RADIUS, radius, LV_STATE_CHECKED);
}

static void radius_set(lv_obj_t *button, int32_t from, int32_t to, bool animate) {
    uint32_t duration = animate ? ps_ui_m3_motion_duration(PS_UI_M3_SPRING_SPATIAL, 200) : 0;
    lv_anim_delete(button, radius_exec);
    if (!duration || from == to) {
        radius_exec(button, to);
        return;
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, button);
    lv_anim_set_exec_cb(&a, radius_exec);
    lv_anim_set_values(&a, from, to);
    lv_anim_set_duration(&a, duration);
    lv_anim_set_path_cb(&a, ps_ui_m3_motion_path(PS_UI_M3_SPRING_SPATIAL));
    if (!lv_anim_start(&a))
        radius_exec(button, to);
}

static void row_button_hit_test(lv_event_t *event) {
    lv_hit_test_info_t *hit = lv_event_get_hit_test_info(event);
    lv_area_t visual;
    lv_obj_get_coords(lv_event_get_current_target(event), &visual);
    hit->res = hit->res && hit->point->x >= visual.x1 && hit->point->x <= visual.x2;
}

void ps_ui_m3_button_extend_in_row(lv_obj_t *button, int32_t outset) {
    lv_obj_t *row = lv_obj_get_parent(button);
    /* Reserve the vertical extension, including between tracks in wrapping rows. */
    ps_ui_m3_num(row, LV_STYLE_PAD_TOP, LV_MAX(outset, lv_obj_get_style_pad_top(row, 0)), 0);
    ps_ui_m3_num(row, LV_STYLE_PAD_BOTTOM, LV_MAX(outset, lv_obj_get_style_pad_bottom(row, 0)), 0);
    ps_ui_m3_num(row, LV_STYLE_PAD_ROW, LV_MAX(2 * outset, lv_obj_get_style_pad_row(row, 0)), 0);
    lv_obj_set_ext_click_area(button, outset);
    /* LVGL's outset applies on both axes. Keep the extension inside this column. */
    if (lv_obj_add_event_cb(button, row_button_hit_test, LV_EVENT_HIT_TEST, NULL))
        lv_obj_set_adv_hittest(button, true);
    else
        lv_obj_set_ext_click_area(button, 0);
}

static lv_obj_t *bar_create(lv_obj_t *parent) {
    lv_obj_t *bar = lv_obj_create(parent);
    if (!bar)
        return NULL;
    lv_obj_remove_style_all(bar);
    lv_obj_set_scrollable(bar, false);
    lv_obj_set_size(bar, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return bar;
}

lv_obj_t *ps_ui_m3_connected_group_create(lv_obj_t *parent) {
    return group_create(parent, M3_BUTTON_GROUP_CONNECTED);
}

static lv_obj_t *bar_button(lv_obj_t *bar, const char *label) {
    lv_obj_t *button = lv_button_create(bar);
    if (!button)
        return NULL;
    lv_obj_remove_style_all(button);
    lv_obj_set_scrollable(button, false);
    int32_t height = ps_ui_m3_compact() ? 32 : 38;
    lv_obj_set_size(button, LV_SIZE_CONTENT, ps_ui_m3_scale_px(height));
    lv_obj_set_ext_click_area(button, ps_ui_m3_scale_px((48 - height) / 2));
    set_pad_hor(button, ps_ui_m3_scale_px(8), 0);
    ps_ui_m3_num(button, LV_STYLE_OUTLINE_WIDTH, ps_ui_m3_scale_px(1), LV_STATE_FOCUS_KEY);
    ps_ui_m3_role(button, LV_STYLE_OUTLINE_COLOR, PS_UI_M3_ROLE_OUTLINE, LV_STATE_FOCUS_KEY);
    ps_ui_m3_num(button, LV_STYLE_BORDER_WIDTH, 0, LV_STATE_CHECKED);
    ps_ui_m3_num(button, LV_STYLE_OUTLINE_WIDTH, 0, LV_STATE_CHECKED | LV_STATE_FOCUS_KEY);
    lv_obj_t *text =
        ps_ui_m3_label_create(button, label, PS_UI_M3_TEXT_MICRO, PS_UI_M3_ROLE_ON_SURFACE);
    if (!text)
        return button;
    lv_obj_set_scrollable(text, false);
    ps_ui_m3_num(text, LV_STYLE_TEXT_DECOR, LV_TEXT_DECOR_NONE, LV_STATE_CHECKED);
    ps_ui_m3_num(text, LV_STYLE_TEXT_ALIGN, LV_TEXT_ALIGN_CENTER, 0);
    ps_ui_m3_num(text, LV_STYLE_TRANSLATE_Y,
                 ps_ui_m3_tokens_font_family() == PS_UI_M3_FONT_MONO ? 0 : 1, 0);
    lv_obj_center(text);
    return button;
}

static void button_roles(lv_obj_t *button, ps_ui_m3_color_role_t bg, ps_ui_m3_color_role_t fg,
                         bool checked) {
    lv_style_selector_t selector = checked ? LV_STATE_CHECKED : LV_STATE_DEFAULT;
    ps_ui_m3_role(button, LV_STYLE_BG_COLOR, bg, selector);
    ps_ui_m3_num(button, LV_STYLE_BG_OPA, LV_OPA_COVER, selector);
    lv_obj_t *text = lv_obj_get_child(button, 0);
    if (text)
        ps_ui_m3_role(text, LV_STYLE_TEXT_COLOR, fg, selector);
}

static void button_state(lv_obj_t *button, bool checked) {
    lv_obj_set_state(button, LV_STATE_CHECKED, checked);
    lv_obj_t *text = lv_obj_get_child(button, 0);
    if (text)
        lv_obj_set_state(text, LV_STATE_CHECKED, checked);
}

typedef struct {
    int32_t width, height;
    const lv_font_t *font;
} segment_layout_t;

static void connected_sync(m3_tpl_button_group_state_t *tpl, m3_tpl_button_group_cfg_t *cfg,
                           bool animate) {
    lv_obj_t *root = tpl->root;
    int32_t width = lv_obj_get_style_width(root, 0);
    int32_t height = lv_obj_get_style_height(root, 0);
    unsigned existing = tpl->cfg.count;
    segment_layout_t layout[M3_BUTTON_GROUP_MAX_SEGMENTS];
    for (unsigned i = 0; i < existing; ++i) {
        m3_button_group_segment_state_t *segment = &tpl->segments[i];
        layout[i] = (segment_layout_t){lv_obj_get_style_width(segment->touch, 0),
                                       lv_obj_get_style_height(segment->touch, 0),
                                       lv_obj_get_style_text_font(segment->label, 0)};
        cfg->segments[i].label = lv_label_get_text(segment->label);
        cfg->segments[i].disabled = lv_obj_has_state(segment->touch, LV_STATE_DISABLED);
        if (!animate || ps_ui_m3_motion_suspended()) {
            float target = (cfg->selected_mask & (UINT32_C(1) << i)) ? 1.0f : 0.0f;
            segment->selection.position = target;
            segment->selection.target = target;
            segment->selection.velocity = 0;
        }
    }
    m3_tpl_button_group_sync(tpl, cfg);
    lv_obj_set_size(root, width, height);
    for (unsigned i = 0; i < tpl->cfg.count; ++i) {
        m3_button_group_segment_state_t *segment = &tpl->segments[i];
        /* The template copies the text into its LVGL label during sync. */
        tpl->cfg.segments[i].label = NULL;
        if (i < existing) {
            lv_obj_set_size(segment->touch, layout[i].width, layout[i].height);
            ps_ui_m3_ptr(segment->label, LV_STYLE_TEXT_FONT, layout[i].font, 0);
        }
    }
}

static void connected_segment_state(lv_event_t *event) {
    m3_button_group_segment_state_t *segment = lv_event_get_user_data(event);
    m3_tpl_button_group_state_t *tpl = segment->group;
    lv_obj_t *button = segment->touch;
    bool disabled = lv_obj_has_state(button, LV_STATE_DISABLED);
    bool checked = lv_obj_has_state(button, LV_STATE_CHECKED);
    uint32_t bit = UINT32_C(1) << segment->index;
    uint32_t mask = checked ? tpl->cfg.selected_mask | bit : tpl->cfg.selected_mask & ~bit;
    if (mask != tpl->cfg.selected_mask || disabled != tpl->cfg.segments[segment->index].disabled) {
        m3_tpl_button_group_cfg_t cfg = tpl->cfg;
        cfg.selected_mask = mask;
        cfg.multi_select = true;
        connected_sync(tpl, &cfg, false);
        tpl->cfg.multi_select = false;
    }
    lv_obj_set_state(segment->label, LV_STATE_DISABLED, disabled);
}

static void connected_clicked(lv_event_t *event) {
    lv_obj_t *button = lv_event_get_current_target(event);
    ps_ui_m3_connected_group_select(lv_obj_get_parent(button), lv_obj_get_index(button), true);
}

lv_obj_t *ps_ui_m3_connected_group_add(lv_obj_t *bar, const char *label, bool selected,
                                       lv_event_cb_t clicked, void *user_data) {
    m3_tpl_button_group_state_t *tpl = bar ? button_event_data(bar, group_detach_segments) : NULL;
    if (!tpl)
        return NULL;
    unsigned i = tpl->cfg.count;
    lv_obj_t *button;
    if (i < M3_BUTTON_GROUP_MAX_SEGMENTS) {
        m3_tpl_button_group_cfg_t cfg = tpl->cfg;
        cfg.count++;
        cfg.multi_select = true;
        cfg.segments[i].label = label;
        if (selected)
            cfg.selected_mask |= UINT32_C(1) << i;
        connected_sync(tpl, &cfg, false);
        tpl->cfg.multi_select = false;

        m3_button_group_segment_state_t *segment = &tpl->segments[i];
        button = segment->touch;
        expose_button_label(button, segment->face, segment->label);
        int32_t height = ps_ui_m3_compact() ? 32 : 38;
        lv_obj_set_size(button, LV_SIZE_CONTENT, ps_ui_m3_scale_px(height));
        set_pad_hor(button, ps_ui_m3_scale_px(8), 0);
        lv_obj_set_scroll_on_focus(button, true);
        lv_obj_set_ext_click_area(button, ps_ui_m3_scale_px((48 - height) / 2));
        ps_ui_m3_ptr(segment->label, LV_STYLE_TEXT_FONT,
                     ps_ui_m3_font_resolve(ps_ui_m3_font_base(10)), 0);
        lv_obj_add_event_cb(button, connected_segment_state, LV_EVENT_STATE_CHANGED, segment);
    } else {
        /* Retain the incremental API for callers with more than eight segments. */
        button = bar_button(bar, label);
        if (!button)
            return NULL;
        button_roles(button, PS_UI_M3_ROLE_SECONDARY_CONTAINER,
                     PS_UI_M3_ROLE_ON_SECONDARY_CONTAINER, false);
        button_roles(button, PS_UI_M3_ROLE_SECONDARY, PS_UI_M3_ROLE_ON_SECONDARY, true);
        radius_exec(button, ps_ui_m3_scale_px(selected ? 20 : 8));
    }
    button_state(button, selected);
    lv_obj_add_event_cb(button, guard_disabled_click, LV_EVENT_CLICKED | LV_EVENT_PREPROCESS, NULL);
    lv_obj_add_event_cb(button, connected_clicked, LV_EVENT_CLICKED, NULL);
    if (clicked)
        lv_obj_add_event_cb(button, clicked, LV_EVENT_CLICKED, user_data);
    return button;
}

void ps_ui_m3_connected_group_select(lv_obj_t *bar, uint32_t active, bool animate) {
    if (!bar || active >= lv_obj_get_child_count(bar))
        return;
    m3_tpl_button_group_state_t *tpl = button_event_data(bar, group_detach_segments);
    if (!tpl)
        return;
    uint32_t mask = active < tpl->cfg.count ? UINT32_C(1) << active : 0;
    if (tpl->cfg.selected_mask != mask || !animate) {
        m3_tpl_button_group_cfg_t cfg = tpl->cfg;
        cfg.selected_mask = mask;
        connected_sync(tpl, &cfg, animate);
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(bar); ++i) {
        lv_obj_t *button = lv_obj_get_child(bar, (int32_t)i);
        bool selected = i == active;
        button_state(button, selected);
        if (i >= tpl->cfg.count)
            radius_set(button, lv_obj_get_style_radius(button, 0),
                       ps_ui_m3_scale_px(selected ? 20 : 8), animate);
    }
}

lv_obj_t *ps_ui_m3_filter_bar_create(lv_obj_t *parent) {
    lv_obj_t *bar = bar_create(parent);
    if (!bar)
        return NULL;
    ps_ui_m3_style_apply_bg(bar, PS_UI_M3_ROLE_SURFACE_LOW);
    ps_ui_m3_num(bar, LV_STYLE_BORDER_WIDTH, 1, 0);
    ps_ui_m3_role(bar, LV_STYLE_BORDER_COLOR, PS_UI_M3_ROLE_OUTLINE_VARIANT, 0);
    ps_ui_m3_num(bar, LV_STYLE_BORDER_OPA, LV_OPA_COVER, 0);
    ps_ui_m3_num(bar, LV_STYLE_RADIUS, ps_ui_m3_scale_px(16), 0);
    set_pad_all(bar, ps_ui_m3_scale_px(4), 0);
    ps_ui_m3_num(bar, LV_STYLE_PAD_COLUMN, ps_ui_m3_scale_px(4), 0);
    return bar;
}

static void filter_changed(lv_event_t *event) {
    lv_obj_t *button = lv_event_get_current_target(event);
    bool checked = lv_obj_has_state(button, LV_STATE_CHECKED);
    lv_obj_t *text = lv_obj_get_child(button, 0);
    if (text)
        lv_obj_set_state(text, LV_STATE_CHECKED, checked);
    radius_set(button, lv_obj_get_style_radius(button, 0), ps_ui_m3_scale_px(checked ? 8 : 20),
               true);
}

lv_obj_t *ps_ui_m3_filter_bar_add(lv_obj_t *bar, const char *label, bool checked,
                                  lv_event_cb_t changed, void *user_data) {
    lv_obj_t *button = bar_button(bar, label);
    if (!button)
        return NULL;
    ps_ui_m3_button_extend_in_row(button, ps_ui_m3_scale_px(ps_ui_m3_compact() ? 8 : 5));
    lv_obj_set_checkable(button, true);
    lv_obj_set_width(button, 0);
    lv_obj_set_flex_grow(button, 1);
    lv_obj_t *text = lv_obj_get_child(button, 0);
    if (text) {
        lv_obj_set_width(text, LV_PCT(100));
        lv_label_set_long_mode(text, LV_LABEL_LONG_DOT);
    }
    button_roles(button, PS_UI_M3_ROLE_SURFACE_LOW, PS_UI_M3_ROLE_ON_SURFACE_VARIANT, false);
    button_roles(button, PS_UI_M3_ROLE_PRIMARY_CONTAINER, PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER, true);
    button_state(button, checked);
    radius_exec(button, ps_ui_m3_scale_px(checked ? 8 : 20));
    lv_obj_add_event_cb(button, filter_changed, LV_EVENT_VALUE_CHANGED, NULL);
    if (changed)
        lv_obj_add_event_cb(button, changed, LV_EVENT_VALUE_CHANGED, user_data);
    return button;
}

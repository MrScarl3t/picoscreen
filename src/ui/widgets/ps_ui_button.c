/*
 * Purpose: Implements Material 3 buttons, bars, hold, split, and toolbar widgets.
 * Ownership: LVGL parent tree owns widgets; caller owns callbacks and toolbar descriptors.
 * Threading: Single UI thread; hold state is allocated at create and freed on delete.
 * Allocation/lifetime: LVGL objects; hold state freed on delete, no per-frame allocation.
 * Related: ui/widgets/ps_ui_button.h, ui/ps_ui_m3.h
 */
#include "ui/widgets/ps_ui_button.h"

typedef struct {
    ps_ui_m3_color_role_t bg;
    ps_ui_m3_color_role_t fg;
    bool solid;
    bool outline;
    bool danger;
    bool emphasis;
    int32_t radius;
} variant_style_t;

static variant_style_t variant_style(ps_ui_m3_button_variant_t variant) {
    variant_style_t st = {
        PS_UI_M3_ROLE_PRIMARY, PS_UI_M3_ROLE_ON_PRIMARY, true, false, false, true, 12};
    switch (variant) {
    case PS_UI_M3_BUTTON_TONAL:
        st.bg = PS_UI_M3_ROLE_SECONDARY_CONTAINER;
        st.fg = PS_UI_M3_ROLE_ON_SECONDARY_CONTAINER;
        st.emphasis = false;
        break;
    case PS_UI_M3_BUTTON_OUTLINED:
        st.bg = PS_UI_M3_ROLE_SURFACE;
        st.fg = PS_UI_M3_ROLE_ON_SURFACE;
        st.solid = false;
        st.outline = true;
        st.emphasis = false;
        break;
    case PS_UI_M3_BUTTON_TEXT:
        st.bg = PS_UI_M3_ROLE_SURFACE;
        st.fg = PS_UI_M3_ROLE_PRIMARY;
        st.solid = false;
        st.emphasis = false;
        break;
    case PS_UI_M3_BUTTON_STANDARD:
        st.bg = PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH;
        st.fg = PS_UI_M3_ROLE_ON_SURFACE;
        st.outline = true;
        st.emphasis = false;
        break;
    case PS_UI_M3_BUTTON_DANGER:
    case PS_UI_M3_BUTTON_ESTOP:
        st.bg = PS_UI_M3_ROLE_ERROR;
        st.fg = PS_UI_M3_ROLE_ON_ERROR;
        st.outline = true;
        st.danger = true;
        break;
    case PS_UI_M3_BUTTON_PILL:
        st.radius = LV_RADIUS_CIRCLE;
        break;
    case PS_UI_M3_BUTTON_FILLED:
    default:
        break;
    }
    return st;
}

/* Integer RGB scaling so a danger border is a darker red, never a bright ring. */
static uint32_t shade_rgb(uint32_t rgb, uint32_t num, uint32_t den) {
    uint32_t r = (((rgb >> 16) & 0xFFu) * num / den) & 0xFFu;
    uint32_t g = (((rgb >> 8) & 0xFFu) * num / den) & 0xFFu;
    uint32_t b = ((rgb & 0xFFu) * num / den) & 0xFFu;
    return (r << 16) | (g << 8) | b;
}

static const lv_style_prop_t s_radius_props[] = {LV_STYLE_RADIUS, LV_STYLE_PROP_INV};
static lv_style_transition_dsc_t s_radius_pressed = {
    .props = s_radius_props, .path_xcb = NULL, .time = 0};
static lv_style_transition_dsc_t s_radius_released = {
    .props = s_radius_props, .path_xcb = NULL, .time = 0};

static void update_radius_transitions(void) {
    s_radius_pressed.path_xcb = ps_ui_m3_motion_path(PS_UI_M3_SPRING_EFFECTS);
    s_radius_pressed.time = ps_ui_m3_motion_duration(PS_UI_M3_SPRING_EFFECTS, 120);
    s_radius_released.path_xcb = ps_ui_m3_motion_path(PS_UI_M3_SPRING_SPATIAL);
    s_radius_released.time = ps_ui_m3_motion_duration(PS_UI_M3_SPRING_SPATIAL, 180);
}

static void apply_morph(lv_obj_t *button) {
    update_radius_transitions();
    ps_ui_m3_num(button, LV_STYLE_RADIUS, ps_ui_m3_scale_px(6), LV_STATE_PRESSED);
    ps_ui_m3_ptr(button, LV_STYLE_TRANSITION, &s_radius_pressed, LV_STATE_PRESSED);
    ps_ui_m3_ptr(button, LV_STYLE_TRANSITION, &s_radius_released, LV_STATE_DEFAULT);
}

static void apply_variant(lv_obj_t *btn, const variant_style_t *st) {
    if (st->solid)
        ps_ui_m3_style_apply_bg(btn, st->bg);
    ps_ui_m3_num(btn, LV_STYLE_BG_OPA, st->solid ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    if (st->outline) {
        uint32_t border = st->danger ? shade_rgb(ps_ui_m3_color_hex(PS_UI_M3_ROLE_ERROR), 3, 4)
                                     : ps_ui_m3_color_hex(PS_UI_M3_ROLE_OUTLINE_VARIANT);
        ps_ui_m3_num(btn, LV_STYLE_BORDER_WIDTH, 1, 0);
        ps_ui_m3_num(btn, LV_STYLE_BORDER_OPA, LV_OPA_COVER, 0);
        ps_ui_m3_rgb(btn, LV_STYLE_BORDER_COLOR, border, 0);
    } else {
        ps_ui_m3_num(btn, LV_STYLE_BORDER_WIDTH, 0, 0);
        ps_ui_m3_num(btn, LV_STYLE_BORDER_OPA, LV_OPA_TRANSP, 0);
    }
    ps_ui_m3_num(btn, LV_STYLE_RADIUS,
                 st->radius == LV_RADIUS_CIRCLE ? st->radius : ps_ui_m3_scale_px(st->radius), 0);
    /* Focus/checked states must never draw a white or primary ring. */
    ps_ui_m3_num(btn, LV_STYLE_OUTLINE_WIDTH, 0, LV_STATE_FOCUSED);
    ps_ui_m3_num(btn, LV_STYLE_OUTLINE_WIDTH, 0, LV_STATE_FOCUS_KEY);
    ps_ui_m3_num(btn, LV_STYLE_OUTLINE_OPA, LV_OPA_TRANSP, LV_STATE_FOCUSED);
    ps_ui_m3_num(btn, LV_STYLE_OUTLINE_OPA, LV_OPA_TRANSP, LV_STATE_FOCUS_KEY);
    ps_ui_m3_num(btn, LV_STYLE_SHADOW_WIDTH, 0, LV_STATE_FOCUSED);
    ps_ui_m3_num(btn, LV_STYLE_SHADOW_WIDTH, 0, LV_STATE_FOCUS_KEY);
}

static void button_label_state_cb(lv_event_t *e) {
    lv_obj_t *button = lv_event_get_current_target(e);
    lv_obj_t *label = lv_event_get_user_data(e);
    lv_obj_set_state(label, LV_STATE_CHECKED, lv_obj_has_state(button, LV_STATE_CHECKED));
    lv_obj_set_state(label, LV_STATE_DISABLED, lv_obj_has_state(button, LV_STATE_DISABLED));
}

static void set_pad_hor(lv_obj_t *obj, int32_t value, lv_style_selector_t sel) {
    ps_ui_m3_num(obj, LV_STYLE_PAD_LEFT, value, sel);
    ps_ui_m3_num(obj, LV_STYLE_PAD_RIGHT, value, sel);
}

static void set_pad_ver(lv_obj_t *obj, int32_t value, lv_style_selector_t sel) {
    ps_ui_m3_num(obj, LV_STYLE_PAD_TOP, value, sel);
    ps_ui_m3_num(obj, LV_STYLE_PAD_BOTTOM, value, sel);
}

static void set_pad_all(lv_obj_t *obj, int32_t value, lv_style_selector_t sel) {
    set_pad_hor(obj, value, sel);
    set_pad_ver(obj, value, sel);
}

static void allow_child_shadows(lv_obj_t *obj, int32_t ext_px) {
    lv_obj_set_overflow_visible(obj, true);
    lv_obj_set_ext_draw_size(obj, ext_px);
    lv_obj_refresh_ext_draw_size(obj);
}

static lv_obj_t *make_button(lv_obj_t *parent, const char *label,
                             ps_ui_m3_button_variant_t variant) {
    variant_style_t st = variant_style(variant);
    bool compact = ps_ui_m3_compact();
    bool estop = variant == PS_UI_M3_BUTTON_ESTOP;
    int32_t min_h = estop ? (compact ? 44 : 48) : (compact ? 32 : 44);

    lv_obj_t *btn = lv_button_create(parent);
    if (!btn)
        return NULL;
    lv_obj_set_scrollable(btn, false);
    ps_ui_m3_num(btn, LV_STYLE_MIN_HEIGHT, ps_ui_m3_scale_px(min_h), 0);
    ps_ui_m3_num(btn, LV_STYLE_SHADOW_WIDTH, 0, 0);
    ps_ui_m3_num(btn, LV_STYLE_MIN_WIDTH, ps_ui_m3_scale_px(compact ? 40 : 64), 0);
    set_pad_hor(btn, ps_ui_m3_scale_px(compact ? 8 : 16), 0);
    set_pad_ver(btn, ps_ui_m3_scale_px(compact ? 4 : 8), 0);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_ext_click_area(
        btn, ps_ui_m3_scale_px(compact ? 8 : 6)); /* >= 48 px compact touch target */
    apply_variant(btn, &st);
    apply_morph(btn);
    if (st.solid)
        ps_ui_m3_num(btn, LV_STYLE_BG_OPA, LV_OPA_80, LV_STATE_PRESSED);
    lv_obj_t *text = ps_ui_m3_label_create(btn, label, PS_UI_M3_TEXT_LABEL, st.fg);
    if (!text)
        return btn;
    if (compact || st.emphasis)
        ps_ui_m3_ptr(
            text, LV_STYLE_TEXT_FONT,
            ps_ui_m3_tokens_font_resolve(compact ? ps_ui_m3_font_base(10) : ps_ui_m3_font_base(16)),
            0);
    ps_ui_m3_num(text, LV_STYLE_TRANSLATE_Y,
                 ps_ui_m3_tokens_font_family() == PS_UI_M3_FONT_MONO ? 0 : 1, 0);
    lv_obj_center(text);
    if (!st.danger) {
        bool tonal = variant == PS_UI_M3_BUTTON_TONAL;
        ps_ui_m3_role(btn, LV_STYLE_BG_COLOR,
                      tonal ? PS_UI_M3_ROLE_PRIMARY : PS_UI_M3_ROLE_PRIMARY_CONTAINER,
                      LV_STATE_CHECKED);
        ps_ui_m3_num(btn, LV_STYLE_BG_OPA, LV_OPA_COVER, LV_STATE_CHECKED);
        lv_obj_add_style(text,
                         ps_ui_m3_fg_style(tonal ? PS_UI_M3_ROLE_ON_PRIMARY
                                                 : PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER),
                         LV_STATE_CHECKED);
    }
    ps_ui_m3_role(btn, LV_STYLE_BG_COLOR, PS_UI_M3_ROLE_ON_SURFACE, LV_STATE_DISABLED);
    ps_ui_m3_num(btn, LV_STYLE_BG_OPA, st.solid ? (LV_OPA_COVER * 12 + 50) / 100 : LV_OPA_TRANSP,
                 LV_STATE_DISABLED);
    ps_ui_m3_role(btn, LV_STYLE_BORDER_COLOR, PS_UI_M3_ROLE_ON_SURFACE, LV_STATE_DISABLED);
    ps_ui_m3_num(btn, LV_STYLE_BORDER_OPA, LV_OPA_20, LV_STATE_DISABLED);
    ps_ui_m3_num(btn, LV_STYLE_RECOLOR_OPA, LV_OPA_TRANSP, LV_STATE_DISABLED);
    lv_obj_add_style(text, ps_ui_m3_fg_style(PS_UI_M3_ROLE_ON_SURFACE), LV_STATE_DISABLED);
    ps_ui_m3_num(text, LV_STYLE_TEXT_OPA, LV_OPA_70, LV_STATE_DISABLED);
    lv_obj_add_event_cb(btn, button_label_state_cb, LV_EVENT_STATE_CHANGED, text);
    return btn;
}

lv_obj_t *ps_ui_m3_button_create(lv_obj_t *parent, const char *label,
                                 ps_ui_m3_button_variant_t variant) {
    return make_button(parent, label, variant);
}

void ps_ui_m3_button_set_label(lv_obj_t *button, const char *label) {
    if (!button)
        return;
    lv_obj_t *text = lv_obj_get_child(button, 0);
    if (text)
        lv_label_set_text(text, label ? label : "");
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

lv_obj_t *ps_ui_m3_button_group_create(lv_obj_t *parent) {
    lv_obj_t *group = lv_obj_create(parent);
    if (!group)
        return NULL;
    lv_obj_set_scrollable(group, false);
    lv_obj_set_size(group, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    ps_ui_m3_num(group, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    ps_ui_m3_num(group, LV_STYLE_BORDER_WIDTH, 0, 0);
    set_pad_all(group, 0, 0);
    ps_ui_m3_num(group, LV_STYLE_PAD_COLUMN, ps_ui_m3_space(2), 0);
    ps_ui_m3_num(group, LV_STYLE_PAD_ROW, ps_ui_m3_space(2), 0);
    lv_obj_set_flex_flow(group, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(group, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return group;
}

void ps_ui_m3_button_group_add(lv_obj_t *group, lv_obj_t *button) {
    if (!group || !button)
        return;
    if (lv_obj_get_parent(button) != group)
        lv_obj_set_parent(button, group);
}

lv_obj_t *ps_ui_m3_split_button_create(lv_obj_t *parent, const char *label,
                                       const char *menu_label) {
    lv_obj_t *row = lv_obj_create(parent);
    if (!row)
        return NULL;
    lv_obj_set_scrollable(row, false);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    ps_ui_m3_num(row, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    ps_ui_m3_num(row, LV_STYLE_BORDER_WIDTH, 0, 0);
    set_pad_all(row, 0, 0);
    ps_ui_m3_num(row, LV_STYLE_PAD_COLUMN, 2, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    ps_ui_m3_button_create(row, label, PS_UI_M3_BUTTON_FILLED);
    lv_obj_t *menu_btn =
        ps_ui_m3_button_create(row, menu_label ? menu_label : "v", PS_UI_M3_BUTTON_TONAL);
    if (!menu_btn)
        return row;
    ps_ui_m3_num(menu_btn, LV_STYLE_MIN_WIDTH, 48, 0);
    set_pad_hor(menu_btn, 8, 0);
    return row;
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
    hold_state_t *st = NULL;
    for (uint32_t i = 0; i < lv_obj_get_event_count(btn); i++) {
        lv_event_dsc_t *event = lv_obj_get_event_dsc(btn, i);
        if (event && lv_event_dsc_get_cb(event) == hold_delete_cb) {
            st = lv_event_dsc_get_user_data(event);
            break;
        }
    }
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

/* Floating toolbar and paired action button. */
static void elevation(lv_obj_t *obj) {
    ps_ui_m3_role(obj, LV_STYLE_SHADOW_COLOR, PS_UI_M3_ROLE_SHADOW, 0);
    ps_ui_m3_num(obj, LV_STYLE_SHADOW_WIDTH, ps_ui_m3_scale_px(12), 0);
    ps_ui_m3_num(obj, LV_STYLE_SHADOW_OFFSET_Y, ps_ui_m3_scale_px(3), 0);
    ps_ui_m3_num(obj, LV_STYLE_SHADOW_SPREAD, 0, 0);
    ps_ui_m3_num(obj, LV_STYLE_SHADOW_OPA, ps_ui_m3_dark() ? LV_OPA_60 : LV_OPA_30, 0);
}

static lv_obj_t *toolbar_row(lv_obj_t *parent) {
    lv_obj_t *obj = lv_obj_create(parent);
    if (!obj)
        return NULL;
    lv_obj_remove_style_all(obj);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, false);
    lv_obj_set_flex_flow(obj, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(obj, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return obj;
}

static lv_obj_t *toolbar_button(lv_obj_t *parent, const ps_ui_m3_toolbar_action_t *action,
                                bool fab) {
    ps_ui_m3_button_variant_t variant = fab                  ? PS_UI_M3_BUTTON_FILLED
                                        : action->emphasized ? PS_UI_M3_BUTTON_TONAL
                                                             : PS_UI_M3_BUTTON_TEXT;
    lv_obj_t *button = ps_ui_m3_button_create(parent, action->icon, variant);
    if (!button)
        return NULL;
    int32_t size = ps_ui_m3_scale_px(fab ? 44 : 34);
    lv_obj_set_size(button, size, size);
    ps_ui_m3_num(button, LV_STYLE_MIN_HEIGHT, 0, 0);
    ps_ui_m3_num(button, LV_STYLE_MIN_WIDTH, 0, 0);
    set_pad_all(button, 0, 0);
    ps_ui_m3_num(button, LV_STYLE_RADIUS, ps_ui_m3_scale_px(fab ? 14 : 17), 0);
    lv_obj_set_ext_click_area(button, ps_ui_m3_scale_px(fab ? 2 : 7));
    lv_obj_set_state(button, LV_STATE_DISABLED, action->disabled);
    if (action->clicked)
        lv_obj_add_event_cb(button, action->clicked, LV_EVENT_CLICKED, action->user_data);
    if (fab)
        elevation(button);
    return button;
}

lv_obj_t *ps_ui_m3_floating_toolbar_create(lv_obj_t *parent,
                                           const ps_ui_m3_toolbar_action_t *actions, uint32_t count,
                                           const ps_ui_m3_toolbar_action_t *fab) {
    lv_obj_t *outer = toolbar_row(parent);
    if (!outer)
        return NULL;
    lv_obj_set_size(outer, LV_PCT(100), LV_SIZE_CONTENT);
    ps_ui_m3_num(outer, LV_STYLE_PAD_COLUMN, ps_ui_m3_scale_px(10), 0);
    allow_child_shadows(outer, ps_ui_m3_scale_px(18));

    lv_obj_t *bar = toolbar_row(outer);
    if (!bar)
        return outer;
    lv_obj_set_size(bar, LV_SIZE_CONTENT, ps_ui_m3_scale_px(44));
    bool dark = ps_ui_m3_dark();
    ps_ui_m3_style_apply_fill(bar,
                              dark ? PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH : PS_UI_M3_ROLE_SURFACE);
    ps_ui_m3_num(bar, LV_STYLE_RADIUS, LV_RADIUS_CIRCLE, 0);
    ps_ui_m3_num(bar, LV_STYLE_BORDER_WIDTH, dark ? 1 : 0, 0);
    ps_ui_m3_role(bar, LV_STYLE_BORDER_COLOR, PS_UI_M3_ROLE_OUTLINE_VARIANT, 0);
    ps_ui_m3_num(bar, LV_STYLE_BORDER_OPA, LV_OPA_40, 0);
    set_pad_hor(bar, ps_ui_m3_scale_px(8), 0);
    ps_ui_m3_num(bar, LV_STYLE_PAD_COLUMN, ps_ui_m3_scale_px(6), 0);
    elevation(bar);
    if (actions) {
        for (uint32_t i = 0; i < count; ++i)
            toolbar_button(bar, &actions[i], false);
    }
    if (fab)
        toolbar_button(outer, fab, true);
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

static lv_obj_t *connected_selected(lv_obj_t *bar) {
    for (uint32_t i = 0; i < lv_obj_get_child_count(bar); i++) {
        lv_obj_t *button = lv_obj_get_child(bar, (int32_t)i);
        if (lv_obj_has_state(button, LV_STATE_CHECKED))
            return button;
    }
    return NULL;
}

static int32_t indicator_center(lv_obj_t *bar, lv_obj_t *button) {
    lv_area_t bounds, track;
    lv_obj_get_coords(button, &bounds);
    lv_obj_get_coords(bar, &track);
    return (bounds.x1 + bounds.x2) / 2 - track.x1;
}

static void indicator_tick(void *bar, int32_t value) {
    (void)value;
    lv_obj_invalidate(bar);
}

static void indicator_draw(lv_event_t *event) {
    lv_obj_t *bar = lv_event_get_current_target(event);
    lv_obj_t *button = connected_selected(bar);
    if (!button || !lv_obj_is_visible(button))
        return;
    lv_area_t bounds, track;
    lv_obj_get_coords(button, &bounds);
    lv_obj_get_coords(bar, &track);
    lv_anim_t *anim = lv_anim_get(bar, indicator_tick);
    int32_t center = indicator_center(bar, button);
    if (anim && ps_ui_m3_motion_mode() != PS_UI_M3_MOTION_OFF)
        center = anim->current_value;
    center += track.x1;
    int32_t width = LV_MIN(lv_area_get_width(&bounds) / 3, ps_ui_m3_scale_px(24));
    int32_t height = LV_MAX(2, ps_ui_m3_scale_px(3));
    int32_t bottom = bounds.y2 - ps_ui_m3_scale_px(2);
    lv_area_t area = {center - width / 2, bottom - height + 1, center + width / 2, bottom};
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = ps_ui_m3_role_color(PS_UI_M3_ROLE_ON_PRIMARY);
    dsc.bg_opa = LV_OPA_COVER;
    dsc.border_color = ps_ui_m3_role_color(PS_UI_M3_ROLE_PRIMARY);
    dsc.border_width = 1;
    dsc.border_opa = LV_OPA_COVER;
    dsc.radius = LV_RADIUS_CIRCLE;
    lv_draw_rect(lv_event_get_layer(event), &dsc, &area);
}

static void indicator_slide(lv_obj_t *bar, lv_obj_t *previous, lv_obj_t *next, bool animate) {
    if (previous == next && animate && ps_ui_m3_motion_mode() != PS_UI_M3_MOTION_OFF)
        return;
    uint32_t duration = animate ? ps_ui_m3_motion_duration(PS_UI_M3_SPRING_SPATIAL, 200) : 0;
    lv_obj_update_layout(bar);
    lv_anim_t *running = lv_anim_get(bar, indicator_tick);
    int32_t from =
        running ? running->current_value : (previous ? indicator_center(bar, previous) : 0);
    lv_anim_delete(bar, indicator_tick);
    lv_obj_invalidate(bar);
    if (!duration || !previous || previous == next)
        return;
    int32_t to = indicator_center(bar, next);
    if (from == to)
        return;
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, bar);
    lv_anim_set_exec_cb(&anim, indicator_tick);
    lv_anim_set_values(&anim, from, to);
    lv_anim_set_duration(&anim, duration);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_start(&anim);
}

lv_obj_t *ps_ui_m3_connected_group_create(lv_obj_t *parent) {
    lv_obj_t *bar = bar_create(parent);
    if (!bar)
        return NULL;
    ps_ui_m3_num(bar, LV_STYLE_PAD_COLUMN, ps_ui_m3_scale_px(3), 0);
    lv_obj_add_event_cb(bar, indicator_draw, LV_EVENT_DRAW_POST_END, NULL);
    return bar;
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
    lv_obj_t *text =
        ps_ui_m3_label_create(button, label, PS_UI_M3_TEXT_CAPTION, PS_UI_M3_ROLE_ON_SURFACE);
    if (!text)
        return button;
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

static void connected_clicked(lv_event_t *event) {
    lv_obj_t *button = lv_event_get_current_target(event);
    if (!lv_obj_has_state(button, LV_STATE_DISABLED))
        ps_ui_m3_connected_group_select(lv_obj_get_parent(button), lv_obj_get_index(button), true);
}

lv_obj_t *ps_ui_m3_connected_group_add(lv_obj_t *bar, const char *label, bool selected,
                                       lv_event_cb_t clicked, void *user_data) {
    lv_obj_t *button = bar_button(bar, label);
    if (!button)
        return NULL;
    button_roles(button, PS_UI_M3_ROLE_SECONDARY_CONTAINER, PS_UI_M3_ROLE_ON_SECONDARY_CONTAINER,
                 false);
    button_roles(button, PS_UI_M3_ROLE_PRIMARY, PS_UI_M3_ROLE_ON_PRIMARY, true);
    button_state(button, selected);
    radius_exec(button, ps_ui_m3_scale_px(selected ? 20 : 8));
    lv_obj_add_event_cb(button, connected_clicked, LV_EVENT_CLICKED, NULL);
    if (clicked)
        lv_obj_add_event_cb(button, clicked, LV_EVENT_CLICKED, user_data);
    return button;
}

void ps_ui_m3_connected_group_select(lv_obj_t *bar, uint32_t active, bool animate) {
    if (!bar || active >= lv_obj_get_child_count(bar))
        return;
    lv_obj_t *previous = connected_selected(bar);
    lv_obj_t *next = lv_obj_get_child(bar, (int32_t)active);
    indicator_slide(bar, previous, next, animate);
    for (uint32_t i = 0; i < lv_obj_get_child_count(bar); ++i) {
        lv_obj_t *button = lv_obj_get_child(bar, (int32_t)i);
        bool selected = i == active;
        int32_t old_radius = lv_obj_get_style_radius(button, 0);
        button_state(button, selected);
        radius_set(button, old_radius, ps_ui_m3_scale_px(selected ? 20 : 8), animate);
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

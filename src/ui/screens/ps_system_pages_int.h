/*
 * Purpose: Shared subpage building blocks (card, info row, action, note) for System pages.
 * Ownership: Helpers create children of the caller's parent; caller owns the tree.
 * Threading: Single UI thread only; no shared state.
 * Lifetime: Returned objects are borrowed LVGL children; no heap.
 * Related: ps_system_pages.c, ps_system_display.c, ps_system_recovery.c, ps_system_utility.c
 */
#ifndef PS_SYSTEM_PAGES_INT_H
#define PS_SYSTEM_PAGES_INT_H

#include "ui/widgets/ps_ui_widgets.h"
#include <stdio.h>
#include <string.h>

#include "config/ps_policy.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modal_reset.h"

/* Informational subpages that live in ps_system_pages_info.c. */
void ps_system_build_updates_page(lv_obj_t *parent, const ps_ui_ctx *ctx);
void ps_system_build_about_page(lv_obj_t *parent, const ps_ui_ctx *ctx);

/* Caption heading used above grouped settings rows. */
static inline lv_obj_t *ps_sys_heading(lv_obj_t *parent, const char *text) {
    lv_obj_t *label = ps_ui_label(parent, text, PS_UI_M3_TEXT_CAPTION, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(label, &lv_font_montserrat_12);
    return label;
}

/* Descriptions borrow static locale strings and use the existing toast layer. */
static inline void ps_sys_description_pressed(lv_event_t *event) {
    ps_ui_toast_show(lv_event_get_user_data(event), 3400, false);
}

static inline void ps_sys_describe(lv_obj_t *title, const char *description) {
    if (!title || !description)
        return;
    lv_obj_set_clickable(title, true);
    lv_obj_add_event_cb(title, ps_sys_description_pressed, LV_EVENT_LONG_PRESSED,
                        (void *)description);
}

static inline const char *ps_sys_description(const char *key) {
    if (strcmp(key, "home.overview_mode") == 0)
        return PS_UI_TR(help_overview);
    if (strcmp(key, "theme.theme_mode") == 0)
        return PS_UI_TR(help_appearance);
    if (strcmp(key, "theme.motion_level") == 0 || strcmp(key, "theme.motion_speed") == 0)
        return PS_UI_TR(help_motion);
    if (strcmp(key, "theme.font") == 0)
        return PS_UI_TR(help_font);
    if (strcmp(key, "display.auto_sleep") == 0)
        return PS_UI_TR(help_timeout);
    if (strcmp(key, "display.ambient_mode") == 0)
        return PS_UI_TR(sleep_explanation);
    if (strcmp(key, "ui.estop_mode") == 0)
        return PS_UI_TR(estop_explanation);
    if (strcmp(key, "ui.touch_lock_hold_ms") == 0)
        return PS_UI_TR(help_touch_lock);
    if (strcmp(key, "ui.fault_attention") == 0)
        return PS_UI_TR(help_fault);
    if (strcmp(key, "ui.language") == 0)
        return PS_UI_TR(help_language);
    if (strcmp(key, "ui.log_level") == 0)
        return PS_UI_TR(verbose_log);
    if (strcmp(key, "display.sleep_during_print") == 0)
        return PS_UI_TR(help_sleep_print);
    if (strcmp(key, "display.ambient_content") == 0)
        return PS_UI_TR(help_ambient_content);
    if (strcmp(key, "display.ambient_pixel_shift") == 0)
        return PS_UI_TR(help_pixel_shift);
    if (strcmp(key, "ui.display_rotate") == 0)
        return PS_UI_TR(help_rotation);
    if (strcmp(key, "display.screen_diagonal_in") == 0)
        return PS_UI_TR(help_screen_size);
    if (strcmp(key, "ui.file_layout") == 0)
        return PS_UI_TR(help_files);
    return NULL;
}

static inline void ps_sys_describe_segment(lv_obj_t *segment, const char *key) {
    if (!segment || lv_obj_get_index(segment) == 0)
        return;
    lv_obj_t *heading =
        lv_obj_get_child(lv_obj_get_parent(segment), (int32_t)lv_obj_get_index(segment) - 1);
    ps_sys_describe(heading, ps_sys_description(key));
}

/* Applies OEM lock state to a widget tree and records that a lock was shown. */
static inline bool ps_sys_policy_gate(lv_obj_t *obj, bool allowed, bool *locked) {
    if (allowed)
        return true;
    if (locked)
        *locked = true;
    if (obj) {
        lv_obj_add_state(obj, LV_STATE_DISABLED);
        for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
            lv_obj_add_state(lv_obj_get_child(obj, (int32_t)i), LV_STATE_DISABLED);
    }
    return false;
}

/* Segment helper: disables when policy denies and binds hold-to-reset when allowed. */
static inline void ps_sys_policy_segment(lv_obj_t *seg, const char *title, const char *key,
                                         bool *locked) {
    ps_sys_describe_segment(seg, key);
    if (ps_sys_policy_gate(seg, ps_policy_setting_key_allowed(key), locked))
        ps_modal_reset_attach_segment(seg, title, key, NULL);
}

/* Labelled full-width segmented control row on the 4 px grid. */
static inline lv_obj_t *ps_sys_segment_row(lv_obj_t *body, const char *title,
                                           const char *const *labels, uint32_t count,
                                           uint32_t active, lv_event_cb_t cb) {
    (void)ps_sys_heading(body, title);
    lv_obj_t *seg = ps_ui_segment(body, labels, count, active, cb);
    lv_obj_set_width(seg, LV_PCT(100));
    ps_ui_segment_fill(seg);
    for (uint32_t i = 0; seg && i < lv_obj_get_child_count(seg); i++)
        lv_obj_set_ext_click_area(lv_obj_get_child(seg, (int32_t)i), ps_ui_m3_scale_px(9));
    return seg;
}

static inline int32_t ps_sys_clamp_index(int32_t value, int32_t low, int32_t high,
                                         int32_t fallback) {
    return (value >= low && value <= high) ? value : fallback;
}

static inline int32_t ps_sys_clamp_range(int32_t value, int32_t low, int32_t high) {
    return value < low ? low : value > high ? high : value;
}

/* Display ambient/AOD card builder implemented in ps_system_pages_info.c. */
void ps_system_build_display_ambient_page(lv_obj_t *parent, const ps_ui_ctx *ctx);

/* Full-width content-height standard card with a content-height body slot. */
static inline ps_card_parts ps_sys_card(lv_obj_t *parent) {
    ps_card_parts card = ps_ui_card(parent, NULL, PS_UI_M3_CARD_STANDARD);
    lv_obj_set_size(card.card, LV_PCT(100), LV_SIZE_CONTENT);
    if (card.body)
        lv_obj_set_height(card.body, LV_SIZE_CONTENT);
    ps_ui_card_inset(&card, PS_UI_CARD_COMPACT);
    return card;
}

/* Label/value row; the value ellipsises instead of wrapping. */
static inline void ps_sys_info(lv_obj_t *body, const char *label, const char *value) {
    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *left =
        ps_ui_label(row, label, PS_UI_M3_TEXT_CAPTION, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_single_line(left);
    lv_obj_t *right = ps_ui_label(row, value, PS_UI_M3_TEXT_CAPTION, PS_UI_M3_ROLE_ON_SURFACE);
    lv_obj_set_width(right, LV_PCT(58));
    lv_label_set_long_mode(right, LV_LABEL_LONG_DOT);
}

/* Content-width 34 px action button with a 48 px effective touch target (34 + 2*7). */
static inline lv_obj_t *ps_sys_action(lv_obj_t *body, const char *label, lv_event_cb_t cb,
                                      void *data, ps_ui_m3_button_variant_t variant) {
    lv_obj_t *button = ps_ui_m3_button_create(body, label, variant);
    lv_obj_set_width(button, LV_SIZE_CONTENT);
    lv_obj_set_height(button, 34);
    ps_ui_dense(button);
    lv_obj_set_ext_click_area(button, 7);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, data);
    return button;
}

/* Wrapping 10 px explanatory note in the muted role. */
static inline void ps_sys_note(lv_obj_t *body, const char *text) {
    lv_obj_t *label = ps_ui_caption(body, text, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(label, LV_PCT(100));
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    ps_ui_text_font(label, &lv_font_montserrat_10);
}

/* Content-height token-coloured row tile used by recovery, events, and guide rows. */
static inline lv_obj_t *ps_sys_tile(lv_obj_t *parent, ps_ui_m3_role_t bg) {
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_set_scrollable(box, false);
    lv_obj_set_width(box, LV_PCT(100));
    lv_obj_set_height(box, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    ps_ui_pad(box, ps_ui_m3_space(1), ps_ui_m3_space(1), 0);
    ps_ui_m3_style_apply_bg(box, bg);
    ps_ui_m3_style_apply_outline(box, PS_UI_M3_ROLE_OUTLINE_VARIANT);
    ps_ui_m3_style_apply_shape(box, PS_UI_M3_SHAPE_SM);
    return box;
}

/* Shared auto-sleep choice mapping for Display and Safety cards. */
static inline bool ps_sys_sleep_in_ladder(int32_t seconds) {
    static const int32_t values[7] = {0, 60, 180, 300, 600, 900, 1800};
    for (int32_t i = 0; i < 7; i++)
        if (values[i] == seconds)
            return true;
    return false;
}
/* Returns the ladder index, or -1 when the stored timeout is a custom value. */
static inline int32_t ps_sys_sleep_index(int32_t seconds) {
    static const int32_t values[7] = {0, 60, 180, 300, 600, 900, 1800};
    for (int32_t i = 0; i < 7; i++)
        if (values[i] == seconds)
            return i;
    return -1;
}
/* Appends a custom-timeout note when the stored value is not on the ladder. */
static inline void ps_sys_sleep_custom_note(lv_obj_t *body, int32_t seconds) {
    if (ps_sys_sleep_in_ladder(seconds))
        return;
    char text[48];
    snprintf(text, sizeof(text), "%s: %d s", PS_UI_TR(display_timeout), (int)seconds);
    ps_sys_note(body, text);
}
static inline int32_t ps_sys_sleep_seconds(int32_t index) {
    static const int32_t values[7] = {0, 60, 180, 300, 600, 900, 1800};
    if (index < 0 || index > 6)
        index = 4;
    return values[index];
}

/* Forwards a typed System action to the UI action observer. */
static inline bool ps_sys_request_action(ps_ui_action action, int32_t arg) {
    return ps_ui_request_action(action, arg);
}

/* Refreshes the active screen after a confirmed action on the next LVGL tick. */
static inline void ps_sys_refresh_cb(void *unused) {
    (void)unused;
    ps_ui_refresh_screen();
}
static inline void ps_sys_refresh_async(void) {
    lv_async_call(ps_sys_refresh_cb, NULL);
}

#endif /* PS_SYSTEM_PAGES_INT_H */

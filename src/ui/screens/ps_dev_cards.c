/*
 * Purpose: Builds the Developer Mode qualitative resource-impact control cards.
 * Ownership: Appends LVGL children to the caller's container; owns no retained state.
 * Threading: Single UI thread; callbacks notify settings and queue an async screen refresh.
 * Lifetime: Created widgets are LVGL-owned by the parent tree.
 * Related: ui/screens/ps_dev_int.h, ui/screens/ps_dev.c, ui/ps_ui_util.h
 */
#include "ui/screens/ps_dev_int.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "config/ps_policy.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"

#if !PS_OEM_LOCK_DEV
typedef enum {
    F_SHOW_GRAPH = 0,
    F_HISTORY,
    F_OVERVIEW,
    F_THUMBNAILS,
    F_ANIMATIONS,
    F_MOTION,
    F_POLL,
    F_CHANGED_ONLY,
    F_CONSOLE,
    F_DEBUG,
    F_TOUCH
} dev_field;

typedef struct dev_card {
    const char *title;
    const char *desc;
    const char *cpu;
    const char *ram;
    dev_field field;
    const char *const *labels;
    uint8_t count;
    lv_event_cb_t cb;
} dev_card;

static const char *const k_toggle[] = {"Off", "On"};
static const char *const k_history[] = {"30", "60", "120"};
static const char *const k_overview[] = {"None", "Status", "Actions", "System"};
static const char *const k_motion[] = {"Off", "Essential", "Full"};
static const char *const k_poll[] = {"1 Hz", "2 Hz", "4 Hz"};
static const char *const k_console[] = {"50", "100", "200"};

static void refresh_async(void *unused) {
    (void)unused;
    ps_ui_refresh_screen();
}

static void notify_async(ps_ui_setting_kind kind, int32_t value) {
    ps_ui_notify_setting(kind, value);
    lv_async_call(refresh_async, NULL);
}

static void map_value(lv_event_t *e, ps_ui_setting_kind kind, const int32_t *values,
                      uint32_t count) {
    uint32_t index = (uint32_t)(intptr_t)lv_event_get_user_data(e);
    if (index >= count)
        return;
    notify_async(kind, values[index]);
}

#define TOGGLE_CB(name, kind)                                           \
    static void name(lv_event_t *e) {                                   \
        uint32_t index = (uint32_t)(intptr_t)lv_event_get_user_data(e); \
        notify_async(kind, index ? 1 : 0);                              \
    }

TOGGLE_CB(show_graph_cb, PS_UI_SETTING_SHOW_GRAPH)
TOGGLE_CB(thumbnails_cb, PS_UI_SETTING_THUMBNAILS)
TOGGLE_CB(animations_cb, PS_UI_SETTING_ANIMATIONS)
TOGGLE_CB(changed_cb, PS_UI_SETTING_CHANGED_ONLY)
TOGGLE_CB(debug_cb, PS_UI_SETTING_DEBUG_OVERLAY)
TOGGLE_CB(touch_cb, PS_UI_SETTING_TOUCH_TARGETS)

static void history_cb(lv_event_t *e) {
    static const int32_t values[] = {30, 60, 120};
    map_value(e, PS_UI_SETTING_GRAPH_HISTORY_PTS, values, 3);
}

static void overview_cb(lv_event_t *e) {
    static const int32_t values[] = {0, 1, 2, 3};
    map_value(e, PS_UI_SETTING_OVERVIEW_MODE, values, 4);
}

static void motion_cb(lv_event_t *e) {
    static const int32_t values[] = {0, 1, 2};
    map_value(e, PS_UI_SETTING_MOTION_LEVEL, values, 3);
}

static void poll_cb(lv_event_t *e) {
    static const int32_t values[] = {1, 2, 4};
    map_value(e, PS_UI_SETTING_POLL_RATE_HZ, values, 3);
}

static void console_cb(lv_event_t *e) {
    static const int32_t values[] = {50, 100, 200};
    map_value(e, PS_UI_SETTING_CONSOLE_LIMIT, values, 3);
}

static uint32_t card_active(dev_field field, const ps_ui_model *m) {
    switch (field) {
    case F_SHOW_GRAPH:
        return m->show_graph ? 1u : 0u;
    case F_HISTORY:
        if (m->graph_history_pts == 30)
            return 0u;
        if (m->graph_history_pts == 120)
            return 2u;
        return 1u;
    case F_OVERVIEW:
        return (m->overview_mode >= 0 && m->overview_mode <= 3) ? (uint32_t)m->overview_mode : 0u;
    case F_THUMBNAILS:
        return m->thumbnails ? 1u : 0u;
    case F_ANIMATIONS:
        return m->animations ? 1u : 0u;
    case F_MOTION:
        return (m->motion_level >= 0 && m->motion_level <= 2) ? (uint32_t)m->motion_level : 0u;
    case F_POLL:
        if (m->poll_rate_hz == 1)
            return 0u;
        if (m->poll_rate_hz == 2)
            return 1u;
        return 2u;
    case F_CHANGED_ONLY:
        return m->changed_only ? 1u : 0u;
    case F_CONSOLE:
        if (m->console_limit <= 75)
            return 0u;
        if (m->console_limit <= 150)
            return 1u;
        return 2u;
    case F_DEBUG:
        return m->debug_overlay ? 1u : 0u;
    case F_TOUCH:
        return m->touch_targets ? 1u : 0u;
    default:
        return 0u;
    }
}

static m3e_role_t impact_bg(const char *level) {
    if (strcmp(level, "High") == 0)
        return M3E_ROLE_WARNING;
    if (strcmp(level, "Medium") == 0)
        return M3E_ROLE_PRIMARY_CONTAINER;
    return M3E_ROLE_SURFACE_CONTAINER_HIGH;
}

static m3e_role_t impact_fg(const char *level) {
    m3e_role_t bg = impact_bg(level);
    if (bg == M3E_ROLE_WARNING)
        return M3E_ROLE_ON_WARNING;
    if (bg == M3E_ROLE_PRIMARY_CONTAINER)
        return M3E_ROLE_ON_PRIMARY_CONTAINER;
    return M3E_ROLE_ON_SURFACE_VARIANT;
}

static const dev_card k_cards[] = {
    {"Home temperature graph", "Continuous history chart", "Medium", "Low", F_SHOW_GRAPH, k_toggle,
     2, show_graph_cb},
    {"Temperature history length", "More samples in the chart", "Low", "Medium", F_HISTORY,
     k_history, 3, history_cb},
    {"Home graph replacement",
     "None expands the existing Home controls. Other options show a lightweight overview when "
     "history is disabled.",
     "Low", "Low", F_OVERVIEW, k_overview, 4, overview_cb},
    {"G-code thumbnails", "Image decode and bounded cache", "Medium", "Medium", F_THUMBNAILS,
     k_toggle, 2, thumbnails_cb},
    {"UI animations", "Decorative motion; fault alerts unaffected", "Medium", "Low", F_ANIMATIONS,
     k_toggle, 2, animations_cb},
    {"Motion level", "Essential avoids page effects", "Medium", "None", F_MOTION, k_motion, 3,
     motion_cb},
    {"Telemetry refresh", "Higher rate increases redraw work", "Medium", "Low", F_POLL, k_poll, 3,
     poll_cb},
    {"Changed-only rendering", "Reduces redundant UI updates", "None", "Low", F_CHANGED_ONLY,
     k_toggle, 2, changed_cb},
    {"Console history limit", "Bounded message buffer", "Low", "Medium", F_CONSOLE, k_console, 3,
     console_cb},
    {"Debug metrics", "Optional diagnostic redraws", "Medium", "Low", F_DEBUG, k_toggle, 2,
     debug_cb},
    {"Touch target outlines", "Visual debugging only", "Low", "None", F_TOUCH, k_toggle, 2,
     touch_cb},
};

static void add_chip(lv_obj_t *row, const char *prefix, const char *level) {
    char text[32];
    snprintf(text, sizeof(text), "%s %s", prefix, level);
    lv_obj_t *chip = ps_ui_chip(row, text, impact_bg(level), impact_fg(level));
    ps_ui_text_font(chip, &lv_font_montserrat_10);
}

static void build_card(lv_obj_t *parent, const dev_card *card_def, const ps_ui_model *m) {
    ps_card_parts card = ps_dev_card_new(parent);
    ps_dev_heading(card.body, card_def->title);
    ps_dev_note(card.body, card_def->desc);
    lv_obj_t *chips = ps_ui_row(card.body);
    lv_obj_set_width(chips, LV_PCT(100));
    lv_obj_set_flex_flow(chips, LV_FLEX_FLOW_ROW_WRAP);
    ps_ui_pad(chips, 0, m3e_space(1), m3e_space(1));
    add_chip(chips, PS_UI_TR(dev_cpu), card_def->cpu);
    add_chip(chips, PS_UI_TR(dev_ram), card_def->ram);
    lv_obj_t *seg = ps_ui_segment(card.body, card_def->labels, card_def->count,
                                  card_active(card_def->field, m), card_def->cb);
    lv_obj_set_width(seg, LV_PCT(100));
    ps_ui_segment_fill(seg);
}

static const char *field_policy_key(dev_field field) {
    switch (field) {
    case F_SHOW_GRAPH:
        return "home.show_graph";
    case F_HISTORY:
        return "home.graph_history_pts";
    case F_OVERVIEW:
        return "home.overview_mode";
    case F_THUMBNAILS:
        return "features.thumbnails";
    case F_ANIMATIONS:
        return "ui.animations";
    case F_MOTION:
        return "theme.motion_level";
    case F_POLL:
        return "features.poll_rate_hz";
    case F_CHANGED_ONLY:
        return "performance.changed_only";
    case F_CONSOLE:
        return "performance.console_limit";
    case F_DEBUG:
        return "performance.debug_overlay";
    case F_TOUCH:
        return "performance.touch_targets";
    default:
        return NULL;
    }
}

void ps_dev_build_cards(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    if (!parent || !ctx || !ctx->model)
        return;
    for (size_t i = 0; i < sizeof(k_cards) / sizeof(k_cards[0]); i++) {
        const char *key = field_policy_key(k_cards[i].field);
        if (key != NULL && !ps_policy_setting_key_allowed(key))
            continue;
        build_card(parent, &k_cards[i], ctx->model);
    }
}
#else
void ps_dev_build_cards(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    (void)parent;
    (void)ctx;
}
#endif

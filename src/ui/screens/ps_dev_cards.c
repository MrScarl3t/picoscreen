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
#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

#if !PS_OEM_LOCK_DEV
typedef enum { F_SHOW_GRAPH = 0, F_HISTORY, F_THUMBNAILS, F_ANIMATIONS, F_MOTION } dev_field;

typedef struct dev_card {
    ps_tr_key title;
    ps_tr_key desc;
    ps_tr_key cpu;
    ps_tr_key ram;
    dev_field field;
    const ps_tr_key *labels;
    uint8_t count;
    lv_event_cb_t cb;
} dev_card;

static const ps_tr_key k_toggle[] = {PS_TR_off, PS_TR_on};
static const ps_tr_key k_history[] = {PS_TR_count_30, PS_TR_count_60, PS_TR_count_120};
static const ps_tr_key k_motion[] = {PS_TR_off, PS_TR_essential, PS_TR_full};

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

static void history_cb(lv_event_t *e) {
    static const int32_t values[] = {30, 60, 120};
    map_value(e, PS_UI_SETTING_GRAPH_HISTORY_PTS, values, 3);
}

static void motion_cb(lv_event_t *e) {
    static const int32_t values[] = {0, 1, 2};
    map_value(e, PS_UI_SETTING_MOTION_LEVEL, values, 3);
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
    case F_THUMBNAILS:
        return m->thumbnails ? 1u : 0u;
    case F_ANIMATIONS:
        return m->animations ? 1u : 0u;
    case F_MOTION:
        return (m->motion_level >= 0 && m->motion_level <= 2) ? (uint32_t)m->motion_level : 0u;
    default:
        return 0u;
    }
}

static ps_ui_m3_role_t impact_bg(ps_tr_key level) {
    if (level == PS_TR_impact_high)
        return PS_UI_M3_ROLE_WARNING;
    if (level == PS_TR_impact_medium)
        return PS_UI_M3_ROLE_PRIMARY_CONTAINER;
    return PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH;
}

static ps_ui_m3_role_t impact_fg(ps_tr_key level) {
    ps_ui_m3_role_t bg = impact_bg(level);
    if (bg == PS_UI_M3_ROLE_WARNING)
        return PS_UI_M3_ROLE_ON_WARNING;
    if (bg == PS_UI_M3_ROLE_PRIMARY_CONTAINER)
        return PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER;
    return PS_UI_M3_ROLE_ON_SURFACE_VARIANT;
}

static const dev_card k_cards[] = {
    {PS_TR_dev_card_home_graph, PS_TR_dev_card_home_graph_desc, PS_TR_impact_medium,
     PS_TR_impact_low, F_SHOW_GRAPH, k_toggle, 2, show_graph_cb},
    {PS_TR_dev_card_history_len, PS_TR_dev_card_history_len_desc, PS_TR_impact_low,
     PS_TR_impact_medium, F_HISTORY, k_history, 3, history_cb},
    {PS_TR_dev_card_thumbnails, PS_TR_dev_card_thumbnails_desc, PS_TR_impact_medium,
     PS_TR_impact_medium, F_THUMBNAILS, k_toggle, 2, thumbnails_cb},
    {PS_TR_dev_card_animations, PS_TR_dev_card_animations_desc, PS_TR_impact_medium,
     PS_TR_impact_low, F_ANIMATIONS, k_toggle, 2, animations_cb},
    {PS_TR_dev_card_motion, PS_TR_dev_card_motion_desc, PS_TR_impact_medium, PS_TR_impact_none,
     F_MOTION, k_motion, 3, motion_cb},
};

static void add_chip(lv_obj_t *row, const char *prefix, ps_tr_key level, int32_t language) {
    char text[64];
    snprintf(text, sizeof(text), "%s %s", prefix, ps_tr(level, language));
    lv_obj_t *chip = ps_ui_chip(row, text, impact_bg(level), impact_fg(level));
    ps_ui_text_font(chip, ps_ui_m3_font_base(10));
}

static void build_card(lv_obj_t *parent, const dev_card *card_def, const ps_ui_model *m) {
    int32_t language = m->language;
    ps_card_parts card = ps_dev_card_new(parent);
    const char *desc = ps_tr(card_def->desc, language);
    ps_sys_describe(ps_dev_heading(card.body, ps_tr(card_def->title, language)), desc);
    ps_dev_note(card.body, desc);
    lv_obj_t *chips = ps_ui_row(card.body);
    lv_obj_set_width(chips, LV_PCT(100));
    lv_obj_set_flex_flow(chips, LV_FLEX_FLOW_ROW_WRAP);
    ps_ui_pad(chips, 0, ps_ui_m3_space(1), ps_ui_m3_space(1));
    add_chip(chips, PS_UI_TR(dev_cpu), card_def->cpu, language);
    add_chip(chips, PS_UI_TR(dev_ram), card_def->ram, language);
    const char *labels[4] = {NULL, NULL, NULL, NULL};
    for (uint8_t i = 0; i < card_def->count && i < 4; i++)
        labels[i] = ps_tr(card_def->labels[i], language);
    lv_obj_t *seg = ps_ui_segment(card.body, labels, card_def->count,
                                  card_active(card_def->field, m), card_def->cb);
    lv_obj_set_width(seg, LV_PCT(100));
    ps_ui_segment_fill(seg);
    for (uint32_t i = 0; seg && i < lv_obj_get_child_count(seg); i++)
        lv_obj_set_ext_click_area(lv_obj_get_child(seg, (int32_t)i), ps_ui_m3_scale_px(9));
}

static const char *field_policy_key(dev_field field) {
    switch (field) {
    case F_SHOW_GRAPH:
        return "home.show_graph";
    case F_HISTORY:
        return "home.graph_history_pts";
    case F_THUMBNAILS:
        return "features.thumbnails";
    case F_ANIMATIONS:
        return "ui.animations";
    case F_MOTION:
        return "theme.motion_level";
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

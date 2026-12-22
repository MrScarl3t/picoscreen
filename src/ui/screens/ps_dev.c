/*
 * Purpose: Developer Mode unlock, profile/resource cards, cfg preview, and Dev screen root.
 * Ownership: Builds LVGL children under the shell content parent; owns static tap state only.
 * Threading: Single UI thread; clicks schedule rebuilds/refreshes via lv_async_call.
 * Lifetime: Widgets are LVGL-owned; tap state resets on unlock or disable.
 * Related: ui/screens/ps_dev.h, ps_dev_int.h, ps_dev_cards.c, ps_ui_intent.h
 */
#include "ui/screens/ps_dev.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "config/ps_policy.h"
#include "core/ps_diag.h"
#include "m3e/m3e_button.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_dev_int.h"
#if PS_TIER_ID >= 3
#include "ui/screens/ps_system_updates_pico.h"
#endif

#define DEV_TAP_WINDOW_MS 2000u
#define DEV_TAPS_TO_UNLOCK 5
#define DEV_TOAST_MS 2200u

#if !PS_OEM_LOCK_DEV
static int s_taps;
static uint32_t s_last_tap_ms;

static void refresh_async(void *unused) {
    (void)unused;
    ps_ui_refresh_screen();
}

static void unlock_async(void *unused) {
    (void)unused;
    ps_ui_rebuild();
}

static void disable_confirmed(void *unused);

void ps_dev_version_tap(void) {
    const ps_ui_model *model = ps_ui_model_get();
    if (!ps_policy_allow_dev_mode()) {
        s_taps = 0;
        return;
    }
    if (model && model->dev_mode) {
        s_taps = 0;
        ps_ui_toast_show("Developer Mode is already enabled", DEV_TOAST_MS, false);
        return;
    }
    uint32_t now = lv_tick_get();
    if (s_taps > 0 && (uint32_t)(now - s_last_tap_ms) > DEV_TAP_WINDOW_MS)
        s_taps = 0;
    s_last_tap_ms = now;
    s_taps++;
    if (s_taps >= DEV_TAPS_TO_UNLOCK) {
        s_taps = 0;
        ps_ui_notify_setting(PS_UI_SETTING_DEV_MODE, 1);
        ps_ui_toast_show("Developer Mode Unlocked! Look at the new Dev tab in navigation.",
                         DEV_TOAST_MS, false);
        lv_async_call(unlock_async, NULL);
        return;
    }
    int remaining = DEV_TAPS_TO_UNLOCK - s_taps;
    char text[80];
    snprintf(text, sizeof(text), "Tap %d more time%s to unlock Developer Mode", remaining,
             remaining == 1 ? "" : "s");
    ps_ui_toast_show(text, DEV_TOAST_MS, false);
}

static void disable_async(void *unused) {
    (void)unused;
    const ps_ui_model *model = ps_ui_model_get();
    if (!model || model->dev_mode)
        return;
    ps_ui_show_screen(PS_SCREEN_ID_system);
    ps_ui_rebuild();
}

static void disable_pressed(lv_event_t *e) {
    (void)e;
    m3e_confirm_dialog(ps_ui_layer(), PS_UI_TR(dev_disable_confirm),
                       PS_UI_TR(dev_disable_confirm_note), PS_UI_TR(disable), PS_UI_TR(cancel),
                       disable_confirmed, NULL);
}

static void disable_confirmed(void *unused) {
    (void)unused;
    s_taps = 0;
    ps_ui_notify_setting(PS_UI_SETTING_DEV_MODE, 0);
    ps_ui_toast_show("Developer Mode Disabled", DEV_TOAST_MS, false);
    lv_async_call(disable_async, NULL);
}

static void profile_selected(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index > 2)
        return;
    static const char *const toasts[] = {
        "Eco performance profile applied",
        "Balanced performance profile applied",
        "Full performance profile applied",
    };
    ps_ui_notify_setting(PS_UI_SETTING_PROFILE, index);
    ps_ui_toast_show(toasts[index], DEV_TOAST_MS, false);
    lv_async_call(refresh_async, NULL);
}

static void build_header(lv_obj_t *root) {
    lv_obj_t *head = ps_ui_row(root);
    lv_obj_set_width(head, LV_PCT(100));
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(head, 0, 0, m3e_space(1));

    lv_obj_t *left = ps_ui_col(head);
    lv_obj_set_width(left, 0);
    lv_obj_set_flex_grow(left, 1);
    lv_obj_t *title = ps_ui_label(left, "Developer Mode & Resource Optimizer", M3E_TEXT_CAPTION,
                                  M3E_ROLE_WARNING);
    ps_ui_text_font(title, &lv_font_montserrat_14);
    lv_obj_set_width(title, LV_PCT(100));
    lv_label_set_long_mode(title, LV_LABEL_LONG_WRAP);
    lv_obj_t *sub = ps_ui_label(left, PS_UI_TR(dev_illustrative_cost), M3E_TEXT_MICRO,
                                M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(sub, &lv_font_montserrat_10);
    lv_obj_set_width(sub, LV_PCT(100));
    lv_label_set_long_mode(sub, LV_LABEL_LONG_WRAP);

    lv_obj_t *disable = m3e_button_create(head, PS_UI_TR(dev_disable), M3E_BUTTON_OUTLINED);
    ps_ui_dense(disable);
    lv_obj_set_height(disable, 40);
    lv_obj_set_ext_click_area(disable, 4);
    lv_obj_add_event_cb(disable, disable_pressed, LV_EVENT_CLICKED, NULL);
}

static void build_profile(lv_obj_t *root, const ps_ui_model *m) {
    ps_card_parts card = ps_dev_card_new(root);
    ps_sys_describe(ps_dev_heading(card.body, PS_UI_TR(dev_profile)), PS_UI_TR(help_dev_profile));
    ps_dev_note(card.body,
                "Eco reduces redraws and disables expensive features. Balanced keeps normal "
                "controls. Full enables richer graphics. Estimates are illustrative.");
    if (!ps_policy_setting_key_allowed("ui.profile")) {
        ps_dev_note(card.body, "Profile selection is locked by OEM policy.");
        return;
    }
    int32_t profile = m ? m->profile : 0;
    uint32_t active = (profile >= 0 && profile <= 2) ? (uint32_t)profile : 0u;
    static const char *const labels[] = {"Eco", "Balanced", "Full"};
    lv_obj_t *seg = ps_ui_segment_compact(card.body, labels, 3, active, profile_selected);
    ps_ui_segment_fill(seg);
    for (uint32_t i = 0; i < lv_obj_get_child_count(seg); i++)
        lv_obj_set_height(lv_obj_get_child(seg, (int32_t)i), m3e_scale_px(28));
}

static void add_metric(lv_obj_t *body, const char *name, const char *value) {
    lv_obj_t *row = ps_ui_row(body);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_t *left = ps_ui_label(row, name, M3E_TEXT_MICRO, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(left, &lv_font_montserrat_10);
    lv_obj_t *right = ps_ui_label(row, value, M3E_TEXT_MICRO, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(right, &lv_font_montserrat_10);
}

static void memory_metric(char *text, size_t cap, uint64_t kib) {
    if (!kib)
        snprintf(text, cap, "--");
    else if (kib >= 1024)
        snprintf(text, cap, "%.1f MB", (double)kib / 1024.0);
    else
        snprintf(text, cap, "%llu KB", (unsigned long long)kib);
}

static void build_budget(lv_obj_t *root, const ps_ui_model *m) {
    ps_card_parts card = ps_dev_card_new(root);
    ps_dev_heading(card.body, PS_UI_TR(dev_live_resources));
    char rss[32];
    char pss[32];
    char cpu[32];
    bool proc_ok = m && m->diag.proc_ok;
    memory_metric(rss, sizeof(rss), proc_ok ? m->diag.rss_kib : 0);
    memory_metric(pss, sizeof(pss), proc_ok ? m->diag.pss_kib : 0);
    if (!proc_ok)
        snprintf(cpu, sizeof(cpu), "--");
    else
        snprintf(cpu, sizeof(cpu), "%u.%u%%", (unsigned)(m->diag.cpu_pct_x10 / 10u),
                 (unsigned)(m->diag.cpu_pct_x10 % 10u));
    add_metric(card.body, PS_UI_TR(dev_rss), rss);
    add_metric(card.body, PS_UI_TR(dev_pss), pss);
    add_metric(card.body, PS_UI_TR(dev_cpu), cpu);
}

static void export_cfg_pressed(lv_event_t *e) {
    (void)e;
    (void)ps_ui_request_action(PS_UI_ACTION_EXPORT_SETTINGS, 0);
}

static void build_cfg_preview(lv_obj_t *root) {
    ps_card_parts card;
    if (!ps_policy_allow_config_ui())
        return;
    card = ps_dev_card_new(root);
    lv_obj_t *head = ps_ui_row(card.body);
    lv_obj_set_width(head, LV_PCT(100));
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(head, 0, 0, m3e_space(1));
    lv_obj_t *title =
        ps_ui_label(head, "Live picoscreen.cfg Preview", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);
    ps_ui_text_font(title, &lv_font_montserrat_12);
    lv_obj_set_flex_grow(title, 1);
    lv_obj_t *export_btn = m3e_button_create(head, "Export CFG", M3E_BUTTON_TONAL);
    ps_ui_dense(export_btn);
    lv_obj_set_height(export_btn, 40);
    lv_obj_set_ext_click_area(export_btn, 4);
    lv_obj_add_event_cb(export_btn, export_cfg_pressed, LV_EVENT_CLICKED, NULL);

    const size_t capacity = 2048;
    char *buf = malloc(capacity);
    size_t n = 0;
    if (buf) {
        buf[0] = '\0';
        n = ps_ui_cfg_preview(buf, capacity);
        buf[n < capacity ? n : capacity - 1] = '\0';
    }

    lv_obj_t *box = lv_obj_create(card.body);
    lv_obj_set_width(box, LV_PCT(100));
    lv_obj_set_height(box, 120);
    lv_obj_set_scrollable(box, true);
    lv_obj_set_scroll_dir(box, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(box, LV_SCROLLBAR_MODE_OFF);
    m3e_style_apply_bg(box, M3E_ROLE_SURFACE_LOW);
    m3e_style_apply_outline(box, M3E_ROLE_OUTLINE_VARIANT);
    m3e_style_apply_shape(box, M3E_SHAPE_MD);
    ps_ui_pad(box, m3e_space(1), 0, 0);
    lv_obj_t *text = ps_ui_label(box, n ? buf : "Configuration preview unavailable", M3E_TEXT_MICRO,
                                 M3E_ROLE_ON_SURFACE);
    free(buf);
    ps_ui_text_font(text, &lv_font_montserrat_10);
    lv_obj_set_width(text, LV_PCT(100));
    lv_label_set_long_mode(text, LV_LABEL_LONG_WRAP);
}

lv_obj_t *ps_screen_dev(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *root;
    if (!ps_policy_allow_dev_mode()) {
        root = ps_ui_col(parent);
        lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
        ps_ui_caption(root, "Developer Mode is disabled by OEM policy.",
                      M3E_ROLE_ON_SURFACE_VARIANT);
        return root;
    }
    root = ps_ui_col(parent);
    lv_obj_set_size(root, LV_PCT(100), 0);
    ps_ui_min_height(root, 0);
    lv_obj_set_scrollable(root, true);
    lv_obj_set_scroll_dir(root, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(root, LV_SCROLLBAR_MODE_OFF);
    ps_ui_pad(root, m3e_space(2), m3e_space(1), 0);
    build_header(root);
#if PS_TIER_ID >= 3
    if (ps_policy_allow_updates_ui()) {
        ps_card_parts card = ps_dev_card_new(root);
        ps_dev_heading(card.body, PS_UI_TR(dev_update_channel));
        ps_updates_build_channel_control(card.body);
    }
#endif
    const ps_ui_model *model = ctx ? ctx->model : ps_ui_model_get();
    build_profile(root, model);
    build_budget(root, model);
    ps_dev_build_advanced(root);
    ps_dev_build_cards(root, ctx);
    build_cfg_preview(root);
    return root;
}
#else
void ps_dev_version_tap(void) {}
lv_obj_t *ps_screen_dev(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    (void)parent;
    (void)ctx;
    return NULL;
}
#endif

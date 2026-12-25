/*
 * Purpose: Dimmed always-on (AOD) overlay with clock, status, job ETA and temperatures.
 * Ownership: Static widget/timer pointers owned by this module; LVGL-owned trees.
 * Threading: Single UI thread only; 1 s clock/shift timer runs only while shown.
 * Allocation/lifetime: LVGL objects/timers; delete callback clears static state.
 * Related: ui/ps_overlays.c, ui/ps_ui.c, ui/ps_overlay_fault.c
 */
#include "ui/ps_overlay_fault_internal.h"
#include "ui/ps_overlays.h"

#include <stdio.h>
#include <time.h>

#include "core/ps_i18n.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_m3.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

#define AOD_TIMER_MS 1000u
#define AOD_SHIFT_MS 60000u
#define AOD_SHIFT_STEPS 8u

static const int8_t k_shift[AOD_SHIFT_STEPS][2] = {
    {0, 0}, {4, 0}, {4, 4}, {0, 4}, {-4, 0}, {-4, -4}, {0, -4}, {4, -4},
};

static lv_obj_t *s_layer;
static lv_obj_t *s_root;
static lv_obj_t *s_content;
static lv_obj_t *s_clock;
static lv_obj_t *s_status;
static lv_obj_t *s_eta_box;
static lv_obj_t *s_eta_value;
static lv_obj_t *s_progress_box;
static lv_obj_t *s_progress_bar;
static lv_obj_t *s_progress_label;
static lv_obj_t *s_job;
static lv_obj_t *s_temps;
static lv_timer_t *s_timer;
static bool s_active;
static bool s_pixel_shift;
static uint32_t s_shift_tick;
static uint8_t s_shift_index;

static lv_obj_t *make_label(lv_obj_t *parent, ps_ui_m3_text_role_t role, const lv_font_t *font,
                            lv_opa_t opa) {
    lv_obj_t *label = ps_ui_m3_label_create(parent, "", role, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_m3_color(label, LV_STYLE_TEXT_COLOR, lv_color_white(), 0);
    if (font)
        ps_ui_text_font(label, font);
    ps_ui_m3_num(label, LV_STYLE_TEXT_OPA, opa, 0);
    return label;
}

static void update_clock(void) {
    time_t now;
    struct tm tm_now;
    char text[16];
    if (!s_clock)
        return;
    now = time(NULL);
    if (!localtime_r(&now, &tm_now))
        return;
    snprintf(text, sizeof(text), "%02d:%02d", tm_now.tm_hour, tm_now.tm_min);
    ps_ui_label_set_if_changed(s_clock, text);
}

static void apply_shift(void) {
    int32_t x = 0;
    int32_t y = 0;
    if (!s_content)
        return;
    if (s_pixel_shift) {
        x = ps_ui_m3_scale_px(k_shift[s_shift_index][0]);
        y = ps_ui_m3_scale_px(k_shift[s_shift_index][1]);
    }
    ps_ui_m3_num(s_content, LV_STYLE_TRANSLATE_X, x, 0);
    ps_ui_m3_num(s_content, LV_STYLE_TRANSLATE_Y, y, 0);
}

static void format_eta(uint32_t seconds, char *out, size_t cap) {
    uint32_t hours = seconds / 3600u;
    uint32_t minutes = (seconds % 3600u) / 60u;
    if (hours > 0)
        snprintf(out, cap, "%uh %02um", (unsigned)hours, (unsigned)minutes);
    else
        snprintf(out, cap, "%um", (unsigned)minutes);
}

static void update_content(const ps_ui_model *m) {
    bool offline;
    bool show_print;
    const char *status = "Idle";
    char text[96];
    if (!s_root || !m)
        return;
    offline = m->link_state == PS_LINK_DISCONNECTED || m->link_state == PS_LINK_CONNECTING ||
              m->klippy_shutdown;
    if (offline)
        status = "Offline";
    else if (m->snap.state == PS_PRINT_PRINTING)
        status = PS_TR(printing, m->language);
    else if (m->snap.state == PS_PRINT_PAUSED)
        status = PS_TR(paused, m->language);
    else if (m->snap.state == PS_PRINT_ERROR)
        status = "Error";
    ps_ui_label_set_if_changed(s_status, status);

    show_print = !offline &&
                 (m->snap.state == PS_PRINT_PRINTING || m->snap.state == PS_PRINT_PAUSED) &&
                 !ps_overlay_fault_is_active();
    lv_obj_set_hidden(s_eta_box, !show_print);
    lv_obj_set_hidden(s_progress_box, !show_print);
    if (show_print) {
        uint32_t eta = m->eta_s;
        uint32_t pct;
        float progress = m->snap.progress;
        if (eta == 0 && m->snap.estimated_total_s > m->snap.print_duration_s)
            eta = m->snap.estimated_total_s - m->snap.print_duration_s;
        format_eta(eta, text, sizeof(text));
        ps_ui_label_set_if_changed(s_eta_value, text);
        if (progress < 0.0f)
            progress = 0.0f;
        if (progress > 1.0f)
            progress = 1.0f;
        pct = (uint32_t)(progress * 100.0f + 0.5f);
        if (ps_ui_m3_bar_value(s_progress_bar) != (int32_t)pct)
            ps_ui_m3_bar_set_value(s_progress_bar, (int32_t)pct);
        snprintf(text, sizeof(text), "%u%% complete", (unsigned)pct);
        ps_ui_label_set_if_changed(s_progress_label, text);
    }
    if (show_print && m->snap.filename[0])
        ps_ui_label_set_if_changed(s_job, m->snap.filename);
    else
        ps_ui_label_set_if_changed(s_job, "PicoScreen");
    snprintf(text, sizeof(text), "Tool %.0f°C • Bed %.0f°C", (double)m->snap.hotend.current_c,
             (double)m->snap.bed.current_c);
    ps_ui_label_set_if_changed(s_temps, text);
}

static void aod_deleted(lv_event_t *e) {
    if (lv_event_get_target(e) != s_root)
        return;
    ps_overlay_stop_timer(&s_timer);
    s_root = NULL;
    s_content = NULL;
    s_clock = NULL;
    s_status = NULL;
    s_eta_box = NULL;
    s_eta_value = NULL;
    s_progress_box = NULL;
    s_progress_bar = NULL;
    s_progress_label = NULL;
    s_job = NULL;
    s_temps = NULL;
    s_active = false;
    ps_overlays_sync_motion();
}

static void aod_tick(lv_timer_t *timer) {
    (void)timer;
    if (!s_root || !s_active) {
        ps_overlay_stop_timer(&s_timer);
        return;
    }
    update_clock();
    if (s_pixel_shift && lv_tick_elaps(s_shift_tick) >= AOD_SHIFT_MS) {
        s_shift_tick = lv_tick_get();
        s_shift_index = (uint8_t)((s_shift_index + 1u) % AOD_SHIFT_STEPS);
        apply_shift();
    }
}

static lv_obj_t *make_box(lv_obj_t *parent) {
    lv_obj_t *box = ps_ui_col(parent);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(box, 0, 0, 0);
    return box;
}

static void create_root(void) {
    const ps_ui_model *model;
    if (!s_layer || s_root)
        return;
    s_active = true;
    s_shift_index = 0;
    s_shift_tick = lv_tick_get();
    s_root = ps_overlay_create_root(s_layer);
    ps_ui_m3_color(s_root, LV_STYLE_BG_COLOR, lv_color_black(), 0);
    ps_ui_m3_num(s_root, LV_STYLE_BG_OPA, LV_OPA_COVER, 0);
    ps_ui_m3_num(s_root, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_ui_m3_num(s_root, LV_STYLE_RADIUS, 0, 0);
    ps_ui_m3_num(s_root, LV_STYLE_PAD_LEFT, 0, 0);
    ps_ui_m3_num(s_root, LV_STYLE_PAD_RIGHT, 0, 0);
    ps_ui_m3_num(s_root, LV_STYLE_PAD_TOP, 0, 0);
    ps_ui_m3_num(s_root, LV_STYLE_PAD_BOTTOM, 0, 0);
    lv_obj_add_event_cb(s_root, aod_deleted, LV_EVENT_DELETE, NULL);

    s_content = lv_obj_create(s_root);
    lv_obj_set_size(s_content, LV_PCT(80), LV_SIZE_CONTENT);
    lv_obj_center(s_content);
    lv_obj_set_scrollable(s_content, false);
    lv_obj_set_clickable(s_content, false);
    ps_ui_transparent(s_content);
    lv_obj_set_flex_flow(s_content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_content, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_m3_num(s_content, LV_STYLE_PAD_ROW, ps_ui_m3_space(1), 0);

    s_clock = make_label(s_content, PS_UI_M3_TEXT_TITLE, ps_ui_m3_font_base(28), 220);
    s_status = make_label(s_content, PS_UI_M3_TEXT_BODY, ps_ui_m3_font_base(14), 200);

    s_eta_box = make_box(s_content);
    (void)make_label(s_eta_box, PS_UI_M3_TEXT_CAPTION, ps_ui_m3_font_base(12), 180);
    ps_ui_label_set_if_changed(lv_obj_get_child(s_eta_box, 0), "Estimated time left");
    s_eta_value = make_label(s_eta_box, PS_UI_M3_TEXT_TITLE, ps_ui_m3_font_base(24), 220);

    s_progress_box = make_box(s_content);
    lv_obj_set_width(s_progress_box, LV_PCT(100));
    s_progress_bar = ps_ui_m3_bar_create(s_progress_box);
    lv_obj_set_width(s_progress_bar, LV_PCT(100));
    ps_ui_m3_num(s_progress_bar, LV_STYLE_OPA, 210, 0);
    s_progress_label =
        make_label(s_progress_box, PS_UI_M3_TEXT_CAPTION, ps_ui_m3_font_base(12), 180);

    s_job = make_label(s_content, PS_UI_M3_TEXT_BODY, ps_ui_m3_font_base(14), 190);
    lv_obj_set_width(s_job, LV_PCT(100));
    lv_label_set_long_mode(s_job, LV_LABEL_LONG_DOT);
    ps_ui_m3_num(s_job, LV_STYLE_TEXT_ALIGN, LV_TEXT_ALIGN_CENTER, 0);
    s_temps = make_label(s_content, PS_UI_M3_TEXT_CAPTION, ps_ui_m3_font_base(12), 170);

    update_clock();
    model = ps_ui_model_get();
    if (model) {
        s_pixel_shift = model->ambient_pixel_shift;
        update_content(model);
    }
    apply_shift();
    if (!s_timer)
        s_timer = ps_ui_timer_create(aod_tick, AOD_TIMER_MS, NULL);
    lv_obj_move_background(s_root);
    if (ps_overlay_fault_is_active())
        ps_overlay_fault_front();
}

void ps_overlay_aod_attach(lv_obj_t *layer) {
    if (!layer)
        return;
    s_layer = layer;
    if (s_active && !s_root)
        create_root();
}

void ps_overlay_aod_update(const ps_ui_model *model) {
    if (!model)
        return;
    s_pixel_shift = model->ambient_pixel_shift;
    if (!s_pixel_shift)
        s_shift_index = 0;
    if (s_root)
        update_content(model);
    apply_shift();
}

void ps_overlay_aod_set(bool show) {
    if (!show) {
        if (!s_active && !s_root)
            return;
        s_active = false;
        ps_overlays_sync_motion();
        ps_overlay_stop_timer(&s_timer);
        if (s_root) {
            lv_obj_t *root = s_root;
            lv_obj_delete(root);
        }
        return;
    }
    if (s_active && s_root)
        return;
    s_active = true;
    if (s_layer && !s_root)
        create_root();
}

bool ps_overlay_aod_active(void) {
    return s_active;
}

/*
 * Purpose: Dimmed always-on (AOD) overlay with clock, status, job ETA and temperatures.
 * Ownership: Static widget/timer pointers owned by this module; LVGL-owned trees.
 * Threading: Single UI thread only; 1 s clock/shift timer runs only while shown.
 * Allocation/lifetime: LVGL objects/timers; delete callback clears static state.
 * Related: ui/ps_overlays.c, ui/ps_ui.c, ui/ps_overlay_fault.c
 */
#include "ui/ps_overlays.h"

#include <stdio.h>
#include <time.h>

#include "m3e/m3e_progress.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"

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

void ps_overlay_fault_front(void);

static void stop_timer(void) {
    if (s_timer) {
        ps_ui_timer_delete(s_timer);
        s_timer = NULL;
    }
}

static lv_obj_t *make_label(lv_obj_t *parent, m3e_text_role_t role, const lv_font_t *font,
                            lv_opa_t opa) {
    lv_obj_t *label = m3e_label_create(parent, "", role, M3E_ROLE_ON_SURFACE);
    lv_obj_set_style_text_color(label, lv_color_white(), 0);
    if (font)
        ps_ui_text_font(label, font);
    lv_obj_set_style_text_opa(label, opa, 0);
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
    if (!s_content)
        return;
    lv_obj_set_style_translate_x(s_content, m3e_scale_px(k_shift[s_shift_index][0]), 0);
    lv_obj_set_style_translate_y(s_content, m3e_scale_px(k_shift[s_shift_index][1]), 0);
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
        status = "Printing";
    else if (m->snap.state == PS_PRINT_PAUSED)
        status = "Paused";
    else if (m->snap.state == PS_PRINT_ERROR)
        status = "Error";
    ps_ui_label_set_if_changed(s_status, status);

    show_print = !offline &&
                 (m->snap.state == PS_PRINT_PRINTING || m->snap.state == PS_PRINT_PAUSED) &&
                 !ps_overlays_fault_active();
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
        if (m3e_bar_value(s_progress_bar) != (int32_t)pct)
            m3e_bar_set_value(s_progress_bar, (int32_t)pct);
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
    stop_timer();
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
}

static void aod_tick(lv_timer_t *timer) {
    (void)timer;
    if (!s_root || !s_active) {
        stop_timer();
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
    s_root = lv_obj_create(s_layer);
    lv_obj_set_size(s_root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(s_root, false);
    lv_obj_set_clickable(s_root, true);
    lv_obj_set_style_bg_color(s_root, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_root, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_root, 0, 0);
    lv_obj_set_style_radius(s_root, 0, 0);
    lv_obj_set_style_pad_all(s_root, 0, 0);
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
    lv_obj_set_style_pad_row(s_content, m3e_space(1), 0);

    s_clock = make_label(s_content, M3E_TEXT_TITLE, &lv_font_montserrat_28, 220);
    s_status = make_label(s_content, M3E_TEXT_BODY, &lv_font_montserrat_14, 200);

    s_eta_box = make_box(s_content);
    (void)make_label(s_eta_box, M3E_TEXT_CAPTION, &lv_font_montserrat_12, 180);
    ps_ui_label_set_if_changed(lv_obj_get_child(s_eta_box, 0), "Estimated time left");
    s_eta_value = make_label(s_eta_box, M3E_TEXT_TITLE, &lv_font_montserrat_24, 220);

    s_progress_box = make_box(s_content);
    lv_obj_set_width(s_progress_box, LV_PCT(100));
    s_progress_bar = m3e_bar_create(s_progress_box);
    lv_obj_set_width(s_progress_bar, LV_PCT(100));
    lv_obj_set_style_opa(s_progress_bar, 210, 0);
    s_progress_label = make_label(s_progress_box, M3E_TEXT_CAPTION, &lv_font_montserrat_12, 180);

    s_job = make_label(s_content, M3E_TEXT_BODY, &lv_font_montserrat_14, 190);
    lv_obj_set_width(s_job, LV_PCT(100));
    lv_label_set_long_mode(s_job, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(s_job, LV_TEXT_ALIGN_CENTER, 0);
    s_temps = make_label(s_content, M3E_TEXT_CAPTION, &lv_font_montserrat_12, 170);

    update_clock();
    model = ps_ui_model_get();
    if (model) {
        s_pixel_shift = model->ambient_pixel_shift;
        update_content(model);
    }
    if (!s_timer)
        s_timer = ps_ui_timer_create(aod_tick, AOD_TIMER_MS, NULL);
    lv_obj_move_background(s_root);
    if (ps_overlays_fault_active())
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
    if (s_root)
        update_content(model);
}

void ps_overlay_aod_set(bool show) {
    if (!show) {
        if (!s_active && !s_root)
            return;
        s_active = false;
        stop_timer();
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

/*
 * Purpose: Implements the first-boot wizard overlay shell, scanner timer, and navigation.
 * Ownership: Owns overlay root, scanner timer, and static step/stage state.
 * Threading: Single UI thread; click handlers defer rebuilds through lv_async_call.
 * Lifetime: Widgets live under lv_layer_top(); root delete resets state and deletes timer.
 * Related: ps_wizard.h, ps_wizard_steps.c, ps_wizard_int.h
 */
#include "ui/screens/ps_wizard.h"

#include <stdio.h>
#include <string.h>

#include "config/ps_policy.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_m3.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_guide_tour.h"
#include "ui/screens/ps_wizard_int.h"
#include "ui/widgets/ps_ui_widgets.h"

#define WIZARD_TIMER_MS 950
static lv_obj_t *s_root;
static lv_obj_t *s_scan_dot_amber;
static lv_obj_t *s_scan_dot_green;
static lv_obj_t *s_scan_status;
static lv_obj_t *s_scan_pct;
static lv_timer_t *s_timer;
static int32_t s_step = 1;
static uint8_t s_stage;
static void pulse_exec(void *var, int32_t value) {
    if (ps_ui_m3_motion_suspended())
        return;
    lv_obj_t *dot = var;
    lv_obj_set_size(dot, value, value);
    lv_obj_center(dot);
}
static void pulse_deleted(lv_event_t *e) {
    lv_anim_delete(lv_event_get_target(e), pulse_exec);
}

static void pulse_start(lv_obj_t *dot) {
    if (!dot || ps_ui_m3_motion_suspended())
        return;
    lv_obj_add_event_cb(dot, pulse_deleted, LV_EVENT_DELETE, NULL);
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, dot);
    lv_anim_set_exec_cb(&anim, pulse_exec);
    lv_anim_set_values(&anim, 10, 4);
    lv_anim_set_duration(&anim, 650);
    lv_anim_set_reverse_duration(&anim, 650);
    lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_in_out);
    lv_anim_start(&anim);
}
static void scanner_dots(bool done) {
    if (!s_scan_dot_amber || !s_scan_dot_green)
        return;
    lv_obj_set_hidden(done ? s_scan_dot_amber : s_scan_dot_green, true);
    lv_obj_set_hidden(done ? s_scan_dot_green : s_scan_dot_amber, false);
    if (done)
        lv_anim_delete(s_scan_dot_amber, pulse_exec);
}
static void scanner_update(void) {
    if (!s_scan_status || !s_scan_pct)
        return;
    const char *const fixed[] = {PS_UI_TR(scan_api), NULL, NULL, PS_UI_TR(scan_hardware),
                                 PS_UI_TR(offline)};
    static const char *const pcts[] = {"20%", "45%", "70%", "90%", ""};
    const ps_ui_model *m = ps_ui_model_get();
    if (m && m->link_state == PS_LINK_LIVE) {
        lv_obj_set_hidden(lv_obj_get_parent(lv_obj_get_parent(s_scan_status)), true);
        lv_label_set_text(s_scan_status, PS_UI_TR(moonraker_ready));
        lv_label_set_text(s_scan_pct, "");
        scanner_dots(true);
        return;
    }
    lv_obj_set_hidden(lv_obj_get_parent(lv_obj_get_parent(s_scan_status)), false);
    char text[160];
    if (s_stage == 1) {
        bool kalico = m && m->firmware == PS_FIRMWARE_KALICO;
        const char *tool = (kalico || (m && (m->caps.flags & PS_CAP_MPC))) ? PS_UI_TR(mpc) : "PID";
        snprintf(text, sizeof(text), PS_UI_TR(scan_heaters),
                 ps_firmware_name(m ? m->firmware : PS_FIRMWARE_UNKNOWN),
                 (m && m->kinematics[0]) ? m->kinematics : PS_UI_TR(unknown), tool, "PID");
    } else if (s_stage == 2)
        snprintf(text, sizeof(text), PS_UI_TR(scan_toolheads),
                 (unsigned)((m && m->toolheads) ? m->toolheads : 1));
    else
        snprintf(text, sizeof(text), "%s", fixed[s_stage]);
    lv_label_set_text(s_scan_status, text);
    lv_label_set_text(s_scan_pct, pcts[s_stage]);
    scanner_dots(false);
    if (s_stage == 4)
        lv_anim_delete(s_scan_dot_amber, pulse_exec);
}
static void scanner_tick(lv_timer_t *timer) {
    (void)timer;
    const ps_ui_model *m = ps_ui_model_get();
    const char *status =
        m && m->link_state == PS_LINK_LIVE ? PS_UI_TR(moonraker_ready) : PS_UI_TR(offline);
    if (s_stage < 4 || strcmp(lv_label_get_text(s_scan_status), status) != 0) {
        if (s_stage < 4)
            s_stage++;
        scanner_update();
    }
}
static void build_scanner(lv_obj_t *bottom) {
    lv_obj_t *strip = ps_ui_surface_box(bottom, ps_ui_m3_space(8), PS_UI_M3_ROLE_SURFACE_LOW, true);
    lv_obj_set_width(strip, LV_PCT(100));
    lv_obj_set_flex_align(strip, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(strip, 0, 0, ps_ui_m3_space(2));

    lv_obj_t *left = ps_ui_row(strip);
    lv_obj_set_flex_grow(left, 1);
    lv_obj_set_flex_align(left, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(left, 0, 0, ps_ui_m3_space(1));

    lv_obj_t *wrap = lv_obj_create(left);
    lv_obj_set_scrollable(wrap, false);
    lv_obj_set_size(wrap, 12, 12);
    ps_ui_transparent(wrap);
    s_scan_dot_amber = ps_ui_dot(wrap, PS_UI_M3_ROLE_WARNING, 8);
    lv_obj_center(s_scan_dot_amber);
    s_scan_dot_green = ps_ui_dot(wrap, PS_UI_M3_ROLE_SUCCESS, 8);
    lv_obj_center(s_scan_dot_green);
    lv_obj_set_hidden(s_scan_dot_green, true);
    if (s_stage < 4)
        pulse_start(s_scan_dot_amber);

    s_scan_status = ps_ui_label(left, "", PS_UI_M3_TEXT_CAPTION, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(s_scan_status, ps_ui_m3_font_base(10));
    lv_obj_set_flex_grow(s_scan_status, 1);
    lv_label_set_long_mode(s_scan_status, LV_LABEL_LONG_DOT);
    s_scan_pct = ps_ui_label(strip, "", PS_UI_M3_TEXT_CAPTION, PS_UI_M3_ROLE_PRIMARY);
    ps_ui_text_font(s_scan_pct, ps_ui_m3_font_base(12));
    scanner_update();
}

static void step_async(void *arg) {
    intptr_t delta = (intptr_t)arg;
    if (!s_root)
        return;
    if (delta > 0 && s_step >= 5) {
        ps_ui_notify_setting(PS_UI_SETTING_FIRST_RUN_COMPLETE, 1);
        bool guide = ps_wizard_guide_enabled();
        ps_wizard_close();
        ps_ui_rebuild();
        if (guide)
            ps_guide_tour_open(ps_ui_layer());
        ps_ui_toast_show(PS_UI_TR(setup_complete), 3000, false);
        return;
    }
    int32_t next = s_step + (int32_t)delta;
    s_step = next < 1 ? 1 : (next > 5 ? 5 : next);
    ps_wizard_rebuild(NULL);
}

static void next_pressed(lv_event_t *e) {
    (void)e;
    if (s_step == 3 && ps_ui_model_get()->link_state != PS_LINK_LIVE) {
        ps_ui_m3_confirm_dialog(ps_ui_layer(), PS_UI_TR(wizard_offline_title),
                                PS_UI_TR(wizard_offline_skip), PS_UI_TR(continue_anyway),
                                PS_UI_TR(cancel), step_async, (void *)(intptr_t)1);
        return;
    }
    lv_async_call(step_async, (void *)(intptr_t)1);
}
static void prev_pressed(lv_event_t *e) {
    (void)e;
    lv_async_call(step_async, (void *)(intptr_t)-1);
}
static void build_children(void) {
    lv_obj_clean(s_root);
    s_scan_dot_amber = s_scan_dot_green = s_scan_status = s_scan_pct = NULL;

    lv_obj_t *top = ps_ui_row(s_root);
    lv_obj_set_width(top, LV_PCT(100));
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_wizard_build_header(top, s_step);

    lv_obj_t *body = ps_ui_col(s_root);
    lv_obj_set_width(body, LV_PCT(100));
    lv_obj_set_height(body, 0);
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_scrollable(body, true);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    lv_obj_set_flex_align(body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(body, ps_ui_m3_space(1), ps_ui_m3_space(2), 0);
    ps_wizard_build_step(body, s_step, ps_wizard_active, ps_wizard_rebuild);

    lv_obj_t *bottom = ps_ui_col(s_root);
    lv_obj_set_width(bottom, LV_PCT(100));
    ps_ui_pad(bottom, 0, ps_ui_m3_space(2), 0);
    lv_obj_t *nav = ps_ui_row(bottom);
    lv_obj_set_width(nav, LV_PCT(100));
    lv_obj_set_flex_align(nav, s_step == 1 ? LV_FLEX_ALIGN_END : LV_FLEX_ALIGN_SPACE_BETWEEN,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(nav, 0, 0, ps_ui_m3_space(2));

    lv_obj_t *prev = ps_ui_m3_button_create(nav, PS_UI_TR(back), PS_UI_M3_BUTTON_OUTLINED);
    lv_obj_set_width(prev, LV_SIZE_CONTENT);
    lv_obj_set_height(prev, ps_ui_m3_scale_px(40));
    ps_ui_text_font(lv_obj_get_child(prev, 0), ps_ui_m3_font_base(12));
    if (s_step == 1)
        lv_obj_set_hidden(prev, true);
    else
        lv_obj_add_event_cb(prev, prev_pressed, LV_EVENT_CLICKED, NULL);

    if (s_step == 5) {
        lv_obj_t *guide = ps_wizard_build_guide_toggle(nav);
        if (guide)
            lv_obj_set_flex_grow(guide, 1);
    }

    char next_text[80];
    snprintf(next_text, sizeof(next_text), s_step == 5 ? LV_SYMBOL_OK " %s" : "%s " LV_SYMBOL_RIGHT,
             s_step == 5 ? PS_UI_TR(wizard_finish) : PS_UI_TR(wizard_next));
    lv_obj_t *next = ps_ui_m3_button_create(nav, next_text, PS_UI_M3_BUTTON_FILLED);
    lv_obj_set_width(next, LV_SIZE_CONTENT);
    lv_obj_set_height(next, ps_ui_m3_scale_px(40));
    ps_ui_text_font(lv_obj_get_child(next, 0), ps_ui_m3_font_base(12));
    lv_obj_add_event_cb(next, next_pressed, LV_EVENT_CLICKED, NULL);
    build_scanner(bottom);
}
static void reset_state(void) {
    s_root = NULL;
    s_scan_dot_amber = s_scan_dot_green = s_scan_status = s_scan_pct = NULL;
    s_timer = NULL;
    s_step = 1;
    s_stage = 0;
    ps_wizard_guide_reset();
}

static void wizard_deleted(lv_event_t *e) {
    if (lv_event_get_target(e) != s_root)
        return;
    if (s_timer)
        ps_ui_timer_delete(s_timer);
    reset_state();
}

void ps_wizard_rebuild(void *unused) {
    (void)unused;
    if (s_root)
        build_children();
}

bool ps_wizard_active(void) {
    return s_root != NULL;
}

bool ps_wizard_open(void) {
    if (!ps_policy_allow_wizard())
        return false;
    if (s_root)
        return true;
    s_root = lv_obj_create(ps_ui_layer());
    if (!s_root)
        return false;
    lv_obj_set_size(s_root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(s_root, false);
    lv_obj_set_clickable(s_root, true);
    ps_ui_m3_style_apply_bg(s_root, PS_UI_M3_ROLE_SURFACE);
    ps_ui_m3_style_apply_shape(s_root, PS_UI_M3_SHAPE_NONE);
    int32_t pad = ps_ui_m3_tokens_compact() ? ps_ui_m3_space(2) : ps_ui_m3_space(4);
    ps_ui_pad(s_root, pad, ps_ui_m3_space(2), ps_ui_m3_space(2));
    lv_obj_set_flex_flow(s_root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_root, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_add_event_cb(s_root, wizard_deleted, LV_EVENT_DELETE, NULL);
    build_children();
    s_timer = ps_ui_timer_create(scanner_tick, WIZARD_TIMER_MS, NULL);
    return true;
}

void ps_wizard_close(void) {
    if (s_root)
        lv_obj_delete(s_root);
    else
        reset_state();
}

int32_t ps_wizard_step(void) {
    return s_step;
}

void ps_wizard_show_step(int32_t step) {
    if (!ps_policy_allow_wizard())
        return;
    if (step < 1)
        step = 1;
    else if (step > 5)
        step = 5;
    s_step = step;
    ps_wizard_rebuild(NULL);
}

/*
 * Purpose: Full-screen 5-point touch calibration overlay and raw min/max fit.
 * Ownership: Static root/widget pointers and bounded samples on ps_ui_layer().
 * Threading: Single UI thread only; touch feed and callbacks are inline.
 * Lifetime: No heap; delete callback clears statics so lv_obj_clean(layer_top) is safe.
 * Related: ui/screens/ps_calibration.h, ui/ps_ui.h, ui/ps_ui_intent.h, libs/m3e
 */
#include "ui/screens/ps_calibration.h"

#include <stdio.h>

#include "config/ps_policy.h"
#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

#define CAL_POINTS 5
#define CAL_TARGET_SIZE 48
#define CAL_RAW_MIN 0
#define CAL_RAW_MAX 1000000
#define CAL_MIN_SPAN 10

typedef struct cal_sample {
    int32_t raw_x;
    int32_t raw_y;
    int32_t px;
    int32_t py;
} cal_sample_t;

static lv_obj_t *s_root;
static lv_obj_t *s_marker;
static lv_obj_t *s_progress;
static lv_obj_t *s_hint;
static cal_sample_t s_samples[CAL_POINTS];
static int32_t s_count;
static int32_t s_phys_w;
static int32_t s_phys_h;
static bool s_was_pressed;

static void layer_size(int32_t *w, int32_t *h) {
    lv_obj_t *layer = ps_ui_layer();
    *w = layer ? lv_obj_get_width(layer) : 0;
    *h = layer ? lv_obj_get_height(layer) : 0;
    if (*w <= 0)
        *w = lv_display_get_horizontal_resolution(NULL);
    if (*h <= 0)
        *h = lv_display_get_vertical_resolution(NULL);
}

static int32_t model_rotation(void) {
    const ps_ui_model *m = ps_ui_model_get();
    int32_t r = m ? m->rotation : 0;
    return (r == 90 || r == 180 || r == 270) ? r : 0;
}

static void logical_target(int32_t index, int32_t w, int32_t h, int32_t *lx, int32_t *ly) {
    static const int32_t pct_x[CAL_POINTS] = {15, 85, 85, 15, 50};
    static const int32_t pct_y[CAL_POINTS] = {15, 15, 85, 85, 50};
    int32_t i = (index >= 0 && index < CAL_POINTS) ? index : 0;
    *lx = (w - 1) * pct_x[i] / 100;
    *ly = (h - 1) * pct_y[i] / 100;
}

static void logical_to_physical(int32_t lx, int32_t ly, int32_t w, int32_t h, int32_t *px,
                                int32_t *py, int32_t *pw, int32_t *ph) {
    int32_t r = model_rotation();
    *pw = (r == 90 || r == 270) ? h : w;
    *ph = (r == 90 || r == 270) ? w : h;
    if (r == 90) {
        *px = h - 1 - ly;
        *py = lx;
    } else if (r == 180) {
        *px = w - 1 - lx;
        *py = h - 1 - ly;
    } else if (r == 270) {
        *px = ly;
        *py = w - 1 - lx;
    } else {
        *px = lx;
        *py = ly;
    }
}

static void reset_progress(void) {
    s_count = 0;
    s_phys_w = 0;
    s_phys_h = 0;
    s_was_pressed = false;
}

static void reset_session(void) {
    s_marker = NULL;
    s_progress = NULL;
    s_hint = NULL;
    reset_progress();
}

static void calibration_deleted(lv_event_t *e) {
    if (lv_event_get_target(e) != s_root)
        return;
    s_root = NULL;
    reset_session();
}

static void marker_update(int32_t index) {
    int32_t w, h, lx, ly;
    layer_size(&w, &h);
    logical_target(index, w, h, &lx, &ly);
    if (s_marker)
        lv_obj_align(s_marker, LV_ALIGN_TOP_LEFT, lx - CAL_TARGET_SIZE / 2,
                     ly - CAL_TARGET_SIZE / 2);
}

static void progress_update(void) {
    if (s_progress) {
        char text[40];
        snprintf(text, sizeof(text), "Touch calibration %d/%d", (int)s_count + 1, CAL_POINTS);
        lv_label_set_text(s_progress, text);
    }
    if (s_hint)
        lv_label_set_text(s_hint, PS_UI_TR(tap_the_target));
    marker_update(s_count);
}

static lv_obj_t *label_top(lv_obj_t *root, const char *text, m3e_text_role_t role, m3e_role_t color,
                           int32_t y) {
    lv_obj_t *label = m3e_label_create(root, text, role, color);
    ps_ui_text_center(label);
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y);
    return label;
}

static void cancel_clicked(lv_event_t *e) {
    (void)e;
    ps_calibration_close();
}

static lv_obj_t *create_marker(lv_obj_t *root) {
    lv_obj_t *marker = lv_obj_create(root);
    lv_obj_set_size(marker, CAL_TARGET_SIZE, CAL_TARGET_SIZE);
    lv_obj_set_scrollable(marker, false);
    lv_obj_set_clickable(marker, false);
    m3e_style_apply_bg(marker, M3E_ROLE_PRIMARY);
    m3e_style_apply_shape(marker, M3E_SHAPE_FULL);
    ps_ui_pad(marker, 0, 0, 0);
    lv_obj_t *cross = m3e_label_create(marker, "+", M3E_TEXT_HEADLINE, M3E_ROLE_ON_PRIMARY);
    ps_ui_text_font(cross, &lv_font_montserrat_28);
    ps_ui_text_center(cross);
    lv_obj_center(cross);
    return marker;
}

void ps_calibration_open(void) {
    if (!ps_policy_allow_calibration())
        return;
    if (s_root)
        ps_calibration_close();
    reset_session();
    lv_obj_t *layer = ps_ui_layer();
    if (!layer)
        return;
    int32_t w = 0, h = 0;
    layer_size(&w, &h);
    if (w <= 1 || h <= 1)
        return;
    s_root = lv_obj_create(layer);
    if (!s_root)
        return;
    lv_obj_t *root = s_root;
    lv_obj_set_ignore_layout(root, true);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(root, false);
    lv_obj_set_clickable(root, true);
    m3e_style_apply_bg(root, M3E_ROLE_SURFACE_CONTAINER_HIGH);
    m3e_style_apply_shape(root, M3E_SHAPE_NONE);
    ps_ui_pad(root, 0, 0, 0);
    lv_obj_add_event_cb(root, calibration_deleted, LV_EVENT_DELETE, NULL);

    s_progress = label_top(root, "", M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE, m3e_space(2));
    s_hint = label_top(root, PS_UI_TR(tap_the_target), M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT,
                       m3e_space(9));
    ps_ui_text_font(s_hint, &lv_font_montserrat_12);

    lv_obj_t *cancel = m3e_button_create(root, PS_UI_TR(cancel), M3E_BUTTON_TONAL);
    lv_obj_set_size(cancel, 120, CAL_TARGET_SIZE);
    ps_ui_button_fit(cancel);
    lv_obj_add_event_cb(cancel, cancel_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_align(cancel, LV_ALIGN_BOTTOM_MID, 0, -m3e_space(2));

    s_marker = create_marker(root);
    lv_obj_move_foreground(root);
    progress_update();
}

void ps_calibration_close(void) {
    lv_obj_t *root = s_root;
    if (!root)
        return;
    s_root = NULL;
    reset_session();
    lv_obj_delete(root);
}

bool ps_calibration_active(void) {
    return s_root != NULL;
}

static bool finite_value(double v) {
    return v == v && v > -1e12 && v < 1e12;
}

static int32_t round_clamp(double v) {
    if (v <= (double)CAL_RAW_MIN)
        return CAL_RAW_MIN;
    if (v >= (double)CAL_RAW_MAX)
        return CAL_RAW_MAX;
    return (int32_t)(v + 0.5);
}

static bool fit_axis(bool x_axis, int32_t phys_len, int32_t *min_out, int32_t *max_out) {
    double sp = 0.0, sr = 0.0, spp = 0.0, spr = 0.0;
    for (int32_t i = 0; i < CAL_POINTS; i++) {
        double p = (double)(x_axis ? s_samples[i].px : s_samples[i].py);
        double r = (double)(x_axis ? s_samples[i].raw_x : s_samples[i].raw_y);
        sp += p;
        sr += r;
        spp += p * p;
        spr += p * r;
    }
    double den = (double)CAL_POINTS * spp - sp * sp;
    if (!(den > 1e-9))
        return false;
    double a = ((double)CAL_POINTS * spr - sp * sr) / den;
    double b = (sr - a * sp) / (double)CAL_POINTS;
    double v0 = b;
    double v1 = a * (double)(phys_len - 1) + b;
    if (!finite_value(v0) || !finite_value(v1))
        return false;
    int32_t lo = round_clamp(v0);
    int32_t hi = round_clamp(v1);
    if (hi - lo < CAL_MIN_SPAN)
        return false;
    *min_out = lo;
    *max_out = hi;
    return true;
}

static void finish_calibration(void) {
    int32_t min_x = 0, max_x = 0, min_y = 0, max_y = 0;
    if (!fit_axis(true, s_phys_w, &min_x, &max_x) || !fit_axis(false, s_phys_h, &min_y, &max_y)) {
        reset_progress();
        if (s_root)
            progress_update();
        ps_ui_toast_show("Touch calibration invalid; try again", 2400, true);
        return;
    }
    int32_t bounds[4] = {min_x, max_x, min_y, max_y};
    static const char *const keys[4] = {"touch.min_x", "touch.max_x", "touch.min_y", "touch.max_y"};
    for (int i = 0; i < 4; i++) {
        char value[16];
        snprintf(value, sizeof(value), "%d", (int)bounds[i]);
        if (!ps_ui_cfg_set(keys[i], value)) {
            ps_ui_toast_show(PS_UI_TR(touch_calibration_save_failed), 2400, true);
            ps_calibration_close();
            return;
        }
    }
    (void)ps_ui_request_action(PS_UI_ACTION_SAVE_CONFIG, 0);
    ps_ui_toast_show(PS_UI_TR(touch_calibration_saved), 2400, false);
    ps_calibration_close();
}

void ps_calibration_feed(int32_t raw_x, int32_t raw_y, bool pressed) {
    if (!s_root) {
        s_was_pressed = pressed;
        return;
    }
    if (pressed && !s_was_pressed && s_count >= 0 && s_count < CAL_POINTS) {
        int32_t w = 0, h = 0, lx = 0, ly = 0, px = 0, py = 0, pw = 0, ph = 0;
        layer_size(&w, &h);
        logical_target(s_count, w, h, &lx, &ly);
        logical_to_physical(lx, ly, w, h, &px, &py, &pw, &ph);
        s_samples[s_count].raw_x = raw_x;
        s_samples[s_count].raw_y = raw_y;
        s_samples[s_count].px = px;
        s_samples[s_count].py = py;
        s_phys_w = pw;
        s_phys_h = ph;
        s_count++;
        if (s_count >= CAL_POINTS) {
            finish_calibration();
        } else {
            progress_update();
        }
    }
    s_was_pressed = pressed;
}

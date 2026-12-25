/*
 * Purpose: Full-screen 5-point touch calibration overlay and raw min/max fit.
 * Ownership: Static root/widget pointers and bounded samples on ps_ui_layer().
 * Threading: Single UI thread only; touch feed and callbacks are inline.
 * Lifetime: No heap; delete callback clears statics so lv_obj_clean(layer_top) is safe.
 * Related: ui/screens/ps_calibration.h, ui/ps_ui.h, ui/ps_ui_intent.h, ui/ps_ui_m3.h
 */
#include "ui/screens/ps_calibration.h"

#include <stdio.h>

#include "config/ps_policy.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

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
static lv_obj_t *s_cancel;
static cal_sample_t s_samples[CAL_POINTS];
static int32_t s_count;
static int32_t s_phys_w;
static int32_t s_phys_h;
static bool s_was_pressed;
static bool s_pending;
static int32_t s_pending_raw_x;
static int32_t s_pending_raw_y;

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
    s_cancel = NULL;
    s_pending = false;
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
        snprintf(text, sizeof(text), PS_UI_TR(touch_calibration_progress), (int)s_count + 1,
                 CAL_POINTS);
        lv_label_set_text(s_progress, text);
    }
    if (s_hint)
        lv_label_set_text(s_hint, PS_UI_TR(tap_the_target));
    marker_update(s_count);
}

static lv_obj_t *label_top(lv_obj_t *root, const char *text, ps_ui_m3_text_role_t role,
                           ps_ui_m3_role_t color, int32_t y) {
    lv_obj_t *label = ps_ui_m3_label_create(root, text, role, color);
    ps_ui_text_center(label);
    lv_obj_align(label, LV_ALIGN_TOP_MID, 0, y);
    return label;
}

static void close_async(void *unused) {
    (void)unused;
    ps_calibration_close();
}

static void cancel_clicked(lv_event_t *e) {
    (void)e;
    s_pending = false;
    lv_async_call(close_async, NULL);
}

static lv_obj_t *create_marker(lv_obj_t *root) {
    lv_obj_t *marker = lv_obj_create(root);
    lv_obj_set_size(marker, CAL_TARGET_SIZE, CAL_TARGET_SIZE);
    lv_obj_set_scrollable(marker, false);
    lv_obj_set_clickable(marker, false);
    ps_ui_m3_style_apply_bg(marker, PS_UI_M3_ROLE_PRIMARY);
    ps_ui_m3_style_apply_shape(marker, PS_UI_M3_SHAPE_FULL);
    ps_ui_pad(marker, 0, 0, 0);
    lv_obj_t *cross =
        ps_ui_m3_label_create(marker, "+", PS_UI_M3_TEXT_HEADLINE, PS_UI_M3_ROLE_ON_PRIMARY);
    ps_ui_text_font(cross, ps_ui_m3_font_base(28));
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
    ps_ui_m3_style_apply_bg(root, PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH);
    ps_ui_m3_style_apply_shape(root, PS_UI_M3_SHAPE_NONE);
    ps_ui_pad(root, 0, 0, 0);
    lv_obj_add_event_cb(root, calibration_deleted, LV_EVENT_DELETE, NULL);

    s_progress =
        label_top(root, "", PS_UI_M3_TEXT_TITLE, PS_UI_M3_ROLE_ON_SURFACE, ps_ui_m3_space(2));
    s_hint = label_top(root, PS_UI_TR(tap_the_target), PS_UI_M3_TEXT_LABEL,
                       PS_UI_M3_ROLE_ON_SURFACE_VARIANT, ps_ui_m3_space(9));
    ps_ui_text_font(s_hint, ps_ui_m3_font_base(12));

    lv_obj_t *cancel = ps_ui_m3_button_create(root, PS_UI_TR(cancel), PS_UI_M3_BUTTON_TONAL);
    lv_obj_set_size(cancel, 120, CAL_TARGET_SIZE);
    ps_ui_button_fit(cancel);
    lv_obj_add_event_cb(cancel, cancel_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_align(cancel, LV_ALIGN_BOTTOM_MID, 0, -ps_ui_m3_space(2));
    s_cancel = cancel;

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

static bool commit_bounds(const int32_t bounds[4]) {
    static const char *const keys[4] = {"touch.min_x", "touch.max_x", "touch.min_y", "touch.max_y"};
    char previous[4][16];
    for (int i = 0; i < 4; i++) {
        if (!ps_ui_cfg_get(keys[i], previous[i], sizeof(previous[i])))
            snprintf(previous[i], sizeof(previous[i]), "0");
    }
    int written = 0;
    for (int i = 0; i < 4; i++) {
        char value[16];
        snprintf(value, sizeof(value), "%d", (int)bounds[i]);
        if (!ps_ui_cfg_set(keys[i], value)) {
            for (int j = written - 1; j >= 0; j--)
                (void)ps_ui_cfg_set(keys[j], previous[j]);
            return false;
        }
        written++;
    }
    return true;
}

static void finish_calibration(bool defer_close) {
    int32_t min_x = 0, max_x = 0, min_y = 0, max_y = 0;
    if (!fit_axis(true, s_phys_w, &min_x, &max_x) || !fit_axis(false, s_phys_h, &min_y, &max_y)) {
        reset_progress();
        if (s_root)
            progress_update();
        ps_ui_toast_show(PS_UI_TR(touch_calibration_invalid), 2400, true);
        return;
    }
    int32_t bounds[4] = {min_x, max_x, min_y, max_y};
    if (!commit_bounds(bounds)) {
        ps_ui_toast_show(PS_UI_TR(touch_calibration_save_failed), 2400, true);
        if (defer_close)
            lv_async_call(close_async, NULL);
        else
            ps_calibration_close();
        return;
    }
    (void)ps_ui_request_action(PS_UI_ACTION_SAVE_CONFIG, 0);
    ps_ui_toast_show(PS_UI_TR(touch_calibration_saved), 2400, false);
    if (defer_close)
        lv_async_call(close_async, NULL);
    else
        ps_calibration_close();
}

static void process_pending(void *unused) {
    (void)unused;
    if (!s_pending || !s_root)
        return;
    s_pending = false;
    if (s_count < 0 || s_count >= CAL_POINTS)
        return;
    int32_t w = 0, h = 0, lx = 0, ly = 0, px = 0, py = 0, pw = 0, ph = 0;
    layer_size(&w, &h);
    logical_target(s_count, w, h, &lx, &ly);
    logical_to_physical(lx, ly, w, h, &px, &py, &pw, &ph);
    s_samples[s_count].raw_x = s_pending_raw_x;
    s_samples[s_count].raw_y = s_pending_raw_y;
    s_samples[s_count].px = px;
    s_samples[s_count].py = py;
    s_phys_w = pw;
    s_phys_h = ph;
    s_count++;
    if (s_count >= CAL_POINTS)
        finish_calibration(true);
    else
        progress_update();
}

static bool point_in_rect(const lv_obj_t *obj, int32_t x, int32_t y) {
    if (!obj)
        return false;
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    int32_t slack = ps_ui_m3_scale_px(8);
    return x >= area.x1 - slack && x <= area.x2 + slack && y >= area.y1 - slack &&
           y <= area.y2 + slack;
}

static void accept_press(int32_t raw_x, int32_t raw_y, bool defer) {
    if (s_count < 0 || s_count >= CAL_POINTS)
        return;
    int32_t w = 0, h = 0, lx = 0, ly = 0, px = 0, py = 0, pw = 0, ph = 0;
    layer_size(&w, &h);
    logical_target(s_count, w, h, &lx, &ly);
    logical_to_physical(lx, ly, w, h, &px, &py, &pw, &ph);
    if (defer) {
        s_pending_raw_x = raw_x;
        s_pending_raw_y = raw_y;
        s_pending = true;
        lv_async_call(process_pending, NULL);
        return;
    }
    s_samples[s_count].raw_x = raw_x;
    s_samples[s_count].raw_y = raw_y;
    s_samples[s_count].px = px;
    s_samples[s_count].py = py;
    s_phys_w = pw;
    s_phys_h = ph;
    s_count++;
    if (s_count >= CAL_POINTS)
        finish_calibration(false);
    else
        progress_update();
}

void ps_calibration_feed(int32_t raw_x, int32_t raw_y, bool pressed) {
    if (!s_root) {
        s_was_pressed = pressed;
        return;
    }
    if (pressed && !s_was_pressed)
        accept_press(raw_x, raw_y, false);
    s_was_pressed = pressed;
}

void ps_calibration_feed_point(int32_t raw_x, int32_t raw_y, int32_t x, int32_t y, bool pressed,
                               bool primary) {
    if (!s_root) {
        s_was_pressed = pressed;
        return;
    }
    if (pressed && !s_was_pressed) {
        if (primary && !s_pending) {
            lv_obj_update_layout(s_root);
            int32_t w = 0, h = 0, lx = 0, ly = 0;
            layer_size(&w, &h);
            logical_target(s_count < CAL_POINTS ? s_count : CAL_POINTS - 1, w, h, &lx, &ly);
            int32_t reach = CAL_TARGET_SIZE / 2 + ps_ui_m3_scale_px(8);
            bool on_target =
                x >= lx - reach && x <= lx + reach && y >= ly - reach && y <= ly + reach;
            if (on_target && !point_in_rect(s_cancel, x, y))
                accept_press(raw_x, raw_y, true);
        }
    }
    s_was_pressed = pressed;
}

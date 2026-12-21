/*
 * Purpose: horizontal Material 3 slider with a touch target and tap glide.
 * Ownership: LVGL owns the slider, wrapper, and animation.
 * Thread/reentrancy: single LVGL thread; value listeners may delete the slider.
 * Allocation/lifetime: pointer gesture state is freed with the slider.
 * Related: m3e_inputs.h, m3e_motion.
 */
#include "m3e/m3e_inputs.h"

#include "m3e/m3e_motion.h"
#include "m3e/m3e_tokens.h"

#include <math.h>

typedef struct {
    int32_t x;
    bool tracking;
    bool dragged;
} gesture_t;

static int32_t ease_out(const lv_anim_t *a) {
    double t = a->duration > 0 ? (double)LV_CLAMP(0, a->act_time, a->duration) / a->duration : 1.0;
    double rest = 1.0 - t;
    double fraction = 1.0 - rest * rest * rest;
    return (int32_t)llround(a->start_value + ((double)a->end_value - a->start_value) * fraction);
}

static lv_result_t notify_value(lv_obj_t *slider, int32_t value) {
    if (lv_slider_get_value(slider) == value)
        return LV_RESULT_OK;
    lv_slider_set_value(slider, value, LV_ANIM_OFF);
    return lv_obj_send_event(slider, LV_EVENT_VALUE_CHANGED, NULL);
}

static void set_value(void *var, int32_t value) {
    (void)notify_value(var, value);
}

static void glide_done(lv_anim_t *anim) {
    lv_obj_send_event(anim->var, LV_EVENT_READY, NULL);
}

static void finish_value(lv_obj_t *slider, int32_t target) {
    if (notify_value(slider, target) == LV_RESULT_OK)
        lv_obj_send_event(slider, LV_EVENT_READY, NULL);
}

void m3e_slider_animate_to(lv_obj_t *slider, int32_t target, uint32_t duration_ms) {
    if (!slider)
        return;
    int32_t start = lv_slider_get_value(slider);
    target = LV_CLAMP(target, lv_slider_get_min_value(slider), lv_slider_get_max_value(slider));
    lv_anim_delete(slider, set_value);
    if (start == target) {
        lv_obj_send_event(slider, LV_EVENT_READY, NULL);
        return;
    }
    if (!duration_ms || m3e_motion_mode() == M3E_MOTION_OFF) {
        finish_value(slider, target);
        return;
    }
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, slider);
    lv_anim_set_exec_cb(&a, set_value);
    lv_anim_set_values(&a, start, target);
    lv_anim_set_duration(&a, duration_ms);
    lv_anim_set_path_cb(&a, ease_out);
    lv_anim_set_completed_cb(&a, glide_done);
    lv_anim_set_early_apply(&a, false);
    if (!lv_anim_start(&a))
        finish_value(slider, target);
}

bool m3e_slider_is_animating(lv_obj_t *slider) {
    return slider && lv_anim_get(slider, set_value);
}

int32_t m3e_slider_get_target(lv_obj_t *slider) {
    lv_anim_t *anim = slider ? lv_anim_get(slider, set_value) : NULL;
    return anim ? anim->end_value : m3e_slider_get_value(slider);
}

static int32_t from_pointer(lv_obj_t *slider, int32_t x) {
    lv_area_t bounds;
    lv_obj_get_coords(slider, &bounds);
    int32_t length = LV_MAX(1, bounds.x2 - bounds.x1);
    int32_t offset = LV_CLAMP(0, x - bounds.x1, length);
    if (lv_obj_get_style_base_dir(slider, 0) == LV_BASE_DIR_RTL)
        offset = length - offset;
    int32_t min = lv_slider_get_min_value(slider);
    int64_t range = (int64_t)lv_slider_get_max_value(slider) - min;
    return (int32_t)(min + (range * offset + length / 2) / length);
}

static void pressed(lv_event_t *event) {
    lv_indev_t *indev = lv_event_get_indev(event);
    if (!indev || lv_indev_get_type(indev) != LV_INDEV_TYPE_POINTER)
        return;
    gesture_t *gesture = lv_event_get_user_data(event);
    lv_point_t point;
    lv_indev_get_point(indev, &point);
    gesture->x = point.x;
    gesture->tracking = true;
    gesture->dragged = false;
    lv_anim_delete(lv_event_get_current_target(event), set_value);
}

static void pointer_event(lv_event_t *event) {
    gesture_t *gesture = lv_event_get_user_data(event);
    if (!gesture->tracking)
        return;
    lv_indev_t *indev = lv_event_get_indev(event);
    if (!indev || lv_indev_get_type(indev) != LV_INDEV_TYPE_POINTER) {
        gesture->tracking = false;
        return;
    }
    lv_obj_t *slider = lv_event_get_current_target(event);
    lv_point_t point;
    lv_indev_get_point(indev, &point);
    lv_event_code_t code = lv_event_get_code(event);
    bool terminal = code != LV_EVENT_PRESSING;
    bool scrolling = lv_indev_get_scroll_obj(indev) != NULL;

    /* Skip the native slider's immediate pointer assignment. Key events are
     * unaffected. */
    lv_event_stop_processing(event);
    if (terminal) {
        gesture->tracking = false;
        /* Slider/base handlers are skipped for pointer release. */
        lv_obj_remove_state(slider, LV_STATE_PRESSED);
    }
    if (scrolling || code == LV_EVENT_PRESS_LOST)
        return;
    if (LV_ABS(point.x - gesture->x) > m3e_scale_px(8))
        gesture->dragged = true;
    if (gesture->dragged) {
        lv_obj_set_scroll_chain_ver(slider, false);
        int32_t value = from_pointer(slider, point.x);
        if (terminal)
            finish_value(slider, value);
        else
            set_value(slider, value);
    } else if (terminal) {
        m3e_slider_animate_to(slider, from_pointer(slider, point.x), 240);
    }
}

static void delete_cb(lv_event_t *event) {
    lv_anim_delete(lv_event_get_current_target(event), set_value);
    lv_free(lv_event_get_user_data(event));
}

lv_obj_t *m3e_slider_safe_create(lv_obj_t *parent, int32_t min, int32_t max, int32_t value) {
    lv_obj_t *wrapper = lv_obj_create(parent);
    lv_obj_remove_style_all(wrapper);
    lv_obj_set_scrollable(wrapper, false);
    lv_obj_set_clickable(wrapper, false);
    lv_obj_set_size(wrapper, LV_PCT(100), m3e_scale_px(48));
    lv_obj_set_style_pad_hor(wrapper, m3e_scale_px(8), 0);
    lv_obj_t *slider = m3e_slider_create(wrapper, min, max, value);
    lv_obj_set_size(slider, LV_PCT(100), m3e_scale_px(16));
    lv_obj_center(slider);
    lv_obj_set_ext_click_area(slider, m3e_scale_px(16));
    lv_obj_set_style_bg_color(slider, m3e_color(M3E_ROLE_SECONDARY_CONTAINER), LV_PART_MAIN);
    lv_obj_set_style_pad_hor(slider, m3e_scale_px(-4), LV_PART_KNOB);
    lv_obj_set_style_pad_ver(slider, m3e_scale_px(8), LV_PART_KNOB);
    lv_obj_set_style_pad_hor(slider, m3e_scale_px(-5), LV_PART_KNOB | LV_STATE_PRESSED);
    lv_obj_set_style_pad_ver(slider, m3e_scale_px(10), LV_PART_KNOB | LV_STATE_PRESSED);
    lv_obj_set_style_border_width(slider, 0, LV_PART_KNOB);
    lv_obj_set_style_shadow_width(slider, 0, LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 0, LV_PART_INDICATOR);
    gesture_t *gesture = lv_malloc_zeroed(sizeof(*gesture));
    if (gesture) {
        lv_obj_add_event_cb(slider, pressed, LV_EVENT_PRESSED, gesture);
        lv_obj_add_event_cb(slider, pointer_event, LV_EVENT_PRESSING | LV_EVENT_PREPROCESS,
                            gesture);
        lv_obj_add_event_cb(slider, pointer_event, LV_EVENT_RELEASED | LV_EVENT_PREPROCESS,
                            gesture);
        lv_obj_add_event_cb(slider, pointer_event, LV_EVENT_PRESS_LOST | LV_EVENT_PREPROCESS,
                            gesture);
        lv_obj_add_event_cb(slider, delete_cb, LV_EVENT_DELETE, gesture);
    }
    return slider;
}

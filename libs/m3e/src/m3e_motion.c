/*
 * Purpose: deterministic spatial/effects spring path solvers and hold-to-wobble animation.
 * Ownership: module-owned motion mode; per-widget animations are owned by LVGL.
 * Thread/reentrancy: single UI/event-loop thread; no locks.
 * Allocation/lifetime: no allocation; animations are created and deleted by LVGL.
 * Related: m3e_button, m3e_modal.
 */
#include "m3e/m3e_motion.h"

#include <math.h>
#include <stdint.h>

static m3e_motion_mode_t s_mode = M3E_MOTION_EXPRESSIVE;
static uint32_t s_speed_percent = 100u;

static int32_t path_linear(const lv_anim_t *a) {
    if (a->duration <= 0)
        return 1024;
    int32_t t = LV_CLAMP(a->act_time, 0, a->duration);
    return (int32_t)(((int64_t)t * 1024) / a->duration);
}

/* Underdamped spatial spring: omega_n=14.0, zeta=0.72. */
static int32_t path_spatial(const lv_anim_t *a) {
    if (a->duration <= 0)
        return 1024;
    double t = (double)LV_CLAMP(a->act_time, 0, a->duration) / (double)a->duration;
    const double wn = 14.0, zeta = 0.72;
    double sigma = zeta * wn;
    double wd = wn * sqrt(1.0 - zeta * zeta);
    double y = 1.0 - exp(-sigma * t) * (cos(wd * t) + (sigma / wd) * sin(wd * t));
    return (int32_t)lround(y * 1024.0);
}

/* Critically damped effects spring: omega_n=12.0. */
static int32_t path_effects(const lv_anim_t *a) {
    if (a->duration <= 0)
        return 1024;
    double t = (double)LV_CLAMP(a->act_time, 0, a->duration) / (double)a->duration;
    const double wn = 12.0;
    double y = 1.0 - exp(-wn * t) * (1.0 + wn * t);
    return (int32_t)lround(y * 1024.0);
}

void m3e_motion_set_mode(m3e_motion_mode_t mode) {
    s_mode = mode;
}

m3e_motion_mode_t m3e_motion_mode(void) {
    return s_mode;
}

void m3e_motion_set_speed(uint32_t percent) {
    if (percent < 50u) {
        percent = 50u;
    }
    if (percent > 200u) {
        percent = 200u;
    }
    s_speed_percent = percent;
}

int32_t m3e_motion_get_speed(void) {
    return (int32_t)s_speed_percent;
}

lv_anim_path_cb_t m3e_motion_path(m3e_spring_kind_t spring) {
    if (s_mode == M3E_MOTION_OFF)
        return path_linear;
    if (s_mode == M3E_MOTION_ESSENTIAL || spring == M3E_SPRING_EFFECTS)
        return path_effects;
    return path_spatial;
}

uint32_t m3e_motion_duration(m3e_spring_kind_t spring, uint32_t base_ms) {
    uint64_t scaled;
    if (s_mode == M3E_MOTION_OFF)
        return 0;
    scaled =
        s_mode == M3E_MOTION_ESSENTIAL
            ? (uint64_t)base_ms * 3U / 4U
            : (spring == M3E_SPRING_SPATIAL ? (uint64_t)base_ms * 11U / 10U : (uint64_t)base_ms);
    scaled = scaled * 100u / (uint64_t)s_speed_percent;
    if (scaled == 0 && base_ms > 0)
        scaled = 1;
    return scaled > UINT32_MAX ? UINT32_MAX : (uint32_t)scaled;
}

static void wobble_exec(void *var, int32_t value) {
    lv_obj_set_style_transform_rotation((lv_obj_t *)var, value, 0);
}

void m3e_motion_wobble_start(lv_obj_t *obj) {
    if (!obj || s_mode == M3E_MOTION_OFF)
        return;
    lv_anim_delete(obj, wobble_exec);
    lv_obj_set_style_transform_pivot_x(obj, lv_pct(50), 0);
    lv_obj_set_style_transform_pivot_y(obj, lv_pct(50), 0);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_exec_cb(&a, wobble_exec);
    lv_anim_set_values(&a, -35, 35);
    lv_anim_set_duration(&a, 90);
    lv_anim_set_reverse_duration(&a, 90);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&a, path_linear);
    lv_anim_start(&a);
}

void m3e_motion_wobble_stop(lv_obj_t *obj) {
    if (!obj)
        return;
    lv_anim_delete(obj, wobble_exec);
    lv_obj_set_style_transform_rotation(obj, 0, 0);
}

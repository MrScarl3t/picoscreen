/*
 * Purpose: deterministic spatial/effects spring path solvers and corner transition descriptors.
 * Ownership: module-owned motion mode; per-widget animations are owned by LVGL.
 * Thread/reentrancy: single UI/event-loop thread; no locks.
 * Allocation/lifetime: no allocation; animations are created and deleted by LVGL.
 * Related: m3e_button, m3e_modal.
 */
#include "m3e/m3e_motion.h"

#include "m3e_button_motion.h"

#include <math.h>
#include <stdint.h>

static m3e_motion_mode_t s_mode = M3E_MOTION_EXPRESSIVE;
static uint32_t s_speed_percent = 100u;
static bool s_decorations_paused;

static double progress(const lv_anim_t *a) {
    if (a->duration <= 0)
        return 1.0;
    return (double)LV_CLAMP(0, a->act_time, a->duration) / a->duration;
}

static int32_t interpolate(const lv_anim_t *a, double fraction) {
    return (int32_t)llround(a->start_value + ((double)a->end_value - a->start_value) * fraction);
}

static int32_t path_linear(const lv_anim_t *a) {
    return interpolate(a, progress(a));
}

/* Advance to the first crossing of the target, over the full animation duration. */
static int32_t path_spatial(const lv_anim_t *a) {
    const double wn = 14.0, zeta = 0.72;
    const double sigma = zeta * wn;
    const double wd = wn * sqrt(1.0 - zeta * zeta);
    const double crossing = (3.141592653589793 - atan(wd / sigma)) / wd;
    const double fraction = progress(a);
    if (fraction >= 1.0)
        return a->end_value;
    const double t = fraction * crossing;
    double y = 1.0 - exp(-sigma * t) * (cos(wd * t) + (sigma / wd) * sin(wd * t));
    return interpolate(a, y);
}

/* Critically damped effects spring: normalize to reach the exact target at t=1. */
static int32_t path_effects(const lv_anim_t *a) {
    const double t = progress(a);
    const double wn = 12.0;
    const double endpoint = 1.0 - exp(-wn) * (1.0 + wn);
    return interpolate(a, (1.0 - exp(-wn * t) * (1.0 + wn * t)) / endpoint);
}

static const lv_style_prop_t radius_props[] = {LV_STYLE_RADIUS, LV_STYLE_PROP_INV};
static lv_style_transition_dsc_t radius_pressed = {
    .props = radius_props, .path_xcb = path_effects, .time = 120};
static lv_style_transition_dsc_t radius_released = {
    .props = radius_props, .path_xcb = path_spatial, .time = 198};

static void update_radius_transitions(void) {
    radius_pressed.path_xcb = m3e_motion_path(M3E_SPRING_EFFECTS);
    radius_pressed.time = m3e_motion_duration(M3E_SPRING_EFFECTS, 120);
    radius_released.path_xcb = m3e_motion_path(M3E_SPRING_SPATIAL);
    radius_released.time = m3e_motion_duration(M3E_SPRING_SPATIAL, 180);
}

const lv_style_transition_dsc_t *m3e__button_radius_transition(bool pressing) {
    return pressing ? &radius_pressed : &radius_released;
}

void m3e_motion_set_mode(m3e_motion_mode_t mode) {
    s_mode = mode;
    update_radius_transitions();
}

m3e_motion_mode_t m3e_motion_mode(void) {
    return s_mode;
}

void m3e_motion_set_decorations_paused(bool paused) {
    s_decorations_paused = paused;
}

bool m3e_motion_decorations_enabled(void) {
    return s_mode == M3E_MOTION_EXPRESSIVE && !s_decorations_paused;
}

void m3e_motion_set_speed(uint32_t percent) {
    if (percent < 50u) {
        percent = 50u;
    }
    if (percent > 200u) {
        percent = 200u;
    }
    s_speed_percent = percent;
    update_radius_transitions();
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

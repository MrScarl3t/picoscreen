#include "m3_ripple.h"
#include "m3_motion.h"
#include "m3_shape.h"
#include "m3_theme.h"
#include <math.h>

void m3_ripple_init(m3_ripple_t *r, lv_obj_t *clip) {
    if (r == NULL)
        return;
    if (clip == NULL) {
        *r = (m3_ripple_t){0};
        return;
    }
    *r = (m3_ripple_t){.dot = m3_box(clip)};
    lv_obj_set_style_clip_corner(clip, true, 0);
    lv_obj_set_style_radius(r->dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_hidden(r->dot, true);
}

void m3_ripple_press(m3_ripple_t *r, uint32_t now) {
    if (r == NULL)
        return;
    r->started = m3_motion_clock(now);
    r->active = true;
    r->lifting = false;
}

void m3_ripple_release(m3_ripple_t *r, uint32_t now) {
    if (r == NULL)
        return;
    if (r->active && !r->lifting) {
        r->lifting = true;
        r->released = m3_motion_clock(now);
    }
}

bool m3_ripple_tick(m3_ripple_t *r, uint32_t now, lv_color_t color, bool reduced) {
    if (r == NULL)
        return false;
    if (m3_motion_is_suspended())
        return r->active;
    if (r->dot == NULL) {
        r->active = false;
        return false;
    }
    const uint32_t clock = m3_motion_clock(now);
    if (!r->active || (r->lifting && (reduced || clock - r->released >= 150U))) {
        r->active = false;
        lv_obj_set_hidden(r->dot, true);
        return false;
    }
    lv_obj_t *clip = lv_obj_get_parent(r->dot);
    if (clip == NULL) {
        r->active = false;
        lv_obj_set_hidden(r->dot, true);
        return false;
    }
    float width = (float)lv_obj_get_width(clip);
    float height = (float)lv_obj_get_height(clip);
    float age = (float)(clock - r->started);
    float progress = reduced ? 1 : m3_lerp(0, 1, age / 225);
    float opacity = reduced ? 1 : m3_lerp(0, 1, age / 75);
    if (r->lifting)
        opacity *= m3_lerp(1, 0, (float)(clock - r->released) / 150);
    int32_t diameter = (int32_t)ceilf(hypotf(width, height) * progress);
    lv_obj_set_size(r->dot, diameter, diameter);
    lv_obj_center(r->dot);
    lv_obj_set_style_bg_color(r->dot, color, 0);
    lv_obj_set_style_bg_opa(r->dot, (lv_opa_t)lroundf(26 * opacity), 0);
    lv_obj_set_hidden(r->dot, false);
    return r->lifting || progress < 1 || opacity < 1;
}

static void allow_focus_halo(lv_obj_t *obj) {
    lv_obj_set_overflow_visible(obj, true);
    for (lv_obj_t *ancestor = lv_obj_get_parent(obj); ancestor != NULL;
         ancestor = lv_obj_get_parent(ancestor)) {
        if (lv_obj_is_scrollable(ancestor))
            break;
        if (lv_obj_get_style_clip_corner(ancestor, LV_PART_MAIN))
            break;
        lv_obj_set_overflow_visible(ancestor, true);
        if (lv_obj_get_parent(ancestor) == NULL)
            break;
    }
}

void m3_focus_ring(lv_obj_t *obj, m3_density_t density, lv_color_t color, bool focused) {
    if (obj == NULL)
        return;
    const int32_t width = focused ? m3_dp(density, 3) : 0;
    const int32_t gap = m3_dp(density, 2);
    lv_obj_set_style_outline_color(obj, color, 0);
    lv_obj_set_style_outline_opa(obj, focused ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_outline_width(obj, width, 0);
    lv_obj_set_style_outline_pad(obj, gap, 0);
    if (focused)
        allow_focus_halo(obj);
    lv_obj_refresh_ext_draw_size(obj);
    lv_obj_invalidate(obj);
}

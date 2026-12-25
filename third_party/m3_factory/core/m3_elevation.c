#include "m3_elevation.h"

static void allow_shadow_overflow(lv_obj_t *obj) {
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
    lv_obj_refresh_ext_draw_size(obj);
    lv_obj_invalidate(obj);
}

int32_t m3_elevation_dp(m3_elevation_t elevation) {
    switch (elevation) {
    case M3_ELEVATION_1:
        return 1;
    case M3_ELEVATION_2:
        return 2;
    case M3_ELEVATION_3:
        return 3;
    case M3_ELEVATION_6:
        return 6;
    case M3_ELEVATION_0:
    default:
        return 0;
    }
}

void m3_elevation_apply_dp(lv_obj_t *obj, m3_density_t density, lv_color_t shadow_color,
                           float width_dp, float offset_dp, bool disabled) {
    if (obj == NULL)
        return;
    if (disabled || width_dp <= 0.0F) {
        lv_obj_set_style_shadow_width(obj, 0, 0);
        lv_obj_set_style_shadow_offset_y(obj, 0, 0);
        lv_obj_set_style_shadow_opa(obj, LV_OPA_TRANSP, 0);
        lv_obj_set_style_shadow_color(obj, shadow_color, 0);
        lv_obj_refresh_ext_draw_size(obj);
        lv_obj_invalidate(obj);
        return;
    }
    lv_obj_set_style_shadow_color(obj, shadow_color, 0);
    lv_obj_set_style_shadow_width(obj, m3_dp(density, width_dp), 0);
    lv_obj_set_style_shadow_offset_y(obj, m3_dp(density, offset_dp), 0);
    lv_obj_set_style_shadow_spread(obj, 0, 0);
    lv_obj_set_style_shadow_opa(obj, LV_OPA_30, 0);
    allow_shadow_overflow(obj);
}

void m3_elevation_apply(lv_obj_t *obj, m3_density_t density, lv_color_t shadow_color,
                        m3_elevation_t elevation, bool disabled) {
    const int32_t width = m3_elevation_dp(elevation);
    const float offset = width >= 6 ? 2.0F : (width > 0 ? 1.0F : 0.0F);
    m3_elevation_apply_dp(obj, density, shadow_color, (float)width, offset, disabled);
}

/* Purpose: m3_color Material 3 foundation API.
 * Ownership: Caller owns values and LVGL parent objects.
 * Threading: LVGL operations run on the display thread.
 * Lifetime: Value types need no release. Objects follow parent lifetime.
 * Related: m3_core.h and the corresponding foundation implementation.
 */
#ifndef M3_COLOR_H
#define M3_COLOR_H
#include <lvgl/lvgl.h>
typedef enum { M3_LIGHT, M3_DARK, M3_HIGH_CONTRAST_LIGHT, M3_HIGH_CONTRAST_DARK } m3_mode_t;
typedef enum { M3_REST, M3_HOVER, M3_FOCUS, M3_PRESS, M3_DRAG } m3_interaction_t;
typedef struct {
    lv_color_t primary, on_primary, primary_container, on_primary_container;
    lv_color_t secondary, on_secondary, secondary_container, on_secondary_container;
    lv_color_t tertiary, on_tertiary, tertiary_container, on_tertiary_container;
    lv_color_t error, on_error, error_container, on_error_container;
    lv_color_t surface, on_surface, surface_variant, on_surface_variant;
    lv_color_t surface_bright, surface_dim, surface_tint;
    lv_color_t surface_container_lowest, surface_container_low, surface_container;
    lv_color_t surface_container_high, surface_container_highest;
    lv_color_t inverse_surface, inverse_on_surface, inverse_primary, outline, outline_variant,
        scrim, shadow;
    lv_color_t primary_fixed, primary_fixed_dim, on_primary_fixed, on_primary_fixed_variant;
    lv_color_t secondary_fixed, secondary_fixed_dim, on_secondary_fixed, on_secondary_fixed_variant;
    lv_color_t tertiary_fixed, tertiary_fixed_dim, on_tertiary_fixed, on_tertiary_fixed_variant;
} m3_colors_t;
enum { M3_DISABLED_CONTENT = 97, M3_DISABLED_CONTAINER = 31 };
m3_colors_t m3_colors(lv_color_t seed, m3_mode_t mode);
lv_opa_t m3_state_alpha(m3_interaction_t interaction);
#endif

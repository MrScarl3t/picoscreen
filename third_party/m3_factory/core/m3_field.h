/* Purpose: Shared Material 3 text-field plate, label, notch and secure-mask helpers.
 * Ownership: Callers own LVGL objects and layer/area arguments; no storage is owned.
 * Threading: Draw and style helpers run on the LVGL display thread only.
 * Lifetime: Helpers mutate object styles only; helper data has static lifetime.
 * Related: m3_color.h, m3_type.h, m3_core.h and text-field templates.
 */
#ifndef M3_FIELD_H
#define M3_FIELD_H

#include "m3_color.h"
#include "m3_dp.h"
#include "m3_type.h"
#include <lvgl/lvgl.h>

typedef enum { M3_FIELD_FILLED, M3_FIELD_OUTLINED } m3_field_variant_t;

enum {
    M3_FIELD_FILLED_TOP_RADIUS_DP = 4,
    M3_FIELD_OUTLINED_RADIUS_DP = 4,
    M3_FIELD_LABEL_REST_SP = 16,
    M3_FIELD_LABEL_FLOAT_SP = 12,
    M3_FIELD_STROKE_IDLE_DP = 1,
    M3_FIELD_STROKE_FOCUS_DP = 2,
    M3_FIELD_SECURE_MASK_CODEPOINT = 0x2022,
};

#define M3_FIELD_SECURE_MASK "\xE2\x80\xA2"

typedef struct {
    m3_field_variant_t variant;
    lv_color_t fill, surface, stroke, underline;
    lv_opa_t fill_opa, stroke_opa, underline_opa;
    int32_t stroke_dp;
    bool show_underline;
    int32_t notch_left, notch_right;
} m3_field_paint_t;

/* Filled: 4 dp top corners and square bottom; optional full-width underline.
 * Outlined: 4 dp rounded border with a top-edge notch [notch_left, notch_right]. */
void m3_field_draw(lv_layer_t *layer, const lv_area_t *area, m3_density_t density,
                   const m3_field_paint_t *paint);

/* Apply centered 16 sp or floating 12 sp typography to a label object. */
void m3_field_apply_label(lv_obj_t *label, m3_density_t density, bool floating);

/* Space above an outlined plate so a floating label is never sliced. */
int32_t m3_field_top_room(m3_density_t density, const lv_font_t *floating_font);

/* Label y offsets: centered in the field, or centered on an outlined top border. */
int32_t m3_field_rest_label_y(const lv_font_t *font, int32_t face_height);
int32_t m3_field_float_label_y(const lv_font_t *floating_font, bool outlined);

/* Compute the top-border notch around a raised label. */
void m3_field_notch_from_label(lv_obj_t *label, const lv_area_t *area, m3_density_t density,
                               bool raised, int32_t *notch_left, int32_t *notch_right);

/* Allow outlined labels to overflow the field and non-scrollable ancestors. */
void m3_field_allow_overflow(lv_obj_t *field);

/* Error-aware color helpers, including error propagation to prefix content. */
lv_color_t m3_field_accent(const m3_colors_t *colors, bool error, bool focused, bool disabled);
lv_color_t m3_field_prefix_color(const m3_colors_t *colors, bool error, bool disabled);

/* UTF-8 bullet used to mask secure text fields. */
const char *m3_field_secure_mask_utf8(void);

#endif

#include "m3_type.h"
#include "m3_roboto_fonts.h"
static const m3_type_t scale[2][M3_TYPE_COUNT] = {
    {
        {57.00F, 64.00F, -0.25F, 400},
        {45.00F, 52.00F, 0.00F, 400},
        {36.00F, 44.00F, 0.00F, 400},
        {32.00F, 40.00F, 0.00F, 400},
        {28.00F, 36.00F, 0.00F, 400},
        {24.00F, 32.00F, 0.00F, 400},
        {22.00F, 28.00F, 0.00F, 400},
        {16.00F, 24.00F, 0.15F, 500},
        {14.00F, 20.00F, 0.10F, 500},
        {16.00F, 24.00F, 0.50F, 400},
        {14.00F, 20.00F, 0.25F, 400},
        {12.00F, 16.00F, 0.40F, 400},
        {14.00F, 20.00F, 0.10F, 500},
        {12.00F, 16.00F, 0.50F, 500},
        {11.00F, 16.00F, 0.50F, 500},
    },
    {
        {57.00F, 64.00F, -0.25F, 500},
        {45.00F, 52.00F, 0.00F, 500},
        {36.00F, 44.00F, 0.00F, 500},
        {32.00F, 40.00F, 0.00F, 500},
        {28.00F, 36.00F, 0.00F, 500},
        {24.00F, 32.00F, 0.00F, 500},
        {22.00F, 28.00F, 0.00F, 500},
        {16.00F, 24.00F, 0.15F, 500},
        {14.00F, 20.00F, 0.10F, 500},
        {16.00F, 24.00F, 0.50F, 500},
        {14.00F, 20.00F, 0.25F, 500},
        {12.00F, 16.00F, 0.40F, 500},
        {14.00F, 20.00F, 0.10F, 500},
        {12.00F, 16.00F, 0.50F, 500},
        {11.00F, 16.00F, 0.50F, 500},
    },
};

m3_type_t m3_type(m3_type_role_t role, bool emphasized) {
    return scale[emphasized][(unsigned)role < M3_TYPE_COUNT ? role : M3_BODY_MEDIUM];
}

void m3_type_apply(lv_obj_t *label, m3_density_t density, m3_type_role_t role, bool emphasized) {
    m3_type_t spec = m3_type(role, emphasized);
    int target = m3_sp(density, spec.size);
    const lv_font_t *font = m3_roboto_font_nearest(target, spec.weight);
    lv_obj_set_style_text_font(label, font, 0);
    int32_t tracking =
        spec.tracking > 0 ? -m3_sp(density, -spec.tracking) : m3_sp(density, spec.tracking);
    lv_obj_set_style_text_letter_space(label, tracking, 0);
    lv_obj_set_style_text_line_space(label, m3_sp(density, spec.line_height) - font->line_height,
                                     0);
}

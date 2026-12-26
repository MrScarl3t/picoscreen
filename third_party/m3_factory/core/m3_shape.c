#include "m3_shape.h"
#include <math.h>

float m3_corner_dp(m3_corner_t corner, float short_edge_dp) {
    static const float scale[] = {0, 4, 8, 12, 16, 20, 28, 32, 48};
    return (unsigned)corner < M3_CORNER_FULL ? scale[corner] : short_edge_dp * 0.5F;
}

float m3_lerp(float a, float b, float t) {
    return a + (b - a) * fminf(1, fmaxf(0, t));
}

static float boundary(unsigned shape, float angle) {
    switch (shape % M3_SHAPE_COUNT) {
    case 0:
        return 1;
    case 1:
        return 0.80F + 0.20F * cosf(4 * angle);
    case 2:
        return 0.82F + 0.18F * cosf(6 * angle);
    case 3:
        return 0.85F + 0.15F * cosf(3 * angle);
    case 4:
        return 0.88F + 0.12F * sinf(4 * angle);
    case 5:
        return 0.76F + 0.24F * cosf(8 * angle);
    default:
        return 0.83F + 0.17F * cosf(5 * angle);
    }
}

void m3_shape_morph(lv_point_precise_t out[M3_SHAPE_POINTS], unsigned from, unsigned to,
                    float amount, float radius) {
    for (unsigned i = 0; i < M3_SHAPE_POINTS; ++i) {
        float angle = (float)i * (6.283185307F / (float)M3_SHAPE_POINTS);
        float r = radius * m3_lerp(boundary(from, angle), boundary(to, angle), amount);
        out[i].x = (lv_value_precise_t)lroundf(r * cosf(angle));
        out[i].y = (lv_value_precise_t)lroundf(r * sinf(angle));
    }
}

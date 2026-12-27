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
        /* Soft burst: eight shallow rounded lobes. */
        return 0.84F + 0.16F * cosf(8.0F * angle);
    case 1:
        /* Nine-sided cookie: nine rounded petals. */
        return 0.78F + 0.22F * cosf(9.0F * angle);
    case 2: {
        /* Pentagon: straight edges between five rounded corners. */
        const float sector = 6.28318530718F / 5.0F;
        const float local = fmodf(angle + 0.5F * sector, sector) - 0.5F * sector;
        return cosf(3.14159265359F / 5.0F) / cosf(local);
    }
    case 3: {
        /* Pill: superellipse with broad flattened sides. */
        const float c = fabsf(cosf(angle));
        const float s = fabsf(sinf(angle)) / 0.58F;
        const float c2 = c * c;
        const float s2 = s * s;
        return 1.0F / sqrtf(sqrtf(c2 * c2 + s2 * s2));
    }
    case 4:
        /* Sunny: eight pointed rays with sharp valleys. */
        return 0.68F + 0.32F * fabsf(cosf(4.0F * angle));
    case 5:
        /* Four-sided cookie: four deep rounded lobes. */
        return 0.70F + 0.30F * cosf(4.0F * angle);
    default: {
        /* Oval: elongated ellipse. */
        const float c = cosf(angle);
        const float s = sinf(angle);
        return 1.0F / sqrtf(c * c + (s * s) / (0.66F * 0.66F));
    }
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

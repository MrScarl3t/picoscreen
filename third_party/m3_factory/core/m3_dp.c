#include "m3_dp.h"
#include <math.h>

int32_t m3_dp(m3_density_t density, float dp) {
    const float dpi = density.dpi > 0.0F ? density.dpi : 160.0F;
    const float pixels = roundf(dp * dpi / 160.0F);
    if (!isfinite(pixels))
        return 0;
    if (pixels >= (float)INT32_MAX)
        return INT32_MAX;
    if (pixels <= (float)INT32_MIN)
        return INT32_MIN;
    return dp > 0.0F && pixels < 1.0F ? 1 : (int32_t)pixels;
}

int32_t m3_sp(m3_density_t density, float sp) {
    return m3_dp(density, sp * (density.font_scale > 0.0F ? density.font_scale : 1.0F));
}

m3_window_t m3_window_class(m3_density_t density, int32_t width) {
    if (width < m3_dp(density, 600))
        return M3_COMPACT;
    return width < m3_dp(density, 840) ? M3_MEDIUM : M3_EXPANDED;
}

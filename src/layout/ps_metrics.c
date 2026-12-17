/*
 * Purpose: Converts panel resolution and physical diagonal into PPI and UI scale percent.
 * Ownership: Pure functions; no state, no allocation, caller owns all output storage.
 * Threading: Reentrant and thread-safe.
 * Lifetime: Results are returned by value or written to caller pointers.
 * Related: layout/ps_layout.h, config/settings.def.
 */
#include "layout/ps_layout.h"

#include <math.h>

#define PS_REFERENCE_TENTHS 35
#define PS_MIN_SCALE_PCT 78
#define PS_MAX_SCALE_PCT 130
#define PS_REFERENCE_SHORT_EDGE_PX 480
#define PS_REFERENCE_SHORT_EDGE_SCALE_PCT 124

static double reference_ppi(void) {
    return sqrt(532.0 * 532.0 + 300.0 * 300.0) * 10.0 / (double)PS_REFERENCE_TENTHS;
}

int32_t ps_layout_screen_diagonal_tenths(int32_t configured_tenths, int32_t width_px,
                                         int32_t height_px) {
    int32_t shorter;
    int32_t longer;
    double diagonal;
    if (configured_tenths > 0) {
        return configured_tenths;
    }
    if (width_px <= 0 || height_px <= 0) {
        return PS_REFERENCE_TENTHS;
    }
    shorter = width_px < height_px ? width_px : height_px;
    longer = width_px > height_px ? width_px : height_px;
    if (shorter == 300 && longer == 532) {
        return 35;
    }
    if (shorter == 480 && longer == 800) {
        return 43;
    }
    if (shorter == 600 && longer == 1024) {
        return 70;
    }
    diagonal = sqrt((double)width_px * (double)width_px + (double)height_px * (double)height_px);
    if (diagonal <= 760.0) {
        return 35;
    }
    if (diagonal <= 1050.0) {
        return 43;
    }
    return 70;
}

int32_t ps_layout_scale_pct(int32_t width_px, int32_t height_px, int32_t diagonal_tenths) {
    float ppi = 0.0f;
    int32_t scale = 100;
    ps_layout_physical_metrics(width_px, height_px, diagonal_tenths, &ppi, &scale);
    return scale;
}

void ps_layout_physical_metrics(int32_t width_px, int32_t height_px, int32_t diagonal_tenths,
                                float *ppi_out, int32_t *scale_pct_out) {
    double pixels;
    double ppi;
    double percent;
    int32_t rounded;
    int32_t short_edge;
    int64_t fit_pct;
    if (ppi_out == NULL && scale_pct_out == NULL) {
        return;
    }
    if (width_px <= 0 || height_px <= 0) {
        if (ppi_out != NULL) {
            *ppi_out = 0.0f;
        }
        if (scale_pct_out != NULL) {
            *scale_pct_out = 100;
        }
        return;
    }
    if (diagonal_tenths <= 0) {
        diagonal_tenths = ps_layout_screen_diagonal_tenths(0, width_px, height_px);
    }
    pixels = sqrt((double)width_px * (double)width_px + (double)height_px * (double)height_px);
    ppi = pixels * 10.0 / (double)diagonal_tenths;
    percent = ppi / reference_ppi() * 100.0;
    /* Preserve physical density where the viewport has room for the controls. */
    short_edge = width_px < height_px ? width_px : height_px;
    fit_pct =
        ((int64_t)short_edge * PS_REFERENCE_SHORT_EDGE_SCALE_PCT + PS_REFERENCE_SHORT_EDGE_PX / 2) /
        PS_REFERENCE_SHORT_EDGE_PX;
    rounded = (int32_t)fmin(percent + 0.5, PS_MAX_SCALE_PCT);
    if (rounded > fit_pct)
        rounded = (int32_t)fit_pct;
    if (rounded < PS_MIN_SCALE_PCT)
        rounded = PS_MIN_SCALE_PCT;
    if (ppi_out != NULL) {
        *ppi_out = (float)ppi;
    }
    if (scale_pct_out != NULL) {
        *scale_pct_out = rounded;
    }
}

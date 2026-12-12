/*
 * Purpose: HCT colour engine: CAM16 forward/inverse under D65 defaults plus a tone solver.
 * Ownership: private to libs/m3e; one cached viewing-condition struct after init.
 * Thread/reentrancy: init is idempotent, not thread-safe; use the single UI thread.
 * Allocation/lifetime: no allocation; all state is static.
 * Related: m3e_color.c (sRGB/XYZ helpers), m3e_tokens.c (palette roles)
 */
#include "m3e_hct.h"

#include "m3e_color.h"

#include <math.h>
#include <stdbool.h>
#include <stddef.h>

/* CAM16 default viewing conditions (Material Color Utilities defaults). */
typedef struct {
    double dr, dg, db;
    double fl, n, z, nbb, ncb, nc, aw, c;
} m3e_vc_t;

static m3e_vc_t s_vc;
static bool s_vc_ready;

static double clampd(double v, double lo, double hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

/* CIE L* (0..100) -> relative luminance (0..100). */
static double y_from_lstar(double lstar) {
    double ft = (lstar + 16.0) / 116.0;
    double ft3 = ft * ft * ft;
    return ft3 > 0.008856 ? ft3 * 100.0 : lstar / 903.3 * 100.0;
}

static double lerp(double a, double b, double t) {
    return a + (b - a) * t;
}

static void hct_init(void) {
    if (s_vc_ready)
        return;
    /* White point scaled to Y = 100. */
    static const double W[3] = {95.047, 100.0, 108.883};
    const double surround = 2.0;
    const double adapt = (200.0 / M3E_PI) * y_from_lstar(50.0) / 100.0;
    const double f = 0.8 + surround / 10.0;
    const double c =
        f >= 0.9 ? lerp(0.59, 0.69, (f - 0.9) * 10.0) : lerp(0.525, 0.59, (f - 0.8) * 10.0);
    const double d = f * (1.0 - (1.0 / 3.6) * exp((-adapt - 42.0) / 92.0));

    const double rW = 0.401288 * W[0] + 0.650173 * W[1] - 0.051461 * W[2];
    const double gW = -0.250268 * W[0] + 1.204414 * W[1] + 0.045854 * W[2];
    const double bW = -0.002079 * W[0] + 0.048952 * W[1] + 0.953127 * W[2];

    s_vc.dr = d * W[1] / rW + 1.0 - d;
    s_vc.dg = d * W[1] / gW + 1.0 - d;
    s_vc.db = d * W[1] / bW + 1.0 - d;

    const double k = 1.0 / (5.0 * adapt + 1.0);
    const double k4 = k * k * k * k;
    const double k4f = 1.0 - k4;
    s_vc.fl = k4 * adapt + 0.1 * k4f * k4f * cbrt(5.0 * adapt);
    s_vc.n = y_from_lstar(50.0) / W[1];
    s_vc.z = 1.48 + sqrt(s_vc.n);
    s_vc.nbb = 0.725 / pow(s_vc.n, 0.2);
    s_vc.ncb = s_vc.nbb;
    s_vc.nc = f;
    s_vc.c = c;

    /* Adapted white response and achromatic response A_w. */
    double rA = 0.0, gA = 0.0, bA = 0.0;
    {
        double rD = s_vc.dr * rW, gD = s_vc.dg * gW, bD = s_vc.db * bW;
        double xr = pow(s_vc.fl * fabs(rD) / 100.0, 0.42);
        double xg = pow(s_vc.fl * fabs(gD) / 100.0, 0.42);
        double xb = pow(s_vc.fl * fabs(bD) / 100.0, 0.42);
        rA = 400.0 * xr / (xr + 400.0) * (rD < 0.0 ? -1.0 : 1.0);
        gA = 400.0 * xg / (xg + 400.0) * (gD < 0.0 ? -1.0 : 1.0);
        bA = 400.0 * xb / (xb + 400.0) * (bD < 0.0 ? -1.0 : 1.0);
    }
    s_vc.aw = (2.0 * rA + gA + 0.05 * bA) * s_vc.nbb;
    s_vc_ready = true;
}

static double adapt_response(double v) {
    double x = pow(s_vc.fl * fabs(v) / 100.0, 0.42);
    double r = 400.0 * x / (x + 400.0);
    return v < 0.0 ? -r : r;
}

static double unadapt_response(double v) {
    double a = fabs(v);
    if (a >= 400.0)
        a = 399.999;
    double x = 400.0 * a / (400.0 - a);
    double r = (100.0 / s_vc.fl) * pow(x, 1.0 / 0.42);
    return v < 0.0 ? -r : r;
}

/* XYZ (0..100) -> CAM16 lightness J [0,100], chroma C, hue in degrees. */
static void cam16_forward(const double xyz[3], double *j_out, double *c_out, double *h_out) {
    double x = xyz[0], y = xyz[1], z = xyz[2];
    double rC = 0.401288 * x + 0.650173 * y - 0.051461 * z;
    double gC = -0.250268 * x + 1.204414 * y + 0.045854 * z;
    double bC = -0.002079 * x + 0.048952 * y + 0.953127 * z;

    double rA = adapt_response(s_vc.dr * rC);
    double gA = adapt_response(s_vc.dg * gC);
    double bA = adapt_response(s_vc.db * bC);

    double a = rA - 12.0 * gA / 11.0 + bA / 11.0;
    double b = (rA + gA - 2.0 * bA) / 9.0;
    double A = (2.0 * rA + gA + 0.05 * bA) * s_vc.nbb;

    double j = 0.0;
    if (s_vc.aw > 1e-9)
        j = 100.0 * pow(fmax(A / s_vc.aw, 0.0), s_vc.c * s_vc.z);
    if (!isfinite(j))
        j = 0.0;
    j = clampd(j, 0.0, 100.0);

    double h = atan2(b, a) * 180.0 / M3E_PI;
    if (h < 0.0)
        h += 360.0;

    double et = 0.25 * (cos(h * M3E_PI / 180.0 + 2.0) + 3.8);
    double denom = rA + gA + 21.0 * bA / 20.0;
    double chroma = 0.0;
    if (fabs(denom) > 1e-9) {
        double t = (50000.0 / 13.0) * s_vc.nc * s_vc.ncb * et * sqrt(a * a + b * b) / denom;
        if (t > 0.0) {
            chroma = pow(t, 0.9) * sqrt(j / 100.0) * pow(1.64 - pow(0.29, s_vc.n), 0.73);
        }
    }
    if (!isfinite(chroma))
        chroma = 0.0;

    if (j_out)
        *j_out = j;
    if (c_out)
        *c_out = fmax(chroma, 0.0);
    if (h_out)
        *h_out = h;
}

/* CAM16 (J, C, h) -> XYZ (0..100). Returns false on non-finite output. */
static bool cam16_inverse(double j, double chroma, double hue_deg, double xyz[3]) {
    if (!(j > 0.0)) {
        xyz[0] = xyz[1] = xyz[2] = 0.0;
        return true;
    }
    j = clampd(j, 0.0, 100.0);
    double alpha = chroma > 0.0 ? chroma / sqrt(j / 100.0) : 0.0;
    double t = 0.0;
    if (alpha > 0.0) {
        double base = pow(1.64 - pow(0.29, s_vc.n), 0.73);
        t = pow(alpha / base, 1.0 / 0.9);
    }
    double hr = hue_deg * M3E_PI / 180.0;
    double et = 0.25 * (cos(hr + 2.0) + 3.8);
    double A = s_vc.aw * pow(j / 100.0, 1.0 / (s_vc.c * s_vc.z));
    double p2 = A / s_vc.nbb;
    double k = (50000.0 / 13.0) * s_vc.nc * s_vc.ncb;

    /* Invert t = K*et*gamma / (p2 - 0.4783*gamma*cos(h) - 4.6957*gamma*sin(h)). */
    double den = k * et + t * (0.4782608695652174 * cos(hr) + 4.695652173913044 * sin(hr));
    double gamma = fabs(den) > 1e-9 ? t * p2 / den : 0.0;
    if (!isfinite(gamma))
        gamma = 0.0;
    double a = gamma * cos(hr);
    double b = gamma * sin(hr);

    double rA = (460.0 * p2 + 451.0 * a + 288.0 * b) / 1403.0;
    double gA = (460.0 * p2 - 891.0 * a - 261.0 * b) / 1403.0;
    double bA = (460.0 * p2 - 220.0 * a - 6300.0 * b) / 1403.0;

    double rC = unadapt_response(rA) / s_vc.dr;
    double gC = unadapt_response(gA) / s_vc.dg;
    double bC = unadapt_response(bA) / s_vc.db;

    xyz[0] = 1.86206786 * rC - 1.01125463 * gC + 0.14918677 * bC;
    xyz[1] = 0.38752654 * rC + 0.62144744 * gC - 0.00897398 * bC;
    xyz[2] = -0.01584150 * rC - 0.03412294 * gC + 1.04996444 * bC;
    return isfinite(xyz[0]) && isfinite(xyz[1]) && isfinite(xyz[2]);
}

void m3e__hct_seed(uint32_t seed_rgb, double *hue_deg, double *chroma) {
    hct_init();
    double xyz01[3];
    m3e__srgb_to_xyz01(seed_rgb, xyz01);
    double xyz[3] = {xyz01[0] * 100.0, xyz01[1] * 100.0, xyz01[2] * 100.0};
    double h = 0.0, c = 0.0;
    cam16_forward(xyz, NULL, &c, &h);
    if (hue_deg)
        *hue_deg = h;
    if (chroma)
        *chroma = c;
}

uint32_t m3e__hct_from(double tone, double chroma, double hue_deg) {
    hct_init();
    if (!isfinite(tone) || tone <= 0.0)
        return 0x000000;
    if (tone >= 100.0)
        return 0xFFFFFF;

    double y_target = y_from_lstar(tone) / 100.0;
    double c = isfinite(chroma) && chroma > 0.0 ? chroma : 0.0;
    double hue = isfinite(hue_deg) ? hue_deg : 0.0;

    for (int attempt = 0; attempt < 32; attempt++) {
        double lo = 0.0, hi = 100.0;
        double xyz[3] = {0.0, 0.0, 0.0};
        for (int it = 0; it < 24; it++) {
            double mid = 0.5 * (lo + hi);
            if (!cam16_inverse(mid, c, hue, xyz))
                break;
            if (xyz[1] / 100.0 < y_target)
                lo = mid;
            else
                hi = mid;
        }
        double xyz01[3] = {xyz[0] / 100.0, xyz[1] / 100.0, xyz[2] / 100.0};
        double lin[3];
        if (m3e__xyz01_to_linear(xyz01, lin)) {
            uint8_t r = (uint8_t)lround(m3e__linear_to_srgb(lin[0]) * 255.0);
            uint8_t g = (uint8_t)lround(m3e__linear_to_srgb(lin[1]) * 255.0);
            uint8_t b = (uint8_t)lround(m3e__linear_to_srgb(lin[2]) * 255.0);
            return m3e__rgb_u32(r, g, b);
        }
        c *= 0.90;
        if (c < 0.5)
            break;
    }

    uint8_t v = (uint8_t)lround(m3e__linear_to_srgb(y_target) * 255.0);
    return m3e__rgb_u32(v, v, v);
}

/*
 * Purpose: sRGB/linear/XYZ conversions, WCAG contrast, and colour blending helpers.
 * Ownership: stateless helpers shared by m3e_tokens and visualisation modules.
 * Thread/reentrancy: pure functions; safe from any single UI thread.
 * Allocation/lifetime: no allocation, no globals.
 * Related: m3e_tokens.c, m3e_viz_mesh.c
 */
#include "m3e_color.h"

#include <math.h>

#define M3E_EPS 1e-6

static double clamp01(double v) {
    if (v < 0.0)
        return 0.0;
    if (v > 1.0)
        return 1.0;
    return v;
}

static double srgb_to_linear(double c) {
    return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}

double m3e__linear_to_srgb(double c) {
    c = clamp01(c);
    return c <= 0.0031308 ? c * 12.92 : 1.055 * pow(c, 1.0 / 2.4) - 0.055;
}

uint32_t m3e__rgb_u32(uint8_t r, uint8_t g, uint8_t b) {
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
}

void m3e__rgb_split(uint32_t rgb, uint8_t *r, uint8_t *g, uint8_t *b) {
    if (r)
        *r = (uint8_t)(rgb >> 16);
    if (g)
        *g = (uint8_t)(rgb >> 8);
    if (b)
        *b = (uint8_t)rgb;
}

void m3e__srgb_to_xyz01(uint32_t rgb, double xyz[3]) {
    uint8_t r8, g8, b8;
    m3e__rgb_split(rgb, &r8, &g8, &b8);
    double r = srgb_to_linear(r8 / 255.0);
    double g = srgb_to_linear(g8 / 255.0);
    double b = srgb_to_linear(b8 / 255.0);
    xyz[0] = 0.4124564 * r + 0.3575761 * g + 0.1804375 * b;
    xyz[1] = 0.2126729 * r + 0.7151522 * g + 0.0721750 * b;
    xyz[2] = 0.0193339 * r + 0.1191920 * g + 0.9503041 * b;
}

bool m3e__xyz01_to_linear(const double xyz[3], double rgb[3]) {
    double r = 3.2404542 * xyz[0] - 1.5371385 * xyz[1] - 0.4985314 * xyz[2];
    double g = -0.9692660 * xyz[0] + 1.8760108 * xyz[1] + 0.0415560 * xyz[2];
    double b = 0.0556434 * xyz[0] - 0.2040259 * xyz[1] + 1.0572252 * xyz[2];
    bool inside = r >= -M3E_EPS && r <= 1.0 + M3E_EPS && g >= -M3E_EPS && g <= 1.0 + M3E_EPS &&
                  b >= -M3E_EPS && b <= 1.0 + M3E_EPS;
    rgb[0] = clamp01(r);
    rgb[1] = clamp01(g);
    rgb[2] = clamp01(b);
    return inside;
}

double m3e__luminance(uint32_t rgb) {
    double xyz[3];
    m3e__srgb_to_xyz01(rgb, xyz);
    return xyz[1];
}

double m3e__contrast(uint32_t fg, uint32_t bg) {
    double a = m3e__luminance(fg);
    double b = m3e__luminance(bg);
    if (a < b) {
        double t = a;
        a = b;
        b = t;
    }
    return (a + 0.05) / (b + 0.05);
}

uint32_t m3e__best_on(uint32_t bg) {
    double black = m3e__contrast(0x000000, bg);
    double white = m3e__contrast(0xFFFFFF, bg);
    return black >= white ? 0x000000 : 0xFFFFFF;
}

uint32_t m3e__ensure_contrast(uint32_t fg, uint32_t bg, double target) {
    if (m3e__contrast(fg, bg) >= target)
        return fg;
    uint32_t best = m3e__best_on(bg);
    return m3e__contrast(best, bg) >= target ? best : fg;
}

uint32_t m3e__blend(uint32_t a, uint32_t b, double t) {
    if (t < 0.0)
        t = 0.0;
    if (t > 1.0)
        t = 1.0;
    uint8_t ar, ag, ab, br, bg, bb;
    m3e__rgb_split(a, &ar, &ag, &ab);
    m3e__rgb_split(b, &br, &bg, &bb);
    uint8_t r = (uint8_t)(ar + (br - ar) * t);
    uint8_t g = (uint8_t)(ag + (bg - ag) * t);
    uint8_t bl = (uint8_t)(ab + (bb - ab) * t);
    return m3e__rgb_u32(r, g, bl);
}

#include "m3_dynamic_color_hct.h"
#include <math.h>

typedef struct {
    double channel[3];
} triple_t;

/* CAM16 scaled and discounted cone responses for Material's default viewing
 * conditions (D65, L* 50 background, average surround, no illuminant discount).
 * The matrices include the sRGB/XYZ conversion and CAM16 adaptation scales.
 */
static const double cone_from_rgb[3][3] = {
    {0.001200833568784504, 0.002389694492170889, 0.0002795742885861124},
    {0.0005891086651375999, 0.0029785502573438758, 0.0003270666104008398},
    {0.00010146692491640572, 0.0005364214359186694, 0.0032979401770712076},
};
static const double rgb_from_cone[3][3] = {
    {1373.2198709594231, -1100.4251190754821, -7.278681089101213},
    {-271.815969077903, 559.6580465940733, -32.46047482791194},
    {1.9622899599665666, -57.173814538844006, 308.7233197812385},
};
static const double y_from_rgb[] = {0.2126, 0.7152, 0.0722};
static const double degrees_per_radian = 57.29577951308232;
static const double full_turn = 6.283185307179586;
static const double achromatic_white = 29.980997194447337;
static const double brightness_induction = 1.0169191804458757;
static const double surround_times_z = 0.69 * 1.909169568483652;
static const double background_ratio = 0.18418651851244416;

static double dot(const double weights[3], triple_t value) {
    return weights[0] * value.channel[0] + weights[1] * value.channel[1] +
           weights[2] * value.channel[2];
}

static triple_t transform(const double matrix[3][3], triple_t value) {
    return (triple_t){{dot(matrix[0], value), dot(matrix[1], value), dot(matrix[2], value)}};
}

static double linearize(uint8_t channel) {
    const double srgb = channel / 255.0;
    return 100 * (srgb <= 0.040449936 ? srgb / 12.92 : pow((srgb + 0.055) / 1.055, 2.4));
}

static uint8_t encode(double channel) {
    const double linear = fmin(100, fmax(0, channel)) / 100;
    const double srgb =
        linear <= 0.0031308 ? 12.92 * linear : 1.055 * pow(linear, 1.0 / 2.4) - 0.055;
    return (uint8_t)lround(255 * srgb);
}

static lv_color_t encode_rgb(triple_t rgb) {
    return (lv_color_t){.red = encode(rgb.channel[0]),
                        .green = encode(rgb.channel[1]),
                        .blue = encode(rgb.channel[2])};
}

static double wrap(double angle, double turn) {
    const double remainder = fmod(angle, turn);
    return remainder < 0 ? remainder + turn : remainder;
}

static triple_t adapted_response(triple_t rgb) {
    triple_t response = transform(cone_from_rgb, rgb);
    for (unsigned i = 0; i < 3; ++i) {
        const double magnitude = pow(fabs(response.channel[i]), 0.42);
        response.channel[i] = copysign(400 * magnitude / (magnitude + 27.13), response.channel[i]);
    }
    return response;
}

static double opponent_a(triple_t response) {
    return (11 * response.channel[0] - 12 * response.channel[1] + response.channel[2]) / 11;
}

static double opponent_b(triple_t response) {
    return (response.channel[0] + response.channel[1] - 2 * response.channel[2]) / 9;
}

static double hue_of(triple_t rgb) {
    const triple_t response = adapted_response(rgb);
    return atan2(opponent_b(response), opponent_a(response));
}

static double hue_eccentricity(double hue) {
    return 0.25 * (cos(hue + 2) + 3.8) * (50000.0 / 13) * brightness_induction;
}

static double chroma_scale(void) {
    return pow(1.64 - pow(0.29, background_ratio), 0.73);
}

m3_hct_palette_t m3_hct_palette_from_seed(lv_color_t seed) {
    const triple_t rgb = {{linearize(seed.red), linearize(seed.green), linearize(seed.blue)}};
    const triple_t response = adapted_response(rgb);
    const double r = response.channel[0], g = response.channel[1], b = response.channel[2];
    const double a = opponent_a(response), yellow = opponent_b(response);
    const double hue = atan2(yellow, a);
    const double ac = (2 * r + g + 0.05 * b) * brightness_induction;
    const double root_j = pow(ac / achromatic_white, surround_times_z / 2);
    const double t = hue_eccentricity(hue) * hypot(a, yellow) / (r + g + 1.05 * b + 0.305);
    return (m3_hct_palette_t){wrap(hue * degrees_per_radian, 360),
                              pow(t, 0.9) * chroma_scale() * root_j};
}

static bool in_gamut(triple_t rgb) {
    for (unsigned i = 0; i < 3; ++i) {
        if (!(rgb.channel[i] >= -0.000001 && rgb.channel[i] <= 100.000001))
            return false;
    }
    return true;
}

static triple_t rgb_from_j(double hue, double t_scale, double j) {
    const double t = pow(t_scale / sqrt(j / 100), 1.0 / 0.9);
    const double ac = achromatic_white * pow(j / 100, 1 / surround_times_z);
    const double p2 = ac / brightness_induction;
    const double sin_h = sin(hue), cos_h = cos(hue);
    const double gamma =
        23 * (p2 + 0.305) / (23 * hue_eccentricity(hue) / t + 11 * cos_h + 108 * sin_h);
    const double a = gamma * cos_h, b = gamma * sin_h;
    triple_t response = {{
        (460 * p2 + 451 * a + 288 * b) / 1403,
        (460 * p2 - 891 * a - 261 * b) / 1403,
        (460 * p2 - 220 * a - 6300 * b) / 1403,
    }};
    for (unsigned i = 0; i < 3; ++i) {
        const double magnitude = fabs(response.channel[i]);
        if (magnitude >= 400)
            return (triple_t){{NAN, NAN, NAN}};
        response.channel[i] =
            copysign(pow(27.13 * magnitude / (400 - magnitude), 1.0 / 0.42), response.channel[i]);
    }
    return transform(rgb_from_cone, response);
}

static bool solve_chroma(double hue, double chroma, double y, triple_t *rgb) {
    /* CAM16 J is lightness. Move J until the inverse has the requested XYZ Y. */
    double j = 11 * sqrt(y);
    const double t_scale = chroma / chroma_scale();
    for (unsigned i = 0; i < 8; ++i) {
        *rgb = rgb_from_j(hue, t_scale, j);
        const double current_y = dot(y_from_rgb, *rgb);
        if (!isfinite(current_y) || current_y <= 0)
            return false;
        if (fabs(current_y - y) < 0.000001)
            return in_gamut(*rgb);
        /* Newton step with dY/dJ approximated as 2Y/J. */
        j -= (current_y - y) * j / (2 * current_y);
        if (j <= 0)
            return false;
    }
    return fabs(dot(y_from_rgb, *rgb) - y) < 0.0001 && in_gamut(*rgb);
}

static bool hue_between(double start, double hue, double end) {
    return wrap(hue - start, full_turn) < wrap(end - start, full_turn);
}

static triple_t gamut_boundary(double hue, double y) {
    /* Intersect the constant-Y plane with the twelve sRGB cube edges.
     * The two vertices bracketing the hue form the rim segment to bisect.
     */
    triple_t left = {{y, y, y}}, right = left;
    double left_hue = 0, right_hue = 0;
    bool found_vertex = false, bracketed = false;
    for (unsigned axis = 0; axis < 3; ++axis) {
        const unsigned next = (axis + 1) % 3, last = (axis + 2) % 3;
        for (unsigned edge = 0; edge < 4; ++edge) {
            triple_t vertex;
            vertex.channel[next] = edge % 2 == 0 ? 0 : 100;
            vertex.channel[last] = edge < 2 ? 0 : 100;
            vertex.channel[axis] = (y - y_from_rgb[next] * vertex.channel[next] -
                                    y_from_rgb[last] * vertex.channel[last]) /
                                   y_from_rgb[axis];
            if (vertex.channel[axis] < 0 || vertex.channel[axis] > 100)
                continue;
            const double vertex_hue = hue_of(vertex);
            if (!found_vertex) {
                left = right = vertex;
                left_hue = right_hue = vertex_hue;
                found_vertex = true;
            } else if (vertex_hue != left_hue &&
                       (!bracketed || hue_between(left_hue, vertex_hue, right_hue))) {
                bracketed = true;
                if (hue_between(left_hue, hue, vertex_hue)) {
                    right = vertex;
                    right_hue = vertex_hue;
                } else {
                    left = vertex;
                    left_hue = vertex_hue;
                }
            }
        }
    }
    triple_t mid = left;
    for (unsigned step = 0; step < 32; ++step) {
        for (unsigned axis = 0; axis < 3; ++axis)
            mid.channel[axis] = (left.channel[axis] + right.channel[axis]) / 2;
        const double mid_hue = hue_of(mid);
        if (hue_between(left_hue, hue, mid_hue)) {
            right = mid;
        } else {
            left = mid;
            left_hue = mid_hue;
        }
    }
    return mid;
}

lv_color_t m3_hct_palette_tone(m3_hct_palette_t palette, double tone) {
    tone = isfinite(tone) ? fmin(100, fmax(0, tone)) : 0;
    const double fy = (tone + 16) / 116;
    const double y = 100 * (tone > 8 ? fy * fy * fy : tone / (24389.0 / 27));
    if (tone < 0.0001 || tone > 99.9999 || !isfinite(palette.hue) || !isfinite(palette.chroma) ||
        palette.chroma <= 0)
        return encode_rgb((triple_t){{y, y, y}});

    const double hue = wrap(palette.hue, 360) / degrees_per_radian;
    triple_t rgb;
    if (!solve_chroma(hue, palette.chroma, y, &rgb))
        rgb = gamut_boundary(hue, y);
    return encode_rgb(rgb);
}

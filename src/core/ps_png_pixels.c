/*
 * Purpose: Filters decoded PNG scanlines into RGB565A8 tiles with area averaging.
 * Ownership: Operates on caller-owned sink, scratch, and output buffers.
 * Threading: One sink per inflate stream; no mutable global state.
 * Lifetime: No heap; all state lives in the sink and its scratch storage.
 * Related: core/ps_png_decode_internal.h, core/ps_png_decode.h.
 */
#include "core/ps_png_decode_internal.h"

#include <string.h>

#if PS_TIER_ID >= 2

static uint16_t read_u16(const uint8_t *data) {
    return (uint16_t)(((uint16_t)data[0] << 8) | (uint16_t)data[1]);
}

static uint8_t paeth(uint8_t left, uint8_t up, uint8_t upper_left) {
    int p = (int)left + (int)up - (int)upper_left;
    int pa = p > (int)left ? p - (int)left : (int)left - p;
    int pb = p > (int)up ? p - (int)up : (int)up - p;
    int pc = p > (int)upper_left ? p - (int)upper_left : (int)upper_left - p;
    if (pa <= pb && pa <= pc) {
        return left;
    }
    return pb <= pc ? up : upper_left;
}

static uint16_t pack_rgb565(uint32_t red, uint32_t green, uint32_t blue) {
    return (uint16_t)(((red >> 3) << 11) | ((green >> 2) << 5) | (blue >> 3));
}

static bool decode_pixel(const ps_png_sink *sink, const uint8_t *row, size_t x, uint32_t *red,
                         uint32_t *green, uint32_t *blue, uint32_t *alpha) {
    const ps_png_scratch *scratch = sink->scratch;
    const uint8_t *pixel = row + x * sink->channels;
    uint32_t r = 0;
    uint32_t g = 0;
    uint32_t b = 0;
    uint32_t a = 255;
    if (sink->color_type == 0) {
        r = g = b = pixel[0];
        if (scratch->trns_length == 2 && r == read_u16(scratch->trns)) {
            a = 0;
        }
    } else if (sink->color_type == 2) {
        r = pixel[0];
        g = pixel[1];
        b = pixel[2];
        if (scratch->trns_length == 6 && r == read_u16(scratch->trns) &&
            g == read_u16(scratch->trns + 2) && b == read_u16(scratch->trns + 4)) {
            a = 0;
        }
    } else if (sink->color_type == 3) {
        uint32_t index = pixel[0];
        if (index >= scratch->palette_entries) {
            return false;
        }
        r = scratch->palette[index * 3u];
        g = scratch->palette[index * 3u + 1u];
        b = scratch->palette[index * 3u + 2u];
        if (index < scratch->trns_length) {
            a = scratch->trns[index];
        }
    } else if (sink->color_type == 4) {
        r = g = b = pixel[0];
        a = pixel[1];
    } else {
        r = pixel[0];
        g = pixel[1];
        b = pixel[2];
        a = pixel[3];
    }
    *red = r;
    *green = g;
    *blue = b;
    *alpha = a;
    return true;
}

static bool build_horizontal(ps_png_sink *sink, const uint8_t *row) {
    ps_png_scratch *scratch = sink->scratch;
    size_t source_width = sink->source_width;
    size_t width = sink->width;
    size_t x;
    for (x = 0; x < width; x++) {
        size_t x0 = x * source_width;
        size_t x1 = (x + 1u) * source_width;
        size_t first = x0 / width;
        size_t last = (x1 - 1u) / width;
        uint32_t sum_r = 0;
        uint32_t sum_g = 0;
        uint32_t sum_b = 0;
        uint32_t sum_a = 0;
        size_t i;
        if (last >= source_width) {
            last = source_width - 1u;
        }
        for (i = first; i <= last; i++) {
            size_t s0 = i * width;
            size_t s1 = (i + 1u) * width;
            size_t start = x0 > s0 ? x0 : s0;
            size_t end = x1 < s1 ? x1 : s1;
            uint32_t weight;
            uint32_t r;
            uint32_t g;
            uint32_t b;
            uint32_t a;
            if (end <= start) {
                continue;
            }
            weight = (uint32_t)(end - start);
            if (!decode_pixel(sink, row, i, &r, &g, &b, &a)) {
                sink->ok = false;
                return false;
            }
            sum_r += weight * r * a;
            sum_g += weight * g * a;
            sum_b += weight * b * a;
            sum_a += weight * a;
        }
        scratch->h_r[x] = sum_r;
        scratch->h_g[x] = sum_g;
        scratch->h_b[x] = sum_b;
        scratch->h_a[x] = sum_a;
    }
    return true;
}

static void finalize_row(ps_png_sink *sink, size_t dest_row) {
    ps_png_scratch *scratch = sink->scratch;
    uint8_t *rgb = sink->pixels;
    uint8_t *alpha = rgb + (size_t)sink->width * sink->height * 2u;
    uint32_t total = (uint32_t)sink->source_width * sink->source_height;
    size_t x;
    for (x = 0; x < sink->width; x++) {
        uint32_t alpha_sum = scratch->acc_a[x];
        uint32_t alpha_out = (uint32_t)(((uint64_t)alpha_sum + total / 2u) / (uint64_t)total);
        uint16_t value = 0;
        size_t index = dest_row * sink->width + x;
        if (alpha_sum > 0) {
            uint32_t r = (uint32_t)((scratch->acc_r[x] + alpha_sum / 2u) / (uint64_t)alpha_sum);
            uint32_t g = (uint32_t)((scratch->acc_g[x] + alpha_sum / 2u) / (uint64_t)alpha_sum);
            uint32_t b = (uint32_t)((scratch->acc_b[x] + alpha_sum / 2u) / (uint64_t)alpha_sum);
            value = pack_rgb565(r, g, b);
        }
        rgb[index * 2u] = (uint8_t)(value & 0xFFu);
        rgb[index * 2u + 1u] = (uint8_t)(value >> 8);
        alpha[index] = (uint8_t)alpha_out;
    }
}

static bool process_row(ps_png_sink *sink, const uint8_t *row) {
    ps_png_scratch *scratch = sink->scratch;
    size_t dest_height = sink->height;
    size_t source_height = sink->source_height;
    size_t row_index = sink->row;
    size_t j_start;
    size_t j_end;
    size_t j;
    if (!build_horizontal(sink, row)) {
        return false;
    }
    j_start = (row_index * dest_height) / source_height;
    j_end = (((row_index + 1u) * dest_height) - 1u) / source_height;
    if (j_start >= dest_height) {
        j_start = dest_height - 1u;
    }
    if (j_end >= dest_height) {
        j_end = dest_height - 1u;
    }
    for (j = j_start; j <= j_end; j++) {
        size_t y0 = row_index * dest_height;
        size_t y1 = (row_index + 1u) * dest_height;
        size_t d0 = j * source_height;
        size_t d1 = (j + 1u) * source_height;
        size_t start = y0 > d0 ? y0 : d0;
        size_t end = y1 < d1 ? y1 : d1;
        uint32_t weight;
        size_t last;
        size_t x;
        if (sink->acc_row != (int16_t)j) {
            if (sink->acc_row != -1) {
                sink->ok = false;
                return false;
            }
            memset(scratch->acc_r, 0, sizeof(scratch->acc_r));
            memset(scratch->acc_g, 0, sizeof(scratch->acc_g));
            memset(scratch->acc_b, 0, sizeof(scratch->acc_b));
            memset(scratch->acc_a, 0, sizeof(scratch->acc_a));
            sink->acc_row = (int16_t)j;
        }
        if (end <= start) {
            sink->ok = false;
            return false;
        }
        weight = (uint32_t)(end - start);
        for (x = 0; x < sink->width; x++) {
            scratch->acc_r[x] += (uint64_t)scratch->h_r[x] * weight;
            scratch->acc_g[x] += (uint64_t)scratch->h_g[x] * weight;
            scratch->acc_b[x] += (uint64_t)scratch->h_b[x] * weight;
            scratch->acc_a[x] += scratch->h_a[x] * weight;
        }
        last = (((j + 1u) * source_height) - 1u) / dest_height;
        if (last >= source_height) {
            last = source_height - 1u;
        }
        if (row_index >= last) {
            finalize_row(sink, j);
            sink->acc_row = -1;
        }
    }
    return true;
}

static void finish_row(ps_png_sink *sink) {
    uint8_t *current = sink->scratch->rows[sink->row & 1u];
    uint8_t *previous = sink->scratch->rows[(sink->row - 1u) & 1u];
    uint8_t filter = current[0];
    uint8_t *pixels = current + 1;
    size_t index;
    if (sink->row == 0) {
        memset(previous, 0, sink->stride + 1u);
    }
    for (index = 0; index < sink->stride; index++) {
        uint8_t left = index >= sink->channels ? pixels[index - sink->channels] : 0;
        uint8_t up = previous[index + 1u];
        uint8_t upper_left = index >= sink->channels ? previous[index + 1u - sink->channels] : 0;
        if (filter == 1) {
            pixels[index] = (uint8_t)(pixels[index] + left);
        } else if (filter == 2) {
            pixels[index] = (uint8_t)(pixels[index] + up);
        } else if (filter == 3) {
            pixels[index] = (uint8_t)(pixels[index] + ((unsigned)left + up) / 2u);
        } else if (filter == 4) {
            pixels[index] = (uint8_t)(pixels[index] + paeth(left, up, upper_left));
        } else if (filter != 0) {
            sink->ok = false;
            return;
        }
    }
    if (!process_row(sink, pixels)) {
        sink->ok = false;
    }
}

bool ps_png_row_sink(void *context, const uint8_t *data, size_t length) {
    ps_png_sink *sink = (ps_png_sink *)context;
    size_t index;
    size_t need = sink->stride + 1u;
    if (sink == NULL || !sink->ok || sink->row >= sink->source_height ||
        length > need - sink->fill) {
        if (sink != NULL) {
            sink->ok = false;
        }
        return false;
    }
    for (index = 0; index < length; index++) {
        sink->scratch->rows[sink->row & 1u][sink->fill++] = data[index];
        if (sink->fill == need) {
            finish_row(sink);
            if (!sink->ok) {
                return false;
            }
            sink->fill = 0;
            sink->row++;
        }
    }
    return true;
}

#endif

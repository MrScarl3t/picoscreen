/*
 * Purpose: Decodes strict 8-bit PNG thumbnails (gray/RGB/alpha) into RGB565.
 * Ownership: Caller owns input, output, and reusable scratch storage.
 * Threading: One scratch per thread; no mutable globals in the decoder.
 * Lifetime: No heap; row, inflate, and compressed buffers live in scratch.
 * Related: core/ps_png_decode.h, core/ps_inflate.h, core/ps_thumb_cache.c.
 */
#include "core/ps_png_decode.h"

#include <string.h>

#if PS_TIER_ID >= 2

static uint32_t read_u32(const uint8_t *data) {
    return ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) | ((uint32_t)data[2] << 8) |
           (uint32_t)data[3];
}

static uint32_t crc32_bytes(uint32_t crc, const uint8_t *data, size_t length) {
    size_t index;
    crc = ~crc;
    for (index = 0; index < length; index++) {
        unsigned bit;
        crc ^= data[index];
        for (bit = 0; bit < 8; bit++) {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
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

static uint16_t to_rgb565(uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha) {
    uint16_t r = (uint16_t)(((uint32_t)red * alpha / 255u) >> 3);
    uint16_t g = (uint16_t)(((uint32_t)green * alpha / 255u) >> 2);
    uint16_t b = (uint16_t)(((uint32_t)blue * alpha / 255u) >> 3);
    return (uint16_t)((r << 11) | (g << 5) | b);
}

typedef struct png_sink {
    ps_png_scratch *scratch;
    uint16_t *pixels;
    uint16_t width;
    uint16_t height;
    uint16_t source_width;
    uint16_t source_height;
    uint8_t channels;
    size_t stride;
    size_t fill;
    size_t row;
    bool ok;
} png_sink;

static void finish_row(png_sink *sink) {
    uint8_t *current = sink->scratch->rows[sink->row & 1u];
    uint8_t *previous = sink->scratch->rows[(sink->row - 1u) & 1u];
    uint8_t filter = current[0];
    uint8_t *pixels = current + 1;
    size_t index;
    size_t x;
    size_t y;
    size_t y_end;
    if (sink->row == 0) {
        memset(previous, 0, sink->stride + 1);
    }
    for (index = 0; index < sink->stride; index++) {
        uint8_t left = index >= sink->channels ? pixels[index - sink->channels] : 0;
        uint8_t up = previous[index + 1];
        uint8_t upper_left = index >= sink->channels ? previous[index + 1 - sink->channels] : 0;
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
    y = sink->row * (size_t)sink->height / sink->source_height;
    y_end = (sink->row + 1u) * (size_t)sink->height / sink->source_height;
    if (y_end <= y) {
        y_end = y + 1;
    }
    if (y_end > sink->height) {
        y_end = sink->height;
    }
    for (; y < y_end; y++) {
        for (x = 0; x < sink->width; x++) {
            size_t source_x = x * (size_t)sink->source_width / sink->width;
            const uint8_t *pixel = pixels + source_x * sink->channels;
            uint8_t red;
            uint8_t green;
            uint8_t blue;
            uint8_t alpha = 255;
            if (sink->channels == 1 || sink->channels == 2) {
                red = green = blue = pixel[0];
                if (sink->channels == 2) {
                    alpha = pixel[1];
                }
            } else {
                red = pixel[0];
                green = pixel[1];
                blue = pixel[2];
                if (sink->channels == 4) {
                    alpha = pixel[3];
                }
            }
            sink->pixels[y * sink->width + x] = to_rgb565(red, green, blue, alpha);
        }
    }
}

static bool row_sink(void *context, const uint8_t *data, size_t length) {
    png_sink *sink = (png_sink *)context;
    size_t index;
    size_t need = sink->stride + 1;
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

ps_err_t ps_png_decode_rgb565(const uint8_t *png, size_t length, uint16_t *pixels, uint16_t width,
                              uint16_t height, ps_png_scratch *scratch) {
    static const uint8_t SIGNATURE[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    png_sink sink;
    size_t position = 8;
    size_t compressed_length = 0;
    uint16_t source_width = 0;
    uint16_t source_height = 0;
    uint8_t channels = 0;
    bool seen_header = false;
    bool seen_data = false;
    bool data_closed = false;
    bool seen_end = false;
    if (png == NULL || pixels == NULL || scratch == NULL || width == 0 || width > PS_THUMB_TILE ||
        height == 0 || height > PS_THUMB_TILE || length < 8 ||
        memcmp(png, SIGNATURE, sizeof(SIGNATURE)) != 0) {
        return PS_ERR_INVALID;
    }
    memset(pixels, 0, (size_t)width * height * sizeof(*pixels));
    while (position + 12 <= length) {
        uint32_t chunk_length = read_u32(png + position);
        const uint8_t *type = png + position + 4;
        const uint8_t *data = png + position + 8;
        uint32_t expected_crc;
        if (chunk_length > length - position - 12) {
            return PS_ERR_PROTOCOL;
        }
        expected_crc = read_u32(data + chunk_length);
        if (crc32_bytes(0, type, (size_t)chunk_length + 4) != expected_crc) {
            return PS_ERR_PROTOCOL;
        }
        if (!seen_header && memcmp(type, "IHDR", 4) != 0) {
            return PS_ERR_PROTOCOL;
        }
        if (memcmp(type, "IHDR", 4) == 0) {
            unsigned color_type;
            if (seen_header || chunk_length != 13) {
                return PS_ERR_PROTOCOL;
            }
            source_width = (uint16_t)read_u32(data);
            source_height = (uint16_t)read_u32(data + 4);
            color_type = data[9];
            if (read_u32(data) > PS_PNG_SRC_MAX || read_u32(data + 4) > PS_PNG_SRC_MAX ||
                data[8] != 8 || data[10] != 0 || data[11] != 0 || data[12] != 0 ||
                source_width == 0 || source_height == 0) {
                return PS_ERR_TOO_LARGE;
            }
            if (color_type == 0) {
                channels = 1;
            } else if (color_type == 2) {
                channels = 3;
            } else if (color_type == 4) {
                channels = 2;
            } else if (color_type == 6) {
                channels = 4;
            } else {
                return PS_ERR_UNSUPPORTED;
            }
            seen_header = true;
        } else if (memcmp(type, "IDAT", 4) == 0) {
            if (!seen_header || data_closed) {
                return PS_ERR_PROTOCOL;
            }
            if (compressed_length + chunk_length > PS_PNG_COMPRESSED_MAX) {
                return PS_ERR_TOO_LARGE;
            }
            memcpy(scratch->compressed + compressed_length, data, chunk_length);
            compressed_length += chunk_length;
            seen_data = true;
        } else if (memcmp(type, "IEND", 4) == 0) {
            if (!seen_data || chunk_length != 0) {
                return PS_ERR_PROTOCOL;
            }
            seen_end = true;
            break;
        } else if ((type[0] & 0x20u) == 0) {
            return PS_ERR_UNSUPPORTED;
        } else {
            if (seen_data) {
                data_closed = true;
            }
        }
        position += (size_t)chunk_length + 12;
    }
    if (!seen_header || !seen_data || !seen_end || channels == 0) {
        return PS_ERR_PROTOCOL;
    }
    memset(&sink, 0, sizeof(sink));
    sink.scratch = scratch;
    sink.pixels = pixels;
    sink.width = width;
    sink.height = height;
    sink.source_width = source_width;
    sink.source_height = source_height;
    sink.channels = channels;
    sink.stride = (size_t)source_width * channels;
    sink.ok = true;
    {
        size_t output_length = 0;
        ps_err_t error = ps_inflate_zlib(scratch->compressed, compressed_length, &scratch->inflate,
                                         row_sink, &sink, &output_length);
        if (error != PS_OK || !sink.ok || output_length != (sink.stride + 1) * source_height) {
            return PS_ERR_PROTOCOL;
        }
    }
    return PS_OK;
}

#else

ps_err_t ps_png_decode_rgb565(const uint8_t *png, size_t length, uint16_t *pixels, uint16_t width,
                              uint16_t height, ps_png_scratch *scratch) {
    (void)png;
    (void)length;
    (void)pixels;
    (void)width;
    (void)height;
    (void)scratch;
    return PS_ERR_UNSUPPORTED;
}

#endif

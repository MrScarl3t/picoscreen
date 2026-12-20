/*
 * Purpose: Parses PNG chunks and decodes strict 8-bit thumbnails into RGB565A8.
 * Ownership: Caller owns input, output, and reusable scratch storage.
 * Threading: One scratch per thread; no mutable globals in the decoder.
 * Lifetime: No heap; row, inflate, and compressed buffers live in scratch.
 * Related: core/ps_png_decode_internal.h, core/ps_png_pixels.c, core/ps_png_decode.h.
 */
#include "core/ps_png_decode_internal.h"

#include <string.h>

#if PS_TIER_ID >= 2

static uint32_t read_u32(const uint8_t *data) {
    return ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) | ((uint32_t)data[2] << 8) |
           (uint32_t)data[3];
}

static uint32_t crc32_bytes(uint32_t crc, const uint8_t *data, size_t length) {
    static const uint32_t table[16] = {0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu,
                                       0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
                                       0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
                                       0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};
    size_t index;
    crc = ~crc;
    for (index = 0; index < length; index++) {
        crc ^= data[index];
        crc = (crc >> 4) ^ table[crc & 0xFu];
        crc = (crc >> 4) ^ table[crc & 0xFu];
    }
    return ~crc;
}

ps_err_t ps_png_decode_rgb565a8(const uint8_t *png, size_t length, uint8_t *pixels, uint16_t width,
                                uint16_t height, ps_png_scratch *scratch) {
    static const uint8_t SIGNATURE[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    ps_png_sink sink;
    size_t position = 8;
    size_t compressed_length = 0;
    uint16_t source_width = 0;
    uint16_t source_height = 0;
    uint8_t color_type = 0;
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
    memset(pixels, 0, (size_t)width * height * 3u);
    scratch->palette_entries = 0;
    scratch->trns_length = 0;
    scratch->seen_plte = false;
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
            if (color_type == 0 || color_type == 3) {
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
        } else if (memcmp(type, "PLTE", 4) == 0) {
            if (!seen_header || seen_data || scratch->seen_plte || chunk_length == 0 ||
                chunk_length > sizeof(scratch->palette) || (chunk_length % 3u) != 0) {
                return PS_ERR_PROTOCOL;
            }
            memcpy(scratch->palette, data, chunk_length);
            scratch->palette_entries = (uint16_t)(chunk_length / 3u);
            scratch->seen_plte = true;
        } else if (memcmp(type, "tRNS", 4) == 0) {
            if (!seen_header || seen_data) {
                return PS_ERR_PROTOCOL;
            }
            if ((color_type == 0 && chunk_length != 2) || (color_type == 2 && chunk_length != 6) ||
                (color_type == 3 && (!scratch->seen_plte || chunk_length == 0 ||
                                     chunk_length > scratch->palette_entries)) ||
                (color_type != 0 && color_type != 2 && color_type != 3)) {
                return PS_ERR_PROTOCOL;
            }
            memcpy(scratch->trns, data, chunk_length);
            scratch->trns_length = (uint16_t)chunk_length;
        } else if (memcmp(type, "IDAT", 4) == 0) {
            if (!seen_header || data_closed) {
                return PS_ERR_PROTOCOL;
            }
            if (color_type == 3 && (!scratch->seen_plte || scratch->palette_entries == 0)) {
                return PS_ERR_PROTOCOL;
            }
            if (chunk_length > PS_PNG_COMPRESSED_MAX - compressed_length) {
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
        position += (size_t)chunk_length + 12u;
    }
    if (!seen_header || !seen_data || !seen_end || channels == 0 ||
        (color_type == 3 && (!scratch->seen_plte || scratch->palette_entries == 0))) {
        return PS_ERR_PROTOCOL;
    }
    memset(&sink, 0, sizeof(sink));
    sink.scratch = scratch;
    sink.pixels = pixels;
    sink.width = width;
    sink.height = height;
    sink.source_width = source_width;
    sink.source_height = source_height;
    sink.color_type = color_type;
    sink.channels = channels;
    sink.stride = (size_t)source_width * channels;
    sink.acc_row = -1;
    sink.ok = true;
    {
        size_t output_length = 0;
        ps_err_t error = ps_inflate_zlib(scratch->compressed, compressed_length, &scratch->inflate,
                                         ps_png_row_sink, &sink, &output_length);
        if (error != PS_OK || !sink.ok || sink.acc_row != -1 ||
            output_length != (sink.stride + 1u) * source_height) {
            return PS_ERR_PROTOCOL;
        }
    }
    return PS_OK;
}

#else

ps_err_t ps_png_decode_rgb565a8(const uint8_t *png, size_t length, uint8_t *pixels, uint16_t width,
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

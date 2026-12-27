/*
 * Purpose: streams RGB565 frames as PNG using stored-deflate blocks (no zlib).
 * Ownership: caller owns the output path and pixel buffer; no module state.
 * Threading/reentrancy: no mutable globals; safe for one file per call.
 * Allocation/lifetime: one <= 65535-byte block buffer freed before return.
 * Related: ui/ps_ui_png.h, sim/ps_sim_display.c
 */
#include "ui/ps_ui_png.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PS_PNG_BLOCK_MAX 65535u

static uint32_t ps_png_crc32_update(uint32_t crc, const uint8_t *data, size_t len) {
    static const uint32_t table[16] = {0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu,
                                       0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
                                       0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
                                       0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};
    crc = ~crc;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        crc = (crc >> 4) ^ table[crc & 0xFu];
        crc = (crc >> 4) ^ table[crc & 0xFu];
    }
    return ~crc;
}

static void ps_png_put_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static int ps_png_write_chunk(FILE *f, const char type[4], const uint8_t *data, uint32_t len) {
    uint8_t buf[4];
    ps_png_put_u32(buf, len);
    if (fwrite(buf, 1, 4, f) != 4)
        return -1;
    if (fwrite(type, 1, 4, f) != 4)
        return -1;
    if (len && fwrite(data, 1, len, f) != len)
        return -1;
    uint32_t crc = ps_png_crc32_update(0, (const uint8_t *)type, 4);
    if (len)
        crc = ps_png_crc32_update(crc, data, len);
    ps_png_put_u32(buf, crc);
    return fwrite(buf, 1, 4, f) == 4 ? 0 : -1;
}

static void ps_png_adler32_update(uint32_t *a, uint32_t *b, const uint8_t *data, size_t len) {
    uint32_t s1 = *a;
    uint32_t s2 = *b;
    size_t i = 0;
    while (i < len) {
        size_t chunk = len - i < 5552u ? len - i : 5552u;
        size_t end = i + chunk;
        for (; i < end; i++) {
            s1 += data[i];
            s2 += s1;
        }
        s1 %= 65521u;
        s2 %= 65521u;
    }
    *a = s1;
    *b = s2;
}

typedef struct ps_png_stream {
    FILE *file;
    uint32_t crc;
    uint32_t adler_a;
    uint32_t adler_b;
    uint64_t raw_remaining;
    uint8_t *block;
    size_t block_len;
    size_t block_cap;
    int rc;
} ps_png_stream;

static void ps_png_stream_write(ps_png_stream *s, const uint8_t *data, size_t len) {
    if (s->rc != 0 || len == 0)
        return;
    s->crc = ps_png_crc32_update(s->crc, data, len);
    if (fwrite(data, 1, len, s->file) != len)
        s->rc = -1;
}

static void ps_png_stream_flush(ps_png_stream *s) {
    uint8_t header[5];
    uint16_t n = (uint16_t)s->block_len;
    uint16_t nlen = (uint16_t)~n;
    if (s->rc != 0 || s->block_len == 0)
        return;
    header[0] = (uint8_t)(s->raw_remaining == 0 ? 1u : 0u);
    header[1] = (uint8_t)(n & 0xFFu);
    header[2] = (uint8_t)(n >> 8);
    header[3] = (uint8_t)(nlen & 0xFFu);
    header[4] = (uint8_t)(nlen >> 8);
    ps_png_stream_write(s, header, sizeof(header));
    ps_png_adler32_update(&s->adler_a, &s->adler_b, s->block, s->block_len);
    ps_png_stream_write(s, s->block, s->block_len);
    s->block_len = 0;
}

static void ps_png_stream_push(ps_png_stream *s, uint8_t byte) {
    if (s->rc != 0)
        return;
    s->block[s->block_len++] = byte;
    s->raw_remaining--;
    if (s->block_len == s->block_cap || s->raw_remaining == 0)
        ps_png_stream_flush(s);
}

int ps_ui_png_write_rgb565(const char *path, const uint16_t *pixels, int32_t width,
                           int32_t height) {
    if (!path || !pixels || width <= 0 || height <= 0)
        return -1;
    /* Reject dimensions whose raster or IDAT lengths would overflow. */
    const uint64_t limit = 0xE0000000ULL;
    uint64_t raw64 = ((uint64_t)width * 3u + 1u) * (uint64_t)height;
    uint64_t z64 = 2u + ((raw64 + PS_PNG_BLOCK_MAX - 1u) / PS_PNG_BLOCK_MAX) * 5u + raw64 + 4u;
    if (raw64 == 0 || raw64 > limit || z64 > limit || z64 > 0xFFFFFFFFULL)
        return -1;
    size_t block_cap = raw64 < PS_PNG_BLOCK_MAX ? (size_t)raw64 : PS_PNG_BLOCK_MAX;
    uint8_t *block = malloc(block_cap);
    if (!block)
        return -1;

    FILE *f = fopen(path, "wb");
    if (!f) {
        free(block);
        return -1;
    }
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    int rc = fwrite(sig, 1, sizeof(sig), f) == sizeof(sig) ? 0 : -1;
    uint8_t ihdr[13];
    ps_png_put_u32(ihdr, (uint32_t)width);
    ps_png_put_u32(ihdr + 4, (uint32_t)height);
    ihdr[8] = 8;
    ihdr[9] = 2;
    ihdr[10] = 0;
    ihdr[11] = 0;
    ihdr[12] = 0;
    if (rc == 0)
        rc = ps_png_write_chunk(f, "IHDR", ihdr, sizeof(ihdr));
    if (rc == 0) {
        uint8_t len_buf[4];
        static const uint8_t idat_type[4] = {'I', 'D', 'A', 'T'};
        static const uint8_t zlib_hdr[2] = {0x78, 0x01};
        ps_png_put_u32(len_buf, (uint32_t)z64);
        if (fwrite(len_buf, 1, 4, f) != 4 || fwrite(idat_type, 1, 4, f) != 4)
            rc = -1;
        ps_png_stream stream = {
            .file = f,
            .crc = ps_png_crc32_update(0, idat_type, sizeof(idat_type)),
            .adler_a = 1u,
            .adler_b = 0u,
            .raw_remaining = raw64,
            .block = block,
            .block_len = 0,
            .block_cap = block_cap,
            .rc = rc,
        };
        ps_png_stream_write(&stream, zlib_hdr, sizeof(zlib_hdr));
        for (int32_t y = 0; y < height && stream.rc == 0; y++) {
            const uint16_t *row_pixels = pixels + (size_t)y * (size_t)width;
            ps_png_stream_push(&stream, 0);
            for (int32_t x = 0; x < width && stream.rc == 0; x++) {
                uint16_t v = row_pixels[x];
                uint8_t r = (uint8_t)((v >> 11) & 0x1F);
                uint8_t g = (uint8_t)((v >> 5) & 0x3F);
                uint8_t b = (uint8_t)(v & 0x1F);
                ps_png_stream_push(&stream, (uint8_t)((r * 255 + 15) / 31));
                ps_png_stream_push(&stream, (uint8_t)((g * 255 + 31) / 63));
                ps_png_stream_push(&stream, (uint8_t)((b * 255 + 15) / 31));
            }
        }
        uint8_t trailer[4];
        uint32_t adler = (stream.adler_b << 16) | stream.adler_a;
        ps_png_put_u32(trailer, adler);
        ps_png_stream_write(&stream, trailer, sizeof(trailer));
        if (stream.rc == 0) {
            ps_png_put_u32(trailer, stream.crc);
            if (fwrite(trailer, 1, sizeof(trailer), f) != sizeof(trailer))
                stream.rc = -1;
        }
        rc = stream.rc;
    }
    if (rc == 0)
        rc = ps_png_write_chunk(f, "IEND", NULL, 0);
    free(block);
    if (fclose(f) != 0)
        rc = -1;
    return rc;
}

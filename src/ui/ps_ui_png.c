/*
 * Purpose: writes RGB565 frames as PNG using stored-deflate blocks (no zlib).
 * Ownership: caller owns the output path and pixel buffer; no module state.
 * Threading/reentrancy: no mutable globals; safe for one file per call.
 * Allocation/lifetime: compressed and scanline buffers are freed before return.
 * Related: ui/ps_ui_png.h, sim/ps_sim_display.c
 */
#include "ui/ps_ui_png.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t ps_png_crc32_update(uint32_t crc, const uint8_t *data, size_t len) {
    crc = ~crc;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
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

static uint32_t ps_png_adler32(const uint8_t *data, size_t len) {
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < len; i++) {
        a = (a + data[i]) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

int ps_ui_png_write_rgb565(const char *path, const uint16_t *pixels, int32_t width,
                           int32_t height) {
    if (!path || !pixels || width <= 0 || height <= 0)
        return -1;
    /* Reject dimensions whose raster or IDAT buffers would overflow. */
    const uint64_t limit = 0xE0000000ULL;
    uint64_t raw64 = ((uint64_t)width * 3u + 1u) * (uint64_t)height;
    if (raw64 == 0 || raw64 > limit || (uint64_t)(size_t)raw64 != raw64)
        return -1;
    size_t stride = (size_t)width * 3 + 1;
    size_t raw_len = (size_t)raw64;
    uint8_t *raw = malloc(raw_len);
    if (!raw)
        return -1;
    for (int32_t y = 0; y < height; y++) {
        uint8_t *row = raw + (size_t)y * stride;
        *row++ = 0;
        for (int32_t x = 0; x < width; x++) {
            uint16_t v = pixels[(size_t)y * (size_t)width + (size_t)x];
            uint8_t r = (uint8_t)((v >> 11) & 0x1F);
            uint8_t g = (uint8_t)((v >> 5) & 0x3F);
            uint8_t b = (uint8_t)(v & 0x1F);
            *row++ = (uint8_t)((r * 255 + 15) / 31);
            *row++ = (uint8_t)((g * 255 + 31) / 63);
            *row++ = (uint8_t)((b * 255 + 15) / 31);
        }
    }

    uint64_t z64 = 2 + ((raw64 + 65534u) / 65535u) * 5u + raw64 + 4u;
    if (z64 > limit || (uint64_t)(size_t)z64 != z64) {
        free(raw);
        return -1;
    }
    size_t z_len = (size_t)z64;
    uint8_t *z = malloc(z_len);
    if (!z) {
        free(raw);
        return -1;
    }
    size_t zi = 0;
    z[zi++] = 0x78;
    z[zi++] = 0x01;
    for (size_t off = 0; off < raw_len; off += 65535) {
        size_t n = raw_len - off < 65535 ? raw_len - off : 65535;
        int final = off + n >= raw_len;
        z[zi++] = (uint8_t)(final ? 1 : 0);
        z[zi++] = (uint8_t)(n & 0xFF);
        z[zi++] = (uint8_t)(n >> 8);
        uint16_t nlen = (uint16_t)~n;
        z[zi++] = (uint8_t)(nlen & 0xFF);
        z[zi++] = (uint8_t)(nlen >> 8);
        memcpy(z + zi, raw + off, n);
        zi += n;
    }
    uint32_t adler = ps_png_adler32(raw, raw_len);
    z[zi++] = (uint8_t)(adler >> 24);
    z[zi++] = (uint8_t)(adler >> 16);
    z[zi++] = (uint8_t)(adler >> 8);
    z[zi++] = (uint8_t)adler;
    free(raw);

    FILE *f = fopen(path, "wb");
    if (!f) {
        free(z);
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
    if (rc == 0 && zi > 0xFFFFFFFFu)
        rc = -1;
    if (rc == 0)
        rc = ps_png_write_chunk(f, "IDAT", z, (uint32_t)zi);
    if (rc == 0)
        rc = ps_png_write_chunk(f, "IEND", NULL, 0);
    free(z);
    if (fclose(f) != 0)
        rc = -1;
    return rc;
}

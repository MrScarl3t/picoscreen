#include "ui/screens/ps_camera_decode.h"

#include "core/ps_png_decode.h"
#include "src/libs/tjpgd/tjpgd.h"

#include <stdlib.h>
#include <string.h>

#define CAMERA_JPEG_MAX_DIMENSION 1280u

typedef struct {
    const uint8_t *body;
    size_t length;
    size_t offset;
    uint16_t *pixels;
    lv_image_dsc_t *image;
} ps_camera_jpeg;

static void preview(lv_image_dsc_t *image, const uint16_t *pixels, unsigned width, unsigned height,
                    unsigned tile, lv_color_format_t format) {
    unsigned longest = width > height ? width : height;
    unsigned w = (width * tile + longest - 1u) / longest;
    unsigned h = (height * tile + longest - 1u) / longest;
    *image = (lv_image_dsc_t){
        .header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = format, .w = w, .h = h, .stride = w * 2u},
        .data_size = w * h * (format == LV_COLOR_FORMAT_RGB565A8 ? 3u : 2u),
        .data = (const uint8_t *)pixels,
    };
}

static size_t read_jpeg(JDEC *decoder, uint8_t *buffer, size_t count) {
    ps_camera_jpeg *jpeg = decoder->device;
    size_t remaining = jpeg->length - jpeg->offset;
    if (count > remaining)
        count = remaining;
    if (buffer)
        memcpy(buffer, jpeg->body + jpeg->offset, count);
    jpeg->offset += count;
    return count;
}

static unsigned preview_edge(unsigned source_edge, unsigned size, unsigned source_size) {
    return (source_edge * size + source_size - 1u) / source_size;
}

static int draw_jpeg(JDEC *decoder, void *rgb, JRECT *rect) {
    ps_camera_jpeg *jpeg = decoder->device;
    const uint8_t *source = rgb;
    unsigned row_width = (unsigned)rect->right - rect->left + 1;
    unsigned width = jpeg->image->header.w, height = jpeg->image->header.h;
    unsigned x0 = preview_edge(rect->left, width, decoder->width);
    unsigned x1 = preview_edge(rect->right + 1u, width, decoder->width);
    unsigned y0 = preview_edge(rect->top, height, decoder->height);
    unsigned y1 = preview_edge(rect->bottom + 1u, height, decoder->height);
    for (unsigned y = y0; y < y1; y++) {
        unsigned sy = y * decoder->height / height;
        for (unsigned x = x0; x < x1; x++) {
            unsigned sx = x * decoder->width / width;
            const uint8_t *p = source + ((sy - rect->top) * row_width + sx - rect->left) * 3u;
            jpeg->pixels[y * width + x] =
                (uint16_t)(((p[0] >> 3) << 11) | ((p[1] >> 2) << 5) | (p[2] >> 3));
        }
    }
    return 1;
}

static ps_err_t jpeg_result(JRESULT result) {
    switch (result) {
    case JDR_OK:
        return PS_OK;
    case JDR_MEM1:
    case JDR_MEM2:
        return PS_ERR_TOO_LARGE;
    case JDR_FMT2:
    case JDR_FMT3:
        return PS_ERR_UNSUPPORTED;
    default:
        return PS_ERR_PROTOCOL;
    }
}

static ps_err_t decode_jpeg(ps_camera_jpeg *jpeg) {
    JDEC decoder;
    _Alignas(uint32_t) uint8_t work[4096];
    ps_err_t error = jpeg_result(jd_prepare(&decoder, read_jpeg, work, sizeof(work), jpeg));
    if (error != PS_OK)
        return error;
    if (!decoder.width || !decoder.height)
        return PS_ERR_PROTOCOL;
    if (decoder.width > CAMERA_JPEG_MAX_DIMENSION || decoder.height > CAMERA_JPEG_MAX_DIMENSION)
        return PS_ERR_TOO_LARGE;
    preview(jpeg->image, jpeg->pixels, decoder.width, decoder.height, PS_CAMERA_TILE,
            LV_COLOR_FORMAT_RGB565);
    return jpeg_result(jd_decomp(&decoder, draw_jpeg, 0));
}

#if PS_TIER_ID >= 2
static uint32_t png_dimension(const uint8_t *field) {
    return ((uint32_t)field[0] << 24) | ((uint32_t)field[1] << 16) | ((uint32_t)field[2] << 8) |
           field[3];
}

static ps_err_t decode_png(const uint8_t *body, size_t length, uint16_t *pixels,
                           lv_image_dsc_t *image, ps_png_scratch **scratch_slot) {
    if (length < 33 || memcmp(body + 12, "IHDR", 4) != 0)
        return PS_ERR_PROTOCOL;
    uint32_t width = png_dimension(body + 16), height = png_dimension(body + 20);
    if (!width || !height)
        return PS_ERR_PROTOCOL;
    if (width > PS_PNG_SRC_MAX || height > PS_PNG_SRC_MAX)
        return PS_ERR_TOO_LARGE;
    ps_png_scratch *scratch = scratch_slot ? *scratch_slot : NULL;
    bool owned = scratch == NULL;
    if (owned) {
        scratch = malloc(sizeof(*scratch));
        if (!scratch)
            return PS_ERR_NOMEM;
        if (scratch_slot) {
            *scratch_slot = scratch;
            owned = false;
        }
    }
    preview(image, pixels, width, height, PS_THUMB_TILE, LV_COLOR_FORMAT_RGB565A8);
    ps_err_t error = ps_png_decode_rgb565a8(body, length, (uint8_t *)pixels, image->header.w,
                                            image->header.h, scratch);
    if (owned)
        free(scratch);
    return error;
}
#endif

ps_err_t ps_camera_decode_with_scratch(const uint8_t *body, size_t length, uint16_t *pixels,
                                       lv_image_dsc_t *image, ps_png_scratch **scratch) {
    static const uint8_t jpeg_magic[] = {255, 216};
    if (length >= sizeof(jpeg_magic) && !memcmp(body, jpeg_magic, sizeof(jpeg_magic))) {
        ps_camera_jpeg jpeg = {.body = body, .length = length, .pixels = pixels, .image = image};
        return decode_jpeg(&jpeg);
    }
#if PS_TIER_ID >= 2
    static const uint8_t png_magic[] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (length >= sizeof(png_magic) && !memcmp(body, png_magic, sizeof(png_magic)))
        return decode_png(body, length, pixels, image, scratch);
#else
    (void)scratch;
#endif
    return PS_ERR_UNSUPPORTED;
}

ps_err_t ps_camera_decode(const uint8_t *body, size_t length, uint16_t *pixels,
                          lv_image_dsc_t *image) {
    return ps_camera_decode_with_scratch(body, length, pixels, image, NULL);
}

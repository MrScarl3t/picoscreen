/*
 * Purpose: fetches a camera list and a bounded JPEG snapshot using nonblocking HTTP.
 * Ownership: modal owns one lazily allocated request and RGB565 preview.
 * Threading: single UI thread, no worker or blocking socket calls.
 * Lifetime: request/preview storage is released when the modal closes.
 * Related: ps_camera_fetch.h, ps_modal_camera.c, net/ps_http_async.h.
 */
#include "ui/screens/ps_camera_fetch.h"

#include "net/ps_http_async.h"
#include "src/libs/tjpgd/tjpgd.h"
#include "yyjson.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CAMERA_TILE 96u
#define CAMERA_MAX_DIMENSION 1280u

static ps_url configured_printer;
static char configured_token[PS_HTTP_MAX_TOKEN];

void ps_camera_fetch_set_printer(const ps_url *printer, const char *token) {
    configured_printer = printer ? *printer : (ps_url){0};
    snprintf(configured_token, sizeof(configured_token), "%s", token ? token : "");
}

struct ps_camera_fetch {
    ps_http_async request;
    ps_http_response response;
    ps_url printer;
    ps_url snapshot;
    char snapshot_path[PS_HTTP_MAX_PATH];
    lv_image_dsc_t image;
    uint16_t pixels[CAMERA_TILE * CAMERA_TILE];
    uint8_t work[4096];
    size_t read_offset;
    unsigned index;
    bool discovery;
    bool relative;
    bool retried_proxy;
    bool ready;
    char token[PS_HTTP_MAX_TOKEN];
};

static bool snapshot_url(const char *json, size_t length, unsigned index, const ps_url *printer,
                         ps_url *target, bool *relative, char *path, size_t capacity) {
    yyjson_doc *doc = yyjson_read(json, length, 0);
    if (!doc)
        return false;
    yyjson_val *result = yyjson_obj_get(yyjson_doc_get_root(doc), "result");
    yyjson_val *webcams = yyjson_obj_get(result, "webcams");
    yyjson_val *item;
    size_t i, n;
    bool found = false;
    yyjson_arr_foreach(webcams, i, n, item) {
        if (yyjson_is_false(yyjson_obj_get(item, "enabled")))
            continue;
        const char *url = yyjson_get_str(yyjson_obj_get(item, "snapshot_url"));
        if (!url || strpbrk(url, "\r\n\\ "))
            continue;
        bool proxy = url[0] == '/' && url[1] != '/';
        ps_url endpoint = {0};
        if (proxy) {
            if (printer)
                endpoint = *printer;
        } else {
            const char *scheme = strstr(url, "://");
            const char *route = scheme ? strchr(scheme + 3, '/') : NULL;
            char base[PS_URL_HOST_MAX + 32];
            if (!printer || !route || (size_t)(route - url) >= sizeof(base))
                continue;
            memcpy(base, url, (size_t)(route - url));
            base[route - url] = '\0';
            if (ps_url_parse(base, &endpoint) != PS_OK || strcmp(endpoint.host, printer->host))
                continue;
            url = route;
        }
        if (strlen(url) >= capacity)
            continue;
        if (index-- != 0)
            continue;
        memcpy(path, url, strlen(url) + 1);
        if (target && printer)
            *target = endpoint;
        if (relative)
            *relative = proxy;
        found = true;
        break;
    }
    yyjson_doc_free(doc);
    return found;
}

bool ps_camera_snapshot_path(const char *json, size_t length, unsigned index, char *path,
                             size_t capacity) {
    return snapshot_url(json, length, index, NULL, NULL, NULL, path, capacity);
}

static size_t read_jpeg(JDEC *decoder, uint8_t *buffer, size_t count) {
    ps_camera_fetch *cam = decoder->device;
    size_t remaining = cam->response.body_length - cam->read_offset;
    if (count > remaining)
        count = remaining;
    if (buffer)
        memcpy(buffer, cam->response.body + cam->read_offset, count);
    cam->read_offset += count;
    return count;
}

static int draw_jpeg(JDEC *decoder, void *rgb, JRECT *rect) {
    ps_camera_fetch *cam = decoder->device;
    const uint8_t *source = rgb;
    unsigned row_width = (unsigned)rect->right - rect->left + 1;
    unsigned width = cam->image.header.w, height = cam->image.header.h;
    for (unsigned y = 0; y < height; y++) {
        unsigned sy = y * decoder->height / height;
        if (sy < rect->top || sy > rect->bottom)
            continue;
        for (unsigned x = 0; x < width; x++) {
            unsigned sx = x * decoder->width / width;
            if (sx < rect->left || sx > rect->right)
                continue;
            const uint8_t *p = source + ((sy - rect->top) * row_width + sx - rect->left) * 3u;
            cam->pixels[y * width + x] =
                (uint16_t)(((p[0] >> 3) << 11) | ((p[1] >> 2) << 5) | (p[2] >> 3));
        }
    }
    return 1;
}

static bool decode(ps_camera_fetch *cam) {
    JDEC decoder;
    cam->read_offset = 0;
    if (jd_prepare(&decoder, read_jpeg, cam->work, sizeof(cam->work), cam) != JDR_OK ||
        !decoder.width || !decoder.height || decoder.width > CAMERA_MAX_DIMENSION ||
        decoder.height > CAMERA_MAX_DIMENSION)
        return false;
    unsigned longest = decoder.width > decoder.height ? decoder.width : decoder.height;
    cam->image.header.magic = LV_IMAGE_HEADER_MAGIC;
    cam->image.header.cf = LV_COLOR_FORMAT_RGB565;
    cam->image.header.w = (decoder.width * CAMERA_TILE / longest);
    cam->image.header.h = (decoder.height * CAMERA_TILE / longest);
    if (!cam->image.header.w || !cam->image.header.h)
        return false;
    cam->image.header.stride = cam->image.header.w * 2u;
    cam->image.data_size = cam->image.header.stride * cam->image.header.h;
    cam->image.data = (const uint8_t *)cam->pixels;
    return jd_decomp(&decoder, draw_jpeg, 0) == JDR_OK;
}

ps_camera_fetch *ps_camera_fetch_create(const ps_url *printer) {
    if (!printer || !printer->host[0] || !printer->port)
        return NULL;
    ps_camera_fetch *cam = calloc(1, sizeof(*cam));
    if (cam) {
        cam->printer = *printer;
        if (configured_printer.port == printer->port &&
            !strcmp(configured_printer.host, printer->host)) {
            cam->printer = configured_printer;
            memcpy(cam->token, configured_token, sizeof(cam->token));
        }
        ps_http_async_reset(&cam->request);
    }
    return cam;
}

void ps_camera_fetch_destroy(ps_camera_fetch *cam) {
    if (cam) {
        ps_http_async_abort(&cam->request);
        free(cam);
    }
}

bool ps_camera_fetch_start(ps_camera_fetch *cam, unsigned index) {
    if (!cam)
        return false;
    ps_http_async_abort(&cam->request);
    cam->ready = false;
    cam->index = index;
    cam->discovery = true;
    cam->retried_proxy = false;
    return ps_http_async_begin(&cam->request, &cam->printer, "/server/webcams/list", cam->token,
                               NULL) == PS_OK;
}

bool ps_camera_fetch_step(ps_camera_fetch *cam) {
    if (!cam || !ps_http_async_active(&cam->request))
        return true;
    if (!ps_http_async_step(&cam->request, &cam->response))
        return false;
    if (ps_http_async_error(&cam->request) != PS_OK || cam->response.status != 200) {
        /* Relative webcam routes often live on the printer's HTTP reverse proxy. */
        if (!cam->discovery && cam->relative && !cam->retried_proxy && cam->snapshot.port != 80 &&
            !cam->snapshot.tls) {
            cam->retried_proxy = true;
            cam->snapshot.port = 80;
            return ps_http_async_begin(&cam->request, &cam->snapshot, cam->snapshot_path, NULL,
                                       NULL) != PS_OK;
        }
        return true;
    }
    if (cam->discovery) {
        if (!snapshot_url(cam->response.body, cam->response.body_length, cam->index, &cam->printer,
                          &cam->snapshot, &cam->relative, cam->snapshot_path,
                          sizeof(cam->snapshot_path)))
            return true;
        cam->discovery = false;
        return ps_http_async_begin(&cam->request, &cam->snapshot, cam->snapshot_path, NULL, NULL) !=
               PS_OK;
    }
    cam->ready = decode(cam);
    return true;
}

const lv_image_dsc_t *ps_camera_fetch_image(const ps_camera_fetch *cam) {
    return cam && cam->ready ? &cam->image : NULL;
}

/*
 * Purpose: Discover camera sources and fetch one bounded preview.
 * Ownership: Modal owns one request and preview.
 * Threading: Single UI owner, driven by timer ticks.
 * Lifetime: Closing or restarting aborts in-flight transport.
 * Related: ps_camera_catalog.h, ps_camera_jpeg.h, ps_modal_camera.c.
 */
#include "ui/screens/ps_camera_fetch.h"

#include "core/ps_time.h"
#include "net/ps_http_async.h"
#include "ui/screens/ps_camera_catalog.h"
#include "ui/screens/ps_camera_decode.h"
#include "ui/screens/ps_camera_dns.h"
#include "ui/screens/ps_camera_jpeg.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CAMERA_BUFFER_SIZE (128u * 1024u + PS_HTTP_MAX_HEADER + 2u)
#define CAMERA_PIXEL_ELEMENTS (PS_CAMERA_TILE * PS_CAMERA_TILE * 3u / 2u)

static const ps_http_timeouts camera_timeouts = {3000, 3000, 3000, 3000};
static ps_url configured_printer;
static char configured_token[PS_HTTP_MAX_TOKEN];

struct ps_camera_fetch {
    ps_http_async request;
    ps_http_response *response;
    ps_png_scratch *png_scratch;
    ps_url printer;
    ps_camera_entry entries[PS_CAMERA_MAX];
    ps_url media_url;
    const char *path;
    ps_camera_jpeg jpeg;
    lv_image_dsc_t source_image;
    lv_image_dsc_t image;
    uint16_t pixels[CAMERA_PIXEL_ELEMENTS];
    uint16_t *view_pixels;
    int user_rotation;
    bool user_flip_h;
    bool user_flip_v;
    char *buffer;
    char token[PS_HTTP_MAX_TOKEN];
    const char *status;
    int64_t dns_deadline;
    uint32_t dns_ticket;
    unsigned count;
    unsigned index;
    unsigned remaining;
    unsigned attempt;
    ps_camera_list next_list;
    bool listing;
    bool reading_stream;
    bool ready;
};

void ps_camera_fetch_set_printer(const ps_url *printer, const char *token) {
    configured_printer = printer ? *printer : (ps_url){0};
    snprintf(configured_token, sizeof(configured_token), "%s", token ? token : "");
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

static void stop(ps_camera_fetch *cam) {
    ps_http_async_abort(&cam->request);
    if (cam->dns_ticket) {
        ps_camera_dns_cancel(cam->dns_ticket);
        cam->dns_ticket = 0;
    }
    cam->dns_deadline = 0;
    cam->media_url = (ps_url){0};
    cam->path = NULL;
    free(cam->buffer);
    cam->buffer = NULL;
    free(cam->response);
    cam->response = NULL;
}

static void orient_point(int x, int y, int w, int h, int rotation, bool flip_h, bool flip_v,
                         int *dx, int *dy, int *dw, int *dh) {
    int x1 = flip_h ? w - 1 - x : x;
    int y1 = flip_v ? h - 1 - y : y;
    int r = ((rotation % 360) + 360) % 360;
    switch (r) {
    case 90:
        *dx = h - 1 - y1;
        *dy = x1;
        *dw = h;
        *dh = w;
        break;
    case 180:
        *dx = w - 1 - x1;
        *dy = h - 1 - y1;
        *dw = w;
        *dh = h;
        break;
    case 270:
        *dx = y1;
        *dy = w - 1 - x1;
        *dw = h;
        *dh = w;
        break;
    default:
        *dx = x1;
        *dy = y1;
        *dw = w;
        *dh = h;
        break;
    }
}

static bool transform_is_identity(int w0, int h0, int entry_rotation, bool entry_flip_h,
                                  bool entry_flip_v, int user_rotation, bool user_flip_h,
                                  bool user_flip_v, int w1, int h1, int w2, int h2) {
    int dx0, dy0, dw1, dh1, dx, dy, dw2, dh2;
    if (w2 != w0 || h2 != h0)
        return false;
    orient_point(0, 0, w0, h0, entry_rotation, entry_flip_h, entry_flip_v, &dx0, &dy0, &dw1, &dh1);
    orient_point(dx0, dy0, w1, h1, user_rotation, user_flip_h, user_flip_v, &dx, &dy, &dw2, &dh2);
    if (dx != 0 || dy != 0)
        return false;
    if (w0 > 1) {
        orient_point(1, 0, w0, h0, entry_rotation, entry_flip_h, entry_flip_v, &dx0, &dy0, &dw1,
                     &dh1);
        orient_point(dx0, dy0, w1, h1, user_rotation, user_flip_h, user_flip_v, &dx, &dy, &dw2,
                     &dh2);
        if (dx != 1 || dy != 0)
            return false;
    }
    if (h0 > 1) {
        orient_point(0, 1, w0, h0, entry_rotation, entry_flip_h, entry_flip_v, &dx0, &dy0, &dw1,
                     &dh1);
        orient_point(dx0, dy0, w1, h1, user_rotation, user_flip_h, user_flip_v, &dx, &dy, &dw2,
                     &dh2);
        if (dx != 0 || dy != 1)
            return false;
    }
    return true;
}

static void apply_view_transform(ps_camera_fetch *cam) {
    int w0 = (int)cam->source_image.header.w;
    int h0 = (int)cam->source_image.header.h;
    const ps_camera_entry *entry = cam->index < cam->count ? &cam->entries[cam->index] : NULL;
    int entry_rotation = entry ? entry->rotation : 0;
    bool entry_flip_h = entry ? entry->flip_horizontal : false;
    bool entry_flip_v = entry ? entry->flip_vertical : false;
    int x0 = 0, y0 = 0, w1 = w0, h1 = h0, x1 = 0, y1 = 0, w2 = w0, h2 = h0;
    bool alpha;
    size_t count;
    const uint16_t *src_rgb;
    const uint8_t *src_a;
    uint16_t *dst_rgb;
    uint8_t *dst_a;
    if (w0 <= 0 || h0 <= 0)
        return;
    orient_point(0, 0, w0, h0, entry_rotation, entry_flip_h, entry_flip_v, &x0, &y0, &w1, &h1);
    orient_point(0, 0, w1, h1, cam->user_rotation, cam->user_flip_h, cam->user_flip_v, &x1, &y1,
                 &w2, &h2);
    if (transform_is_identity(w0, h0, entry_rotation, entry_flip_h, entry_flip_v,
                              cam->user_rotation, cam->user_flip_h, cam->user_flip_v, w1, h1, w2,
                              h2)) {
        cam->image = cam->source_image;
        free(cam->view_pixels);
        cam->view_pixels = NULL;
        return;
    }
    if (!cam->view_pixels) {
        cam->view_pixels = malloc(CAMERA_PIXEL_ELEMENTS * sizeof(cam->view_pixels[0]));
        if (!cam->view_pixels) {
            cam->image = cam->source_image;
            return;
        }
    }
    alpha = cam->source_image.header.cf == LV_COLOR_FORMAT_RGB565A8;
    count = (size_t)w0 * (size_t)h0;
    src_rgb = cam->pixels;
    src_a = alpha ? (const uint8_t *)(cam->pixels + count) : NULL;
    dst_rgb = cam->view_pixels;
    dst_a = alpha ? (uint8_t *)(cam->view_pixels + count) : NULL;
    for (int y = 0; y < h0; y++) {
        for (int x = 0; x < w0; x++) {
            int mx1, my1, mw1, mh1, mx2, my2, mw2, mh2;
            size_t src_index = (size_t)y * (size_t)w0 + (size_t)x;
            size_t dst_index;
            orient_point(x, y, w0, h0, entry_rotation, entry_flip_h, entry_flip_v, &mx1, &my1, &mw1,
                         &mh1);
            orient_point(mx1, my1, w1, h1, cam->user_rotation, cam->user_flip_h, cam->user_flip_v,
                         &mx2, &my2, &mw2, &mh2);
            dst_index = (size_t)my2 * (size_t)w2 + (size_t)mx2;
            dst_rgb[dst_index] = src_rgb[src_index];
            if (alpha)
                dst_a[dst_index] = src_a[src_index];
        }
    }
    cam->image = cam->source_image;
    cam->image.header.w = (uint32_t)w2;
    cam->image.header.h = (uint32_t)h2;
    cam->image.header.stride = (uint32_t)w2 * 2u;
    cam->image.data_size = (uint32_t)(count * (alpha ? 3u : 2u));
    cam->image.data = (const uint8_t *)cam->view_pixels;
}

void ps_camera_fetch_set_transform(ps_camera_fetch *cam, int rotation, bool flip_h, bool flip_v) {
    int normalized = ((rotation % 360) + 360) % 360;
    if (!cam || (cam->user_rotation == normalized && cam->user_flip_h == flip_h &&
                 cam->user_flip_v == flip_v))
        return;
    cam->user_rotation = normalized;
    cam->user_flip_h = flip_h;
    cam->user_flip_v = flip_v;
    if (cam->ready)
        apply_view_transform(cam);
}

void ps_camera_fetch_destroy(ps_camera_fetch *cam) {
    if (cam) {
        stop(cam);
        free(cam->view_pixels);
        free(cam->png_scratch);
        free(cam);
    }
}

static bool begin_media(ps_camera_fetch *cam, const ps_camera_endpoint *endpoint, bool proxy) {
    if (!endpoint->path[0] || (proxy && !endpoint->proxy))
        return false;
    cam->path = endpoint->path;
    cam->media_url = endpoint->url;
    if (proxy) {
        cam->media_url.port = 80;
        cam->media_url.tls = false;
    }
    cam->jpeg = (ps_camera_jpeg){0};
    if (ps_url_supported_host(cam->media_url.host))
        return ps_http_async_begin(&cam->request, &cam->media_url, cam->path, NULL,
                                   &camera_timeouts) == PS_OK;
    cam->dns_ticket = ps_camera_dns_start(&cam->media_url);
    cam->dns_deadline = ps_now_ms() + camera_timeouts.total_ms;
    return cam->dns_ticket != 0;
}

static bool next_media(ps_camera_fetch *cam) {
    while (cam->remaining) {
        const ps_camera_entry *entry = &cam->entries[cam->index];
        while (cam->attempt < 4) {
            unsigned attempt = cam->attempt++;
            cam->reading_stream = attempt >= 2;
            if (begin_media(cam, cam->reading_stream ? &entry->stream : &entry->snapshot,
                            attempt % 2 != 0))
                return true;
        }
        cam->index = (cam->index + 1) % cam->count;
        cam->remaining--;
        cam->attempt = 0;
    }
    return false;
}

static void select_camera(ps_camera_fetch *cam, unsigned index) {
    cam->index = index < cam->count ? index : 0;
    cam->remaining = cam->count;
    cam->attempt = 0;
}

static bool advance(ps_camera_fetch *cam) {
    for (;;) {
        if (next_media(cam))
            return true;
        if (cam->next_list == PS_CAMERA_LIST_COUNT) {
            cam->status = "No reachable camera";
            stop(cam);
            return false;
        }
        if (cam->next_list == PS_CAMERA_FLUIDD)
            cam->count = 0;
        ps_camera_list list = cam->next_list++;
        if (ps_http_async_begin(&cam->request, &cam->printer, ps_camera_catalog_route(list),
                                cam->token, &camera_timeouts) == PS_OK) {
            cam->listing = true;
            return true;
        }
        if (cam->next_list == PS_CAMERA_LIST_COUNT)
            select_camera(cam, 0);
    }
}

bool ps_camera_fetch_start(ps_camera_fetch *cam, bool next) {
    if (!cam)
        return false;
    bool cached = cam->ready;
    stop(cam);
    cam->ready = false;
    cam->status = "Loading camera";
    cam->listing = false;
    cam->image = (lv_image_dsc_t){0};
    cam->source_image = (lv_image_dsc_t){0};
    cam->buffer = malloc(CAMERA_BUFFER_SIZE);
    cam->response = malloc(sizeof(*cam->response));
    if (!cam->buffer || !cam->response) {
        stop(cam);
        cam->status = "Camera preview unavailable";
        return false;
    }
    if (!cached) {
        cam->count = 0;
        cam->next_list = PS_CAMERA_NATIVE;
        memset(cam->entries, 0, sizeof(cam->entries));
    }
    select_camera(cam, cached ? (cam->index + (unsigned)next) % cam->count : 0);
    return advance(cam);
}

static bool finish_list(ps_camera_fetch *cam) {
    if (!ps_http_async_step(&cam->request, cam->response))
        return false;
    if (ps_http_async_error(&cam->request) == PS_OK)
        ps_camera_catalog_read(cam->entries, &cam->count, &cam->printer, cam->next_list - 1,
                               cam->response->body, cam->response->body_length);
    cam->listing = false;
    if (cam->next_list != PS_CAMERA_MAINSAIL)
        select_camera(cam, 0);
    return !advance(cam);
}

bool ps_camera_fetch_step(ps_camera_fetch *cam) {
    if (!cam || !cam->buffer || !cam->response)
        return true;
    if (cam->listing)
        return finish_list(cam);
    if (cam->dns_ticket) {
        ps_url address = {0};
        ps_err_t error = ps_camera_dns_poll(cam->dns_ticket, &address);
        if (error == PS_ERR_INCOMPLETE && ps_now_ms() < cam->dns_deadline)
            return false;
        ps_camera_dns_cancel(cam->dns_ticket);
        cam->dns_ticket = 0;
        if (error != PS_OK || !address.host[0] ||
            ps_http_async_begin_address(&cam->request, &cam->media_url, &address, cam->path, NULL,
                                        &camera_timeouts) != PS_OK)
            return !advance(cam);
    }
    const char *body = NULL;
    size_t length;
    if (cam->reading_stream) {
        if (!ps_http_async_step_prefix(&cam->request, cam->response, cam->buffer,
                                       CAMERA_BUFFER_SIZE, ps_camera_jpeg_prefix, &cam->jpeg))
            return false;
        body = cam->buffer + cam->request.header_length + cam->jpeg.start;
        length = cam->jpeg.length;
    } else {
        if (!ps_http_async_step_buffered(&cam->request, cam->response, cam->buffer,
                                         CAMERA_BUFFER_SIZE, &body))
            return false;
        length = cam->response->body_length;
    }
    if (ps_http_async_error(&cam->request) != PS_OK || cam->response->status != 200 ||
        ps_camera_decode_with_scratch((const uint8_t *)body, length, cam->pixels,
                                      &cam->source_image, &cam->png_scratch) != PS_OK)
        return !advance(cam);
    apply_view_transform(cam);
    cam->ready = true;
    cam->status = cam->reading_stream ? "Stream frame" : "Snapshot";
    stop(cam);
    return true;
}

const char *ps_camera_fetch_status(const ps_camera_fetch *cam) {
    return cam && cam->status ? cam->status : "No reachable camera";
}

const char *ps_camera_fetch_name(const ps_camera_fetch *cam) {
    return cam && cam->ready ? cam->entries[cam->index].name : NULL;
}

const lv_image_dsc_t *ps_camera_fetch_image(const ps_camera_fetch *cam) {
    return cam && cam->ready ? &cam->image : NULL;
}

/*
 * Purpose: fetches a camera list and a bounded JPEG snapshot using nonblocking HTTP.
 * Ownership: modal owns one lazily allocated request and RGB565 preview.
 * Threading: single UI thread, no worker or blocking socket calls.
 * Lifetime: request/preview storage is released when the modal closes.
 * Related: ps_camera_fetch.h, ps_modal_camera.c, net/ps_http_async.h.
 */
#include "ui/screens/ps_camera_fetch.h"

#include "net/ps_http_async.h"
#include "ui/screens/ps_camera_decode.h"
#include "yyjson.h"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CAMERA_BUFFER_SIZE (128u * 1024u + PS_HTTP_MAX_HEADER + 2u)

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
    uint16_t pixels[PS_CAMERA_TILE * PS_CAMERA_TILE * 3 / 2];
    char *buffer;
    char status[80];
    unsigned index;
    bool discovery;
    bool relative;
    bool retried_proxy;
    bool ready;
    char token[PS_HTTP_MAX_TOKEN];
};

static bool loopback_host(const char *host) {
    struct in_addr ipv4;
    struct in6_addr ipv6;
    return strcmp(host, "localhost") == 0 ||
           (inet_pton(AF_INET, host, &ipv4) == 1 && (ntohl(ipv4.s_addr) >> 24) == 127u) ||
           (inet_pton(AF_INET6, host, &ipv6) == 1 && IN6_IS_ADDR_LOOPBACK(&ipv6));
}

static bool same_camera_host(const char *printer, const char *camera) {
    if (strcmp(printer, camera) == 0)
        return true;
    if (!loopback_host(printer))
        return false;
    /* A local Moonraker can advertise the printer's interface IP for a local camera. */
    if (loopback_host(camera))
        return true;
    union {
        struct in_addr ipv4;
        struct in6_addr ipv6;
    } address;
    int family = AF_INET;
    if (inet_pton(AF_INET, camera, &address.ipv4) != 1) {
        family = AF_INET6;
        if (inet_pton(AF_INET6, camera, &address.ipv6) != 1)
            return false;
    }
    struct ifaddrs *interfaces;
    if (getifaddrs(&interfaces) != 0)
        return false;
    bool found = false;
    for (const struct ifaddrs *it = interfaces; it && !found; it = it->ifa_next) {
        const struct sockaddr *local = it->ifa_addr;
        if (!local || local->sa_family != family)
            continue;
        if (family == AF_INET) {
            const struct sockaddr_in *v4 = (const struct sockaddr_in *)local;
            found = v4->sin_addr.s_addr == address.ipv4.s_addr;
        } else {
            const struct sockaddr_in6 *v6 = (const struct sockaddr_in6 *)local;
            found = memcmp(&v6->sin6_addr, &address.ipv6, sizeof(address.ipv6)) == 0;
        }
    }
    freeifaddrs(interfaces);
    return found;
}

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
            if (ps_url_parse(base, &endpoint) != PS_OK ||
                !same_camera_host(printer->host, endpoint.host))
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
        free(cam->buffer);
        free(cam);
    }
}

static bool failed(ps_camera_fetch *cam, ps_err_t error) {
    if (error == PS_ERR_HTTP)
        snprintf(cam->status, sizeof(cam->status), "%s: HTTP %d",
                 cam->discovery ? "Camera list" : "Snapshot", cam->response.status);
    else {
        const char *reason = ps_err_name(error);
        switch (error) {
        case PS_ERR_IO:
            reason = "connection failed";
            break;
        case PS_ERR_PROTOCOL:
            reason = "invalid response or image";
            break;
        case PS_ERR_TOO_LARGE:
            reason = "size limit exceeded";
            break;
        case PS_ERR_UNSUPPORTED:
            reason = "unsupported format";
            break;
        default:
            break;
        }
        snprintf(cam->status, sizeof(cam->status), "%s: %s",
                 cam->discovery ? "Camera list" : "Snapshot", reason);
    }
    free(cam->buffer);
    cam->buffer = NULL;
    return true;
}

bool ps_camera_fetch_start(ps_camera_fetch *cam, unsigned index) {
    if (!cam)
        return false;
    ps_http_async_abort(&cam->request);
    free(cam->buffer);
    cam->buffer = NULL;
    cam->ready = false;
    cam->index = index;
    cam->discovery = true;
    cam->retried_proxy = false;
    cam->status[0] = 0;
    ps_err_t error =
        ps_http_async_begin(&cam->request, &cam->printer, "/server/webcams/list", cam->token, NULL);
    if (error == PS_OK)
        return true;
    failed(cam, error);
    return false;
}

static bool start_snapshot(ps_camera_fetch *cam) {
    ps_err_t error =
        ps_http_async_begin(&cam->request, &cam->snapshot, cam->snapshot_path, NULL, NULL);
    return error != PS_OK && failed(cam, error);
}

bool ps_camera_fetch_step(ps_camera_fetch *cam) {
    if (!cam || !ps_http_async_active(&cam->request))
        return true;
    const char *body = NULL;
    bool done = cam->discovery
                    ? ps_http_async_step(&cam->request, &cam->response)
                    : ps_http_async_step_buffered(&cam->request, &cam->response, cam->buffer,
                                                  CAMERA_BUFFER_SIZE, &body);
    if (!done)
        return false;
    ps_err_t error = ps_http_async_error(&cam->request);
    if (!cam->discovery && error == PS_ERR_HTTP && cam->response.status == 404 && cam->relative &&
        !cam->retried_proxy && cam->snapshot.port != 80 && !cam->snapshot.tls) {
        cam->retried_proxy = true;
        cam->snapshot.port = 80;
        return start_snapshot(cam);
    }
    if (error != PS_OK)
        return failed(cam, error);
    if (cam->response.status != 200)
        return failed(cam, PS_ERR_HTTP);
    if (cam->discovery) {
        if (!snapshot_url(cam->response.body, cam->response.body_length, cam->index, &cam->printer,
                          &cam->snapshot, &cam->relative, cam->snapshot_path,
                          sizeof(cam->snapshot_path))) {
            snprintf(cam->status, sizeof(cam->status), "No usable snapshot URL");
            return true;
        }
        cam->discovery = false;
        cam->buffer = malloc(CAMERA_BUFFER_SIZE);
        if (!cam->buffer)
            return failed(cam, PS_ERR_NOMEM);
        return start_snapshot(cam);
    }
    error = ps_camera_decode((const uint8_t *)body, cam->response.body_length, cam->pixels,
                             &cam->image);
    if (error != PS_OK)
        return failed(cam, error);
    free(cam->buffer);
    cam->buffer = NULL;
    cam->ready = true;
    return true;
}

const char *ps_camera_fetch_status(const ps_camera_fetch *cam) {
    return cam && cam->status[0] ? cam->status : "Snapshot unavailable";
}

const lv_image_dsc_t *ps_camera_fetch_image(const ps_camera_fetch *cam) {
    return cam && cam->ready ? &cam->image : NULL;
}

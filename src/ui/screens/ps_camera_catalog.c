/* Parses Moonraker and web UI database camera records without retaining JSON storage. */
#include "ui/screens/ps_camera_catalog.h"

#include "yyjson.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

const char *ps_camera_catalog_route(ps_camera_list list) {
    static const char *const routes[] = {
        [PS_CAMERA_NATIVE] = "/server/webcams/list",
        [PS_CAMERA_FLUIDD] = "/server/database/item?namespace=fluidd&key=cameras",
        [PS_CAMERA_MAINSAIL] = "/server/database/item?namespace=mainsail&key=webcams",
    };
    return routes[list];
}

static bool valid_url_text(const char *text, size_t length) {
    if (!text || !length || length >= PS_URL_HOST_MAX + PS_HTTP_MAX_PATH + 16)
        return false;
    for (size_t i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)text[i];
        if (c <= ' ' || c >= 127u || c == '\\' || c == '#')
            return false;
        if (c == '%') {
            if (length - i < 3 || !isxdigit((unsigned char)text[i + 1]) ||
                !isxdigit((unsigned char)text[i + 2]))
                return false;
            if (text[i + 1] == '0' && strchr("0aAdD", text[i + 2]))
                return false;
        }
    }
    return true;
}

static void read_endpoint(ps_camera_endpoint *endpoint, const ps_url *printer, yyjson_val *val) {
    const char *text = yyjson_get_str(val);
    if (!valid_url_text(text, yyjson_get_len(val)) || strncmp(text, "//", 2) == 0)
        return;
    ps_url origin = *printer;
    const char *path = text;
    bool same_origin = true;
    if (strncmp(text, "http://", 7) == 0) {
        char base[PS_URL_HOST_MAX + 16];
        const char *route = strpbrk(text + 7, "/?");
        size_t length = route ? (size_t)(route - text) : strlen(text);
        if (length >= sizeof(base))
            return;
        memcpy(base, text, length);
        base[length] = '\0';
        if (ps_url_parse_camera_origin(base, &origin) != PS_OK)
            return;
        path = route ? route : "/";
        same_origin = false;
    } else if (text[strcspn(text, ":/?")] == ':') {
        return;
    }
    int written =
        snprintf(endpoint->path, sizeof(endpoint->path), "%s%s", path[0] == '/' ? "" : "/", path);
    if (written < 0 || (size_t)written >= sizeof(endpoint->path)) {
        endpoint->path[0] = '\0';
        return;
    }
    endpoint->url = origin;
    endpoint->proxy = same_origin && (origin.port != 80 || origin.tls);
}

static bool same_endpoint(const ps_camera_endpoint *a, const ps_camera_endpoint *b) {
    return a->url.port == b->url.port && a->url.tls == b->url.tls &&
           strcmp(a->url.host, b->url.host) == 0 && strcmp(a->path, b->path) == 0;
}

static bool same_orientation(const ps_camera_entry *a, const ps_camera_entry *b) {
    return a->rotation == b->rotation && a->flip_horizontal == b->flip_horizontal &&
           a->flip_vertical == b->flip_vertical;
}

static int normalize_rotation(int64_t rotation) {
    int value = (int)((rotation % 360 + 360) % 360);
    return ((value + 45) / 90) * 90 % 360;
}

static void add_camera(ps_camera_entry *entries, unsigned *count, const ps_url *printer,
                       ps_camera_list list, yyjson_val *item, const char *key) {
    if (!yyjson_is_obj(item) || yyjson_is_false(yyjson_obj_get(item, "enabled")))
        return;
    bool native = list == PS_CAMERA_NATIVE;
    ps_camera_entry entry = {0};
    yyjson_val *snapshot = yyjson_obj_get(item, native ? "snapshot_url" : "snapshotUrl");
    yyjson_val *stream = yyjson_obj_get(item, native ? "stream_url" : "streamUrl");
    read_endpoint(&entry.snapshot, printer, snapshot);
    read_endpoint(&entry.stream, printer, stream);
    if (!entry.stream.path[0] && list == PS_CAMERA_FLUIDD)
        read_endpoint(&entry.stream, printer, yyjson_obj_get(item, "url"));
    if (!entry.snapshot.path[0] && !entry.stream.path[0])
        return;
    const char *name = yyjson_get_str(yyjson_obj_get(item, "name"));
    const char *source = yyjson_get_str(yyjson_obj_get(item, "source"));
    entry.flip_horizontal =
        yyjson_get_bool(yyjson_obj_get(item, native ? "flip_horizontal" : "flipX"));
    entry.flip_vertical = yyjson_get_bool(yyjson_obj_get(item, native ? "flip_vertical" : "flipY"));
    entry.rotation =
        normalize_rotation(yyjson_get_sint(yyjson_obj_get(item, native ? "rotation" : "rotate")));
    for (unsigned i = 0; i < *count; ++i) {
        if (same_endpoint(&entries[i].snapshot, &entry.snapshot) &&
            same_endpoint(&entries[i].stream, &entry.stream) &&
            same_orientation(&entries[i], &entry)) {
            entries[i].snapshot.proxy |= entry.snapshot.proxy;
            entries[i].stream.proxy |= entry.stream.proxy;
            return;
        }
    }
    if (*count == PS_CAMERA_MAX)
        return;
    snprintf(entry.name, sizeof(entry.name), "%s", name && *name ? name : key ? key : "Camera");
    snprintf(entry.source, sizeof(entry.source), "%s",
             source   ? source
             : native ? "Moonraker"
                      : "Web UI database");
    entries[(*count)++] = entry;
}

void ps_camera_catalog_read(ps_camera_entry *entries, unsigned *count, const ps_url *printer,
                            ps_camera_list list, const char *json, size_t length) {
    yyjson_doc *doc = yyjson_read(json, length, 0);
    if (!doc)
        return;
    yyjson_val *result = yyjson_obj_get(yyjson_doc_get_root(doc), "result");
    yyjson_val *values = yyjson_obj_get(result, list == PS_CAMERA_NATIVE ? "webcams" : "value");
    size_t i, n;
    yyjson_val *item, *key;
    yyjson_arr_foreach(values, i, n, item) add_camera(entries, count, printer, list, item, NULL);
    add_camera(entries, count, printer, list, values, NULL);
    yyjson_obj_foreach(values, i, n, key, item)
        add_camera(entries, count, printer, list, item, yyjson_get_str(key));
    yyjson_doc_free(doc);
}

/* Purpose: Parse bounded camera metadata and normalize HTTP camera endpoints.
 * Ownership: The caller owns the catalog and its entries.
 * Threading: Single owner, no network requests here.
 * Lifetime: Entries copy all fields before the JSON document is freed.
 * Related: ps_camera_fetch.c, net/ps_url.h.
 */
#ifndef PS_CAMERA_CATALOG_H
#define PS_CAMERA_CATALOG_H

#include "net/ps_http.h"

#define PS_CAMERA_MAX 32

typedef enum {
    PS_CAMERA_NATIVE,
    PS_CAMERA_FLUIDD,
    PS_CAMERA_MAINSAIL,
    PS_CAMERA_LIST_COUNT,
} ps_camera_list;

typedef struct {
    ps_url url;
    char path[PS_HTTP_MAX_PATH];
    bool proxy;
} ps_camera_endpoint;

typedef struct {
    ps_camera_endpoint snapshot;
    ps_camera_endpoint stream;
    char name[64];
    char source[32];
    int rotation;
    bool flip_horizontal;
    bool flip_vertical;
} ps_camera_entry;

const char *ps_camera_catalog_route(ps_camera_list list);
void ps_camera_catalog_read(ps_camera_entry *entries, unsigned *count, const ps_url *printer,
                            ps_camera_list list, const char *json, size_t length);

#endif

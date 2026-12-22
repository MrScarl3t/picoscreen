/* Purpose: asynchronous Moonraker camera discovery and bounded snapshot decoding.
 * Ownership: a camera request owns its HTTP state and preview pixels.
 * Threading: single UI owner, driven by timer ticks.
 * Lifetime: create on modal open, destroy before modal state is released.
 * Related: ps_modal_camera.c, net/ps_http_async.h.
 */
#ifndef PS_CAMERA_FETCH_H
#define PS_CAMERA_FETCH_H

#include "lvgl.h"
#include "net/ps_url.h"

typedef struct ps_camera_fetch ps_camera_fetch;
void ps_camera_fetch_set_printer(const ps_url *printer, const char *token);
ps_camera_fetch *ps_camera_fetch_create(const ps_url *printer);
void ps_camera_fetch_destroy(ps_camera_fetch *camera);
bool ps_camera_fetch_start(ps_camera_fetch *camera, unsigned index);
/* Returns true when the current request completes. Pixels remain valid until next request. */
bool ps_camera_fetch_step(ps_camera_fetch *camera);
const char *ps_camera_fetch_status(const ps_camera_fetch *camera);
const lv_image_dsc_t *ps_camera_fetch_image(const ps_camera_fetch *camera);
bool ps_camera_snapshot_path(const char *json, size_t length, unsigned index, char *path,
                             size_t capacity);

#endif

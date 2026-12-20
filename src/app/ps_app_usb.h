/*
 * Purpose: Fetches the USB-root G-code list asynchronously for the UI model.
 * Ownership: Owns its job and parsed state; borrows app response storage until close.
 * Threading: Single-threaded; all calls happen on the runtime poll loop thread.
 * Lifetime: Fixed-size fields; close() aborts any in-flight socket.
 * Related: app/ps_app_usb.c, net/ps_http_async.h, platform/ps_usb_mount.h.
 */
#ifndef PS_APP_USB_H
#define PS_APP_USB_H

#include <stdbool.h>
#include <stdint.h>

#include "app/ps_app.h"
#include "core/ps_files.h"
#include "net/ps_http.h"
#include "net/ps_http_async.h"
#include "net/ps_url.h"
#include "ui/ps_ui_types.h"

typedef struct ps_app_usb {
    ps_http_async job;
    ps_http_response *response;
    ps_url url;
    char token[PS_HTTP_MAX_TOKEN];
    ps_ui_file files[PS_UI_USB_FILES_MAX];
    uint8_t file_count;
    int64_t next_list_ms;
    bool have_list;
    bool enabled;
} ps_app_usb;

/* Parses the Moonraker URL; `allow` false disables fetching (bench). */
void ps_app_usb_init(ps_app_usb *usb, const ps_app_options *options, bool allow,
                     ps_http_response *response);
/* Non-blocking fd to poll, or -1 when idle. */
int ps_app_usb_fd(const ps_app_usb *usb);
short ps_app_usb_events(const ps_app_usb *usb);
int64_t ps_app_usb_deadline(const ps_app_usb *usb);
/* Copies the cached USB list into the model while a USB mount is present. */
bool ps_app_usb_reapply(ps_app_usb *usb, ps_ui_model *model);
/* Advances fetch/refresh; true when the model USB list changed. */
bool ps_app_usb_step(ps_app_usb *usb, ps_ui_model *model, bool live, int64_t now);
void ps_app_usb_close(ps_app_usb *usb);

#endif /* PS_APP_USB_H */

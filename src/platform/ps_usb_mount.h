/*
 * Purpose: Detects USB filesystem mounts from bounded /proc/self/mounts parsing.
 * Ownership: Caller owns ps_usb_mount state and mount path output buffers.
 * Threading: Single UI/app thread; poll reads procfs without heap or blocking wait.
 * Lifetime: Values are fixed arrays; no retained memory or descriptors.
 * Related: platform/ps_usb_mount.c, app/ps_app_usb.c, app/ps_app_loop.c.
 */
#ifndef PS_USB_MOUNT_H
#define PS_USB_MOUNT_H

#include <stdbool.h>
#include <stddef.h>

#include "core/ps_err.h"

#define PS_USB_MOUNT_PATH_MAX 128

typedef struct ps_usb_mount {
    bool present;
    char mount[PS_USB_MOUNT_PATH_MAX];
    bool inserted;
} ps_usb_mount;

/* Clears watcher state before the first poll. */
void ps_usb_mount_init(ps_usb_mount *mount);
/* Pure /proc/mounts parser: fills path and returns true for a supported USB mount. */
bool ps_usb_mount_parse(const char *text, size_t length, char *mount, size_t capacity);
/* Polls env override or procfs; returns true when presence or mount path changed. */
bool ps_usb_mount_poll(ps_usb_mount *mount);
/* Unmounts a validated USB mount path synchronously; maps errno to ps_err_t. */
ps_err_t ps_usb_unmount(const char *mount_path);

#endif /* PS_USB_MOUNT_H */

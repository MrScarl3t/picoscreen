/*
 * Purpose: Discovers touch devices, queues transitions, and maps axes into UI space.
 * Ownership: The caller owns ps_evdev; the module owns its fd.
 * Threading: Single-owner; read is non-blocking and poll-driven.
 * Lifetime: fd closes in ps_evdev_close; no allocation after open.
 * Related: platform/ps_evdev.c, app/ps_app.c.
 */
#ifndef PS_EVDEV_H
#define PS_EVDEV_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ps_err.h"

#define PS_EVDEV_PATH_MAX 64
#define PS_EVDEV_SLOTS 10
#define PS_EVDEV_QUEUE_MAX 16

typedef struct ps_touch_cal {
    int32_t min_x;
    int32_t max_x;
    int32_t min_y;
    int32_t max_y;
} ps_touch_cal;

typedef struct ps_touch_event {
    bool pressed;
    int32_t x;
    int32_t y;
    int32_t raw_x;
    int32_t raw_y;
} ps_touch_event;

typedef struct ps_evdev {
    int fd;
    int32_t rotation;
    ps_touch_cal cal;
    ps_touch_cal hw_cal;
    bool hw_cal_valid;
    int32_t width;
    int32_t height;
    bool has_mt;
    int32_t raw_x;
    int32_t raw_y;
    bool have_x;
    bool have_y;
    bool btn_down;
    bool slot_down[PS_EVDEV_SLOTS];
    int32_t slot_x[PS_EVDEV_SLOTS];
    int32_t slot_y[PS_EVDEV_SLOTS];
    bool slot_have_x[PS_EVDEV_SLOTS];
    bool slot_have_y[PS_EVDEV_SLOTS];
    bool type_b;
    int32_t primary_slot;
    int32_t slot;
    bool pressed;
    bool resync;
    int32_t x;
    int32_t y;
    int32_t stable_x;
    int32_t stable_y;
    bool have_stable;
    ps_touch_event queue[PS_EVDEV_QUEUE_MAX];
    uint8_t queue_head;
    uint8_t queue_tail;
    uint8_t queue_count;
} ps_evdev;

/* Finds a touch event device reporting ABS or MT axes; NULL when absent. */
const char *ps_evdev_discover(char *path, size_t capacity);
/* Opens and configures a touch device; NULL path auto-discovers. */
ps_err_t ps_evdev_open(ps_evdev *dev, const char *path, int32_t rotation);
/* Sets logical screen size and recomputes the current point. */
void ps_evdev_set_screen(ps_evdev *dev, int32_t width, int32_t height);
/* Updates rotation live; accepts 0/90/180/270 and recomputes current point. */
bool ps_evdev_set_rotation(ps_evdev *dev, int32_t rotation);
/* Applies calibration bounds; NULL or zero bounds restore the hardware bounds. */
ps_err_t ps_evdev_set_calibration(ps_evdev *dev, const ps_touch_cal *cal);
/* Scales and rotates one raw sample into clamped logical coordinates. */
void ps_touch_transform(int32_t raw_x, int32_t raw_y, const ps_touch_cal *cal, int32_t rotation,
                        int32_t width, int32_t height, int32_t *out_x, int32_t *out_y);
/* Reads the next queued event; 1 = event, 0 = none, -1 = device error. */
int ps_evdev_read(ps_evdev *dev, ps_touch_event *event);
void ps_evdev_close(ps_evdev *dev);

#endif /* PS_EVDEV_H */

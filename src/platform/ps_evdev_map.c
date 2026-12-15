/*
 * Purpose: Discovers touch devices and scales/rotates raw axes into UI space.
 * Ownership: Operates on the caller's ps_evdev; opens one non-blocking fd.
 * Threading: Single-owner; discovery/open may block only on device ioctls.
 * Lifetime: No allocation; calibration bounds live in ps_evdev.
 * Related: platform/ps_evdev.c, platform/ps_evdev.h, tests/test_platform.c.
 */
#include "platform/ps_evdev.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define PS_EVDEV_BITS(max) (((max) / (int)(8 * sizeof(unsigned long))) + 1)

static bool bit_set(const unsigned long *bits, int bit) {
    return (bits[bit / (int)(8 * sizeof(unsigned long))] &
            (1UL << (bit % (int)(8 * sizeof(unsigned long))))) != 0;
}

static bool touch_capable(int fd, bool *has_mt) {
    unsigned long ev_bits[PS_EVDEV_BITS(EV_MAX)] = {0};
    unsigned long abs_bits[PS_EVDEV_BITS(ABS_MAX)] = {0};
    unsigned long key_bits[PS_EVDEV_BITS(KEY_MAX)] = {0};
    bool single;
    bool multi;
    bool tracking;
    if (ioctl(fd, EVIOCGBIT(0, sizeof(ev_bits)), ev_bits) < 0 || !bit_set(ev_bits, EV_ABS) ||
        ioctl(fd, EVIOCGBIT(EV_ABS, sizeof(abs_bits)), abs_bits) < 0) {
        return false;
    }
    single = bit_set(abs_bits, ABS_X) && bit_set(abs_bits, ABS_Y);
    multi = bit_set(abs_bits, ABS_MT_POSITION_X) && bit_set(abs_bits, ABS_MT_POSITION_Y);
    tracking = bit_set(abs_bits, ABS_MT_TRACKING_ID);
    {
        bool has_button = ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(key_bits)), key_bits) >= 0 &&
                          bit_set(key_bits, BTN_TOUCH);
        if ((!single && !multi) || (!tracking && !has_button)) {
            return false;
        }
    }
    *has_mt = multi;
    return true;
}

const char *ps_evdev_discover(char *path, size_t capacity) {
    int32_t index;
    if (path == NULL || capacity < 20) {
        return NULL;
    }
    for (index = 0; index < 32; index++) {
        bool has_mt = false;
        int fd;
        snprintf(path, capacity, "/dev/input/event%d", index);
        fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) {
            continue;
        }
        if (touch_capable(fd, &has_mt)) {
            close(fd);
            return path;
        }
        close(fd);
    }
    return NULL;
}

static bool read_bounds(int fd, int32_t axis, int32_t *minimum, int32_t *maximum) {
    struct input_absinfo info;
    memset(&info, 0, sizeof(info));
    if (ioctl(fd, EVIOCGABS(axis), &info) != 0) {
        int saved_errno = errno;
        fprintf(stderr, "picoscreen: touch EVIOCGABS axis %d failed: %s\n", (int)axis,
                strerror(saved_errno));
        return false;
    }
    *minimum = info.minimum;
    *maximum = info.maximum;
    return true;
}

ps_err_t ps_evdev_open(ps_evdev *dev, const char *path, int32_t rotation) {
    char discovered[PS_EVDEV_PATH_MAX];
    ps_touch_cal cal;
    bool has_mt = false;
    bool bounds_ok;
    int fd;
    if (dev == NULL || (rotation != 0 && rotation != 90 && rotation != 180 && rotation != 270)) {
        return PS_ERR_INVALID;
    }
    memset(dev, 0, sizeof(*dev));
    dev->fd = -1;
    dev->rotation = rotation;
    if (path == NULL || path[0] == '\0') {
        path = ps_evdev_discover(discovered, sizeof(discovered));
        if (path == NULL) {
            return PS_ERR_IO;
        }
    }
    fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        return PS_ERR_IO;
    }
    if (!touch_capable(fd, &has_mt)) {
        close(fd);
        return PS_ERR_UNSUPPORTED;
    }
    memset(&cal, 0, sizeof(cal));
    if (has_mt) {
        bounds_ok = read_bounds(fd, ABS_MT_POSITION_X, &cal.min_x, &cal.max_x) &&
                    read_bounds(fd, ABS_MT_POSITION_Y, &cal.min_y, &cal.max_y);
    } else {
        bounds_ok = read_bounds(fd, ABS_X, &cal.min_x, &cal.max_x) &&
                    read_bounds(fd, ABS_Y, &cal.min_y, &cal.max_y);
    }
    if (!bounds_ok) {
        close(fd);
        memset(dev, 0, sizeof(*dev));
        dev->fd = -1;
        dev->rotation = rotation;
        return PS_ERR_IO;
    }
    dev->fd = fd;
    dev->has_mt = has_mt;
    dev->cal = cal;
    return PS_OK;
}

static int32_t scale_axis(int32_t raw, int32_t minimum, int32_t maximum, int32_t extent) {
    int64_t scaled;
    if (extent <= 1 || maximum <= minimum) {
        return 0;
    }
    if (raw <= minimum) {
        return 0;
    }
    if (raw >= maximum) {
        return extent - 1;
    }
    scaled = ((int64_t)raw - (int64_t)minimum) * (int64_t)(extent - 1);
    return (int32_t)(scaled / ((int64_t)maximum - (int64_t)minimum));
}

static int32_t clamp_coord(int32_t value, int32_t extent) {
    if (value < 0) {
        return 0;
    }
    if (value >= extent) {
        return extent > 0 ? extent - 1 : 0;
    }
    return value;
}

void ps_touch_transform(int32_t raw_x, int32_t raw_y, const ps_touch_cal *cal, int32_t rotation,
                        int32_t width, int32_t height, int32_t *out_x, int32_t *out_y) {
    int32_t phys_w, phys_h, px, py, lx, ly;
    if (out_x == NULL || out_y == NULL) {
        return;
    }
    if (cal == NULL || width <= 0 || height <= 0) {
        *out_x = 0;
        *out_y = 0;
        return;
    }
    if (rotation == 90 || rotation == 270) {
        phys_w = height;
        phys_h = width;
    } else {
        phys_w = width;
        phys_h = height;
    }
    px = scale_axis(raw_x, cal->min_x, cal->max_x, phys_w);
    py = scale_axis(raw_y, cal->min_y, cal->max_y, phys_h);
    switch (rotation) {
    case 90:
        lx = py;
        ly = height - 1 - px;
        break;
    case 180:
        lx = width - 1 - px;
        ly = height - 1 - py;
        break;
    case 270:
        lx = width - 1 - py;
        ly = px;
        break;
    default:
        lx = px;
        ly = py;
        break;
    }
    *out_x = clamp_coord(lx, width);
    *out_y = clamp_coord(ly, height);
}

static void recompute_current(ps_evdev *dev) {
    if (dev->have_x && dev->have_y) {
        ps_touch_transform(dev->raw_x, dev->raw_y, &dev->cal, dev->rotation, dev->width,
                           dev->height, &dev->x, &dev->y);
        if (dev->have_stable) {
            dev->stable_x = dev->x;
            dev->stable_y = dev->y;
        }
    }
}

void ps_evdev_set_screen(ps_evdev *dev, int32_t width, int32_t height) {
    if (dev == NULL) {
        return;
    }
    dev->width = width;
    dev->height = height;
    recompute_current(dev);
}

bool ps_evdev_set_rotation(ps_evdev *dev, int32_t rotation) {
    if (dev == NULL || (rotation != 0 && rotation != 90 && rotation != 180 && rotation != 270)) {
        return false;
    }
    dev->rotation = rotation;
    recompute_current(dev);
    return true;
}

ps_err_t ps_evdev_set_calibration(ps_evdev *dev, const ps_touch_cal *cal) {
    if (dev == NULL) {
        return PS_ERR_INVALID;
    }
    if (cal == NULL || (cal->min_x == 0 && cal->max_x == 0 && cal->min_y == 0 && cal->max_y == 0)) {
        memset(&dev->cal, 0, sizeof(dev->cal));
        recompute_current(dev);
        return PS_OK;
    }
    if (cal->max_x <= cal->min_x || cal->max_y <= cal->min_y) {
        return PS_ERR_INVALID;
    }
    dev->cal = *cal;
    recompute_current(dev);
    return PS_OK;
}

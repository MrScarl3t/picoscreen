/*
 * Purpose: Discovers and decodes evdev touch (single and MT Type A/B) input.
 * Ownership: Opens one non-blocking fd inside the caller's ps_evdev.
 * Threading: Single-owner, poll-driven; never blocks after open.
 * Lifetime: No allocation; bounds live in the caller's struct.
 * Related: platform/ps_evdev.h, app/ps_app.c, tests/test_platform.c.
 */
#include "platform/ps_evdev.h"

#include <errno.h>
#include <linux/input.h>
#include <string.h>
#include <unistd.h>

#define PS_EVDEV_JITTER_PX 4

/* Bounded event-transition FIFO: a DOWN is never overwritten by a MOVE, and
 * overflow drops the oldest entry so the latest RELEASE is always preserved. */
static ps_touch_event *queue_at(ps_evdev *dev, uint8_t offset) {
    return &dev->queue[(dev->queue_head + offset) % PS_EVDEV_QUEUE_MAX];
}

static void queue_reset(ps_evdev *dev) {
    dev->queue_head = 0;
    dev->queue_tail = 0;
    dev->queue_count = 0;
}

static void queue_drop_head(ps_evdev *dev) {
    dev->queue_head = (uint8_t)((dev->queue_head + 1u) % PS_EVDEV_QUEUE_MAX);
    dev->queue_count--;
}

static void queue_make_room(ps_evdev *dev) {
    bool pressed;
    if (dev->queue_count < PS_EVDEV_QUEUE_MAX) {
        return;
    }
    pressed = queue_at(dev, 0)->pressed;
    queue_drop_head(dev);
    if (!pressed) {
        return;
    }
    while (dev->queue_count > 0 && queue_at(dev, 0)->pressed) {
        queue_drop_head(dev);
    }
    if (dev->queue_count > 0 && !queue_at(dev, 0)->pressed) {
        queue_drop_head(dev);
    }
}

static void queue_append(ps_evdev *dev, const ps_touch_event *event) {
    queue_make_room(dev);
    dev->queue[dev->queue_tail] = *event;
    dev->queue_tail = (uint8_t)((dev->queue_tail + 1u) % PS_EVDEV_QUEUE_MAX);
    dev->queue_count++;
}

static void queue_push(ps_evdev *dev, bool pressed, int32_t x, int32_t y, int32_t raw_x,
                       int32_t raw_y) {
    ps_touch_event event = {pressed, x, y, raw_x, raw_y};
    if (dev->queue_count > 0) {
        ps_touch_event *tail = queue_at(dev, (uint8_t)(dev->queue_count - 1u));
        if (tail->pressed == event.pressed) {
            if (!event.pressed) {
                *tail = event;
                return;
            }
            if (dev->queue_count >= 2 && queue_at(dev, (uint8_t)(dev->queue_count - 2u))->pressed) {
                *tail = event;
                return;
            }
            if (tail->x == event.x && tail->y == event.y) {
                return;
            }
        }
    }
    queue_append(dev, &event);
}

static bool queue_pop(ps_evdev *dev, ps_touch_event *event) {
    if (dev->queue_count == 0) {
        return false;
    }
    *event = dev->queue[dev->queue_head];
    dev->queue_head = (uint8_t)((dev->queue_head + 1u) % PS_EVDEV_QUEUE_MAX);
    dev->queue_count--;
    return true;
}

static bool far_enough(int32_t ax, int32_t ay, int32_t bx, int32_t by) {
    int64_t dx = (int64_t)ax - (int64_t)bx;
    int64_t dy = (int64_t)ay - (int64_t)by;
    return dx * dx + dy * dy >= (int64_t)PS_EVDEV_JITTER_PX * PS_EVDEV_JITTER_PX;
}

static void reset_touch_state(ps_evdev *dev) {
    memset(dev->slot_down, 0, sizeof(dev->slot_down));
    memset(dev->slot_have_x, 0, sizeof(dev->slot_have_x));
    memset(dev->slot_have_y, 0, sizeof(dev->slot_have_y));
    dev->primary_slot = -1;
    dev->btn_down = false;
    dev->slot = 0;
    dev->raw_x = 0;
    dev->raw_y = 0;
    dev->have_x = false;
    dev->have_y = false;
    dev->pressed = false;
    dev->x = 0;
    dev->y = 0;
    dev->stable_x = 0;
    dev->stable_y = 0;
    dev->have_stable = false;
    dev->resync = false;
}

static void fail_device(ps_evdev *dev) {
    if (dev->fd >= 0) {
        close(dev->fd);
    }
    dev->fd = -1;
    queue_reset(dev);
    reset_touch_state(dev);
}

static void update_state(ps_evdev *dev) {
    int32_t index;
    int32_t tx = dev->x;
    int32_t ty = dev->y;
    bool mt_down = false;
    bool was_pressed = dev->pressed;
    for (index = 0; index < PS_EVDEV_SLOTS; index++) {
        mt_down = mt_down || dev->slot_down[index];
    }
    dev->pressed = dev->btn_down || mt_down;
    if (dev->type_b) {
        if (!was_pressed || dev->primary_slot < 0 || !dev->slot_down[dev->primary_slot]) {
            dev->primary_slot = -1;
            for (index = 0; index < PS_EVDEV_SLOTS; index++) {
                if (dev->slot_down[index]) {
                    dev->primary_slot = index;
                    break;
                }
            }
        }
        if (dev->primary_slot >= 0) {
            index = dev->primary_slot;
            dev->raw_x = dev->slot_x[index];
            dev->raw_y = dev->slot_y[index];
            dev->have_x = dev->slot_have_x[index];
            dev->have_y = dev->slot_have_y[index];
        }
    }
    if (dev->have_x && dev->have_y) {
        ps_touch_transform(dev->raw_x, dev->raw_y, &dev->cal, dev->rotation, dev->width,
                           dev->height, &tx, &ty);
        if (dev->pressed) {
            if (!was_pressed || !dev->have_stable) {
                dev->stable_x = tx;
                dev->stable_y = ty;
                dev->have_stable = true;
            } else if (far_enough(tx, ty, dev->stable_x, dev->stable_y)) {
                dev->stable_x = tx;
                dev->stable_y = ty;
            }
            dev->x = dev->stable_x;
            dev->y = dev->stable_y;
        } else {
            if (dev->have_stable && far_enough(tx, ty, dev->stable_x, dev->stable_y)) {
                dev->stable_x = tx;
                dev->stable_y = ty;
            }
            dev->x = dev->have_stable ? dev->stable_x : tx;
            dev->y = dev->have_stable ? dev->stable_y : ty;
        }
    }
}

int ps_evdev_read(ps_evdev *dev, ps_touch_event *event) {
    struct input_event events[64];
    ssize_t got;
    size_t count, index;
    if (dev == NULL || event == NULL || dev->fd < 0) {
        return -1;
    }
    if (queue_pop(dev, event)) {
        return 1;
    }
    do {
        got = read(dev->fd, events, sizeof(events));
    } while (got < 0 && errno == EINTR);
    if (got < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return 0;
        }
        fail_device(dev);
        return -1;
    }
    if (got == 0) {
        fail_device(dev);
        return -1;
    }
    count = (size_t)got / sizeof(events[0]);
    for (index = 0; index < count; index++) {
        const struct input_event *item = &events[index];
        if (dev->resync) {
            if (item->type == EV_SYN && item->code == SYN_REPORT) {
                dev->resync = false;
            }
            continue;
        }
        if (item->type == EV_SYN && item->code == SYN_DROPPED) {
            ps_touch_event release = {false, dev->x, dev->y, dev->raw_x, dev->raw_y};
            reset_touch_state(dev);
            queue_reset(dev);
            queue_append(dev, &release);
            dev->resync = true;
            continue;
        }
        if (item->type == EV_ABS) {
            if (item->code == ABS_MT_POSITION_X || (!dev->has_mt && item->code == ABS_X)) {
                if (dev->type_b) {
                    if (dev->slot >= 0 && dev->slot < PS_EVDEV_SLOTS) {
                        dev->slot_x[dev->slot] = item->value;
                        dev->slot_have_x[dev->slot] = true;
                    }
                } else {
                    dev->raw_x = item->value;
                    dev->have_x = true;
                }
            } else if (item->code == ABS_MT_POSITION_Y || (!dev->has_mt && item->code == ABS_Y)) {
                if (dev->type_b) {
                    if (dev->slot >= 0 && dev->slot < PS_EVDEV_SLOTS) {
                        dev->slot_y[dev->slot] = item->value;
                        dev->slot_have_y[dev->slot] = true;
                    }
                } else {
                    dev->raw_y = item->value;
                    dev->have_y = true;
                }
            } else if (item->code == ABS_MT_SLOT) {
                dev->type_b = true;
                if (item->value >= 0 && item->value < PS_EVDEV_SLOTS) {
                    dev->slot = item->value;
                } else {
                    dev->slot = PS_EVDEV_SLOTS;
                }
            } else if (item->code == ABS_MT_TRACKING_ID) {
                if (dev->slot >= 0 && dev->slot < PS_EVDEV_SLOTS) {
                    dev->slot_down[dev->slot] = item->value >= 0;
                }
            }
        } else if (item->type == EV_KEY && item->code == BTN_TOUCH) {
            dev->btn_down = item->value != 0;
            if (!dev->btn_down) {
                memset(dev->slot_down, 0, sizeof(dev->slot_down));
            }
        } else if (item->type == EV_SYN && item->code == SYN_REPORT) {
            update_state(dev);
            queue_push(dev, dev->pressed, dev->x, dev->y, dev->raw_x, dev->raw_y);
        }
    }
    if (queue_pop(dev, event)) {
        return 1;
    }
    return 0;
}

void ps_evdev_close(ps_evdev *dev) {
    if (dev == NULL) {
        return;
    }
    if (dev->fd >= 0) {
        close(dev->fd);
    }
    memset(dev, 0, sizeof(*dev));
    dev->fd = -1;
}

/*
 * Purpose: Exercises touch protocol detection and durable display readiness.
 * Ownership: Owns synthetic input, a memory framebuffer, and a temporary update directory.
 * Threading: Single-threaded; syscall substitutes are scoped to one test.
 * Lifetime: No printer or external service is contacted.
 * Related: platform/ps_evdev_map.c, app/ps_app_loop.c, app/ps_app_display.c.
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "app/ps_app_internal.h"
#include "ps_test_util.h"
#include "test_platform_internal.h"

static unsigned touch_protocol;
static bool fb_mock_active;
static struct fb_var_screeninfo fb_mock_var;
static struct fb_fix_screeninfo fb_mock_fix;
static bool fail_next_poll;

int __real_ioctl(int fd, unsigned long request, ...);

static void set_capability(unsigned long *bits, unsigned bit) {
    const unsigned word_bits = 8 * sizeof(bits[0]);
    bits[bit / word_bits] |= 1UL << (bit % word_bits);
}

int __wrap_ioctl(int fd, unsigned long request, ...) {
    va_list args;
    va_start(args, request);
    if (request == FBIOBLANK) {
        int blank = va_arg(args, int);
        va_end(args);
        return __real_ioctl(fd, request, blank);
    }
    void *result = va_arg(args, void *);
    va_end(args);
    if (fb_mock_active && _IOC_NR(request) == _IOC_NR(FBIOGET_VSCREENINFO)) {
        *(struct fb_var_screeninfo *)result = fb_mock_var;
        return 0;
    }
    if (fb_mock_active && _IOC_NR(request) == _IOC_NR(FBIOGET_FSCREENINFO)) {
        *(struct fb_fix_screeninfo *)result = fb_mock_fix;
        return 0;
    }
    if (touch_protocol == 0) {
        return __real_ioctl(fd, request, result);
    }
    switch (_IOC_NR(request)) {
    case _IOC_NR(EVIOCGBIT(0, 0)):
        set_capability(result, EV_ABS);
        return 0;
    case _IOC_NR(EVIOCGBIT(EV_ABS, 0)):
        set_capability(result, ABS_MT_POSITION_X);
        set_capability(result, ABS_MT_POSITION_Y);
        if (touch_protocol == 2) {
            set_capability(result, ABS_MT_TRACKING_ID);
            set_capability(result, ABS_MT_SLOT);
        }
        return 0;
    case _IOC_NR(EVIOCGBIT(EV_KEY, 0)):
        set_capability(result, BTN_TOUCH);
        return 0;
    case _IOC_NR(EVIOCGABS(ABS_MT_POSITION_X)):
    case _IOC_NR(EVIOCGABS(ABS_MT_POSITION_Y)):
        *(struct input_absinfo *)result = (struct input_absinfo){.maximum = 4095};
        return 0;
    case _IOC_NR(EVIOCGABS(ABS_MT_SLOT)):
        *(struct input_absinfo *)result = (struct input_absinfo){.maximum = touch_protocol == 2};
        return 0;
    default:
        errno = ENOTTY;
        return -1;
    }
}

static void test_evdev_protocols(void) {
    static const struct input_event frames[][8] = {
        {{.type = EV_KEY, .code = BTN_TOUCH, .value = 1},
         {.type = EV_ABS, .code = ABS_MT_POSITION_X, .value = 1000},
         {.type = EV_ABS, .code = ABS_MT_POSITION_Y, .value = 2000},
         {.type = EV_SYN, .code = SYN_REPORT}},
        {{.type = EV_ABS, .code = ABS_MT_SLOT, .value = 1},
         {.type = EV_ABS, .code = ABS_MT_TRACKING_ID, .value = 42},
         {.type = EV_ABS, .code = ABS_MT_POSITION_X, .value = 1000},
         {.type = EV_ABS, .code = ABS_MT_POSITION_Y, .value = 2000},
         {.type = EV_SYN, .code = SYN_REPORT}},
        {{.type = EV_ABS, .code = ABS_MT_SLOT, .value = 0},
         {.type = EV_ABS, .code = ABS_MT_TRACKING_ID, .value = 43},
         {.type = EV_ABS, .code = ABS_MT_POSITION_X, .value = 3000},
         {.type = EV_ABS, .code = ABS_MT_POSITION_Y, .value = 4000},
         {.type = EV_SYN, .code = SYN_REPORT}},
        {{.type = EV_ABS, .code = ABS_MT_SLOT, .value = 1},
         {.type = EV_ABS, .code = ABS_MT_TRACKING_ID, .value = -1},
         {.type = EV_SYN, .code = SYN_REPORT}},
    };
    static const size_t frame_sizes[] = {4, 5, 5, 3};
    for (unsigned protocol = 1; protocol <= 2; protocol++) {
        ps_evdev dev;
        ps_touch_event event;
        int pipe_fds[2];
        touch_protocol = protocol;
        ps_err_t opened = ps_evdev_open(&dev, "/dev/null", 0);
        touch_protocol = 0;
        PS_CHECK(opened == PS_OK);
        if (opened != PS_OK)
            return;
        PS_CHECK(dev.has_mt && dev.type_b == (protocol == 2));
        close(dev.fd);
        int result = pipe(pipe_fds);
        PS_CHECK(result == 0);
        if (result != 0)
            return;
        dev.fd = pipe_fds[0];
        PS_CHECK(fcntl(dev.fd, F_SETFL, O_NONBLOCK) == 0);
        ps_evdev_set_screen(&dev, 800, 480);

        size_t first = protocol == 1 ? 0 : 1;
        size_t end = protocol == 1 ? 1 : 4;
        for (size_t i = first; i < end; i++) {
            size_t bytes = frame_sizes[i] * sizeof(frames[i][0]);
            PS_CHECK(write(pipe_fds[1], frames[i], bytes) == (ssize_t)bytes);
            int read_count = ps_evdev_read(&dev, &event);
            PS_CHECK(read_count == 1);
            if (read_count == 1) {
                PS_CHECK(event.pressed && event.raw_x == (i == 3 ? 3000 : 1000) &&
                         event.raw_y == (i == 3 ? 4000 : 2000));
            }
            if (protocol == 2)
                PS_CHECK(dev.primary_slot == (i == 3 ? 0 : 1));
        }
        ps_evdev_close(&dev);
        close(pipe_fds[1]);
    }
}

static const char *display_executable;
static bool short_write;
static bool fail_file_sync;
static bool fail_directory_sync;
static unsigned file_syncs;
static unsigned directory_syncs;

ssize_t __real_readlink(const char *path, char *out, size_t cap);
ssize_t __real_write(int fd, const void *buf, size_t count);
int __real_fsync(int fd);

ssize_t __wrap_readlink(const char *path, char *out, size_t cap) {
    if (display_executable && strcmp(path, "/proc/self/exe") == 0) {
        size_t count = strlen(display_executable);
        if (count > cap)
            count = cap;
        memcpy(out, display_executable, count);
        return (ssize_t)count;
    }
    return __real_readlink(path, out, cap);
}

ssize_t __wrap_write(int fd, const void *buf, size_t count) {
    if (display_executable && short_write && count > 1) {
        short_write = false;
        count = 1;
    }
    return __real_write(fd, buf, count);
}

int __wrap_fsync(int fd) {
    if (display_executable) {
        struct stat st;
        if (fstat(fd, &st) == 0) {
            bool directory = S_ISDIR(st.st_mode);
            if (directory)
                directory_syncs++;
            else
                file_syncs++;
            if (directory ? fail_directory_sync : fail_file_sync) {
                errno = EIO;
                return -1;
            }
        }
    }
    return __real_fsync(fd);
}

static void test_display_ready_durable(void) {
    char base[] = "/tmp/picoscreen-ready-XXXXXX";
    if (!mkdtemp(base)) {
        PS_CHECK(false);
        return;
    }
    char lock[128], executable[128], state[192], marker[192], temporary[192];
    snprintf(lock, sizeof(lock), "%s/.picoscreen-install.lock", base);
    snprintf(executable, sizeof(executable), "%s/picoscreen", base);
    snprintf(state, sizeof(state), "%s/restart-state.json", lock);
    snprintf(marker, sizeof(marker), "%s/display-ready", lock);
    snprintf(temporary, sizeof(temporary), "%s/display-ready.%ld", lock, (long)getpid());
    PS_CHECK(mkdir(lock, 0700) == 0);
    int fd = open(state, O_WRONLY | O_CREAT | O_EXCL, 0600);
    PS_CHECK(fd >= 0);
    if (fd >= 0)
        close(fd);

    lv_init();
    ps_app app = {0};
    PS_CHECK(ps_fbdev_open_memory(&app.fb, 64, 32) == PS_OK);
    app.fb.fd = open("/dev/null", O_RDWR);
    PS_CHECK(app.fb.fd >= 0);
    PS_CHECK(ps_app_display_init(&app) == PS_OK);
    if (app.display) {
        app.fb.mem_owned = false;
        display_executable = executable;
        short_write = true;
        fail_file_sync = true;
        lv_refr_now(app.display);
        PS_CHECK(!short_write && file_syncs == 1 && directory_syncs == 0);
        PS_CHECK(!app.display_ready && access(marker, F_OK) == -1 && errno == ENOENT);
        PS_CHECK(access(temporary, F_OK) == -1 && errno == ENOENT);

        fail_file_sync = false;
        fail_directory_sync = true;
        lv_obj_invalidate(lv_display_get_screen_active(app.display));
        lv_refr_now(app.display);
        PS_CHECK(file_syncs == 2 && directory_syncs == 1);
        PS_CHECK(!app.display_ready && access(marker, F_OK) == -1 && errno == ENOENT);
        PS_CHECK(access(temporary, F_OK) == -1 && errno == ENOENT);

        fail_directory_sync = false;
        short_write = true;
        lv_obj_invalidate(lv_display_get_screen_active(app.display));
        lv_refr_now(app.display);
        PS_CHECK(!short_write && file_syncs == 3 && directory_syncs == 2);
        PS_CHECK(app.display_ready);
        display_executable = NULL;
        app.fb.mem_owned = true;
        lv_display_delete(app.display);
    }
    ps_app_display_free(&app);
    ps_fbdev_close(&app.fb);
    lv_deinit();

    char expected[48], actual[48] = {0};
    int length = snprintf(expected, sizeof(expected), "%ld\n", (long)getpid());
    fd = open(marker, O_RDONLY);
    PS_CHECK(fd >= 0);
    if (fd >= 0) {
        PS_CHECK(read(fd, actual, sizeof(actual)) == length &&
                 memcmp(expected, actual, (size_t)length) == 0);
        close(fd);
    }
    unlink(marker);
    unlink(temporary);
    unlink(state);
    rmdir(lock);
    rmdir(base);
}

static short expected_ws_events;
enum { SIM_WS_FD = 1000000 };
int __real_poll(struct pollfd *fds, nfds_t count, int timeout);

int __wrap_poll(struct pollfd *fds, nfds_t count, int timeout) {
    if (fail_next_poll) {
        fail_next_poll = false;
        errno = EIO;
        return -1;
    }
    if (expected_ws_events == 0)
        return __real_poll(fds, count, timeout);
    unsigned matching = 0;
    for (nfds_t i = 0; i < count; i++)
        if (fds[i].fd == SIM_WS_FD && fds[i].events == expected_ws_events)
            matching++;
    PS_CHECK(matching == 1);
    errno = EIO;
    return -1;
}

static void test_ws_poll(void) {
    ps_app app = {.bench = true, .session_ready = true, .display_dark = true};
    app.power.state = PS_POWER_OFF;
    ps_ws *ws = &app.session.ws;
    ws->fd = SIM_WS_FD;
    expected_ws_events = POLLIN | POLLOUT;
    ws->state = PS_WS_CONNECTING;
    PS_CHECK(ps_app_loop(&app) == PS_ERR_IO);
    ws->state = PS_WS_HANDSHAKING;
    PS_CHECK(ps_app_loop(&app) == PS_ERR_IO);
    ws->read_stage = true;
    expected_ws_events = POLLIN;
    PS_CHECK(ps_app_loop(&app) == PS_ERR_IO);
    ws->state = PS_WS_OPEN;
    ws->tx_len = 2;
    expected_ws_events = POLLIN | POLLOUT;
    PS_CHECK(ps_app_loop(&app) == PS_ERR_IO);
    expected_ws_events = 0;
}

static void test_fbdev_stride_validation(void) {
    ps_fbdev fb;
    memset(&fb_mock_var, 0, sizeof(fb_mock_var));
    memset(&fb_mock_fix, 0, sizeof(fb_mock_fix));
    fb_mock_var.bits_per_pixel = 32;
    fb_mock_var.xres = 800;
    fb_mock_var.yres = 480;
    fb_mock_var.red.offset = 16;
    fb_mock_var.red.length = 8;
    fb_mock_var.green.offset = 8;
    fb_mock_var.green.length = 8;
    fb_mock_var.blue.offset = 0;
    fb_mock_var.blue.length = 8;
    fb_mock_fix.line_length = 3200;
    fb_mock_fix.smem_len = 3200u * 480u;
    fb_mock_active = true;
    PS_CHECK(ps_fbdev_open(&fb, "/dev/null", 0) == PS_OK);
    PS_CHECK(fb.stride == 3200);
    ps_fbdev_close(&fb);
    fb_mock_fix.line_length = (uint32_t)INT32_MAX + 1u;
    PS_CHECK(ps_fbdev_open(&fb, "/dev/null", 0) == PS_ERR_UNSUPPORTED);
    fb_mock_fix.line_length = (1u << 20) + 4u;
    PS_CHECK(ps_fbdev_open(&fb, "/dev/null", 0) == PS_ERR_UNSUPPORTED);
    fb_mock_fix.line_length = 3199;
    PS_CHECK(ps_fbdev_open(&fb, "/dev/null", 0) == PS_ERR_UNSUPPORTED);
    fb_mock_fix.line_length = 3200;
    fb_mock_fix.smem_len = 100;
    PS_CHECK(ps_fbdev_open(&fb, "/dev/null", 0) == PS_ERR_UNSUPPORTED);
    fb_mock_active = false;
}

static void test_flush_cb(lv_display_t *display, const lv_area_t *area, uint8_t *pixels) {
    (void)area;
    (void)pixels;
    lv_display_flush_ready(display);
}

static void test_delayed_touch_indev(void) {
    static uint8_t draw[320 * 10 * 2];
    ps_app app;
    lv_display_t *display;
    init_test_app(&app);
    lv_init();
    display = lv_display_create(320, 240);
    PS_CHECK(display != NULL);
    if (display == NULL) {
        lv_deinit();
        return;
    }
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, draw, NULL, sizeof(draw), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, test_flush_cb);
    app.display = display;
    app.fb.width = 320;
    app.fb.height = 240;
    snprintf(app.options.touch_path, sizeof(app.options.touch_path), "/dev/null");
    app.touch_ready = false;
    app.touch_retry_ms = 0;
    app.bench = false;
    touch_protocol = 1;
    fail_next_poll = true;
    PS_CHECK(ps_app_loop(&app) == PS_ERR_IO);
    touch_protocol = 0;
    PS_CHECK(app.touch_ready);
    PS_CHECK(app.indev != NULL);
    if (app.indev != NULL)
        PS_CHECK(lv_indev_get_read_cb(app.indev) != NULL);
    ps_app_touch_disable(&app);
    PS_CHECK(!app.touch_ready && app.indev == NULL);
    app.touch_retry_ms = 0;
    touch_protocol = 1;
    fail_next_poll = true;
    PS_CHECK(ps_app_loop(&app) == PS_ERR_IO);
    touch_protocol = 0;
    PS_CHECK(app.touch_ready && app.indev != NULL);
    ps_app_touch_disable(&app);
    ps_evdev_close(&app.touch);
    app.display = NULL;
    lv_display_delete(display);
    lv_deinit();
}

void test_platform_followups(void) {
    test_evdev_protocols();
    test_display_ready_durable();
    test_ws_poll();
    test_fbdev_stride_validation();
    test_delayed_touch_indev();
}

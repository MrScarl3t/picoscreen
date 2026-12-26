#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <stdarg.h>
#include <string.h>

#include "platform/ps_fbdev.h"
#include "ps_test_util.h"

static const char s_explicit_path[] = "/mock/framebuffer";
static struct fb_var_screeninfo s_format;
static unsigned s_blank_ioctl_calls;
static unsigned s_blank_sysfs_calls;

int __real_open(const char *path, int flags, ...);

int __wrap_open(const char *path, int flags, ...) {
    if (strcmp(path, s_explicit_path) == 0)
        return __real_open("/dev/null", flags);
    if (strcmp(path, "/sys/class/graphics/framebuffer/blank") == 0) {
        s_blank_sysfs_calls++;
        return __real_open("/dev/null", flags);
    }
    if (strcmp(path, "/dev/fb0") == 0 || strcmp(path, "/dev/fb1") == 0) {
        s_format.yres = strcmp(path, "/dev/fb0") == 0 ? 0 : 4;
        return __real_open("/dev/null", flags);
    }
    errno = ENOENT;
    return -1;
}

int __wrap_ioctl(int fd, unsigned long request, ...) {
    (void)fd;
    va_list args;
    if (request == FBIOGET_VSCREENINFO) {
        va_start(args, request);
        *va_arg(args, struct fb_var_screeninfo *) = s_format;
        va_end(args);
        return 0;
    }
    if (request == FBIOGET_FSCREENINFO) {
        va_start(args, request);
        *va_arg(args, struct fb_fix_screeninfo *) =
            (struct fb_fix_screeninfo){.line_length = 16, .smem_len = 64};
        va_end(args);
        return 0;
    }
    if (request == FBIOBLANK)
        s_blank_ioctl_calls++;
    errno = ENOTTY;
    return -1;
}

static void test_blank_fallback(void) {
    ps_fbdev fb;
    PS_CHECK(ps_fbdev_open(&fb, s_explicit_path, 0) == PS_OK);
    PS_CHECK(ps_fbdev_set_blank(&fb, true) && fb.blanked);
    PS_CHECK(ps_fbdev_set_blank(&fb, false) && !fb.blanked);
    ps_fbdev_close(&fb);
    PS_CHECK(s_blank_ioctl_calls == 1 && s_blank_sysfs_calls == 3);
    PS_CHECK(ps_fbdev_open(&fb, s_explicit_path, 0) == PS_OK);
    ps_fbdev_close(&fb);
    PS_CHECK(s_blank_ioctl_calls == 2 && s_blank_sysfs_calls == 4);
}

static void test_present_custom_channels(void) {
    ps_fbdev fb;
    const uint16_t pixels[] = {0x8410u, 0x001fu};
    PS_CHECK(ps_fbdev_open_memory_ex(&fb, 2, 1, 32, 0) == PS_OK);
    fb.r_off = 0;
    fb.r_len = 10;
    fb.g_off = 10;
    fb.g_len = 10;
    fb.b_off = 20;
    fb.b_len = 10;
    fb.a_off = 30;
    fb.a_len = 2;
    PS_CHECK(ps_fbdev_present(&fb, 0, 0, 1, 0, pixels, 2));
    uint32_t output[2];
    memcpy(output, fb.mem, sizeof(output));
    PS_CHECK(output[0] == (0xc0000000u | (528u << 20) | (520u << 10) | 528u));
    PS_CHECK(output[1] == (0xc0000000u | (1020u << 20)));
    ps_fbdev_close(&fb);
}

int main(void) {
    ps_fbdev fb;
    s_format = (struct fb_var_screeninfo){
        .xres = 4,
        .bits_per_pixel = 32,
        .red = {.offset = 16, .length = 8},
        .green = {.offset = 8, .length = 8},
        .blue = {.offset = 0, .length = 8},
    };
    PS_CHECK(ps_fbdev_open(&fb, s_explicit_path, 0) == PS_ERR_UNSUPPORTED);
    PS_CHECK(fb.fd == -1 && fb.mem == NULL);
    s_format.yres = 4;
    s_format.red.offset = UINT32_MAX;
    PS_CHECK(ps_fbdev_open(&fb, s_explicit_path, 0) == PS_ERR_UNSUPPORTED);
    PS_CHECK(fb.fd == -1 && fb.mem == NULL);

    char path[PS_FBDEV_PATH_MAX] = {0};
    s_format.red.offset = 16;
    PS_CHECK(ps_fbdev_discover(path, sizeof(path)) == path);
    PS_CHECK(strcmp(path, "/dev/fb1") == 0);
    test_blank_fallback();
    test_present_custom_channels();
    return ps_test_report("fbdev_format");
}

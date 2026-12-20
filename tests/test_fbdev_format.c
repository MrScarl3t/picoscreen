#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <stdarg.h>
#include <string.h>

#include "platform/ps_fbdev.h"
#include "ps_test_util.h"

static const char s_explicit_path[] = "/mock/framebuffer";
static struct fb_var_screeninfo s_format;

int __real_open(const char *path, int flags, ...);

int __wrap_open(const char *path, int flags, ...) {
    if (strcmp(path, s_explicit_path) == 0)
        return __real_open("/dev/null", flags);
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
    errno = ENOTTY;
    return -1;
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
    return ps_test_report("fbdev_format");
}

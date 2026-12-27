/*
 * Purpose: Discovers, maps, rotates, and flushes Linux framebuffer surfaces.
 * Ownership: Opens fds/mappings only inside the caller's ps_fbdev.
 * Threading: Single-owner; ioctl/mmap/write happen on the render thread.
 * Lifetime: Mapping ends at ps_fbdev_close; discovery uses caller buffers.
 * Related: platform/ps_fbdev.h, app/ps_app.c.
 */
#include "platform/ps_fbdev_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#define PS_FBDEV_MAX_LINE_LENGTH (1u << 20)

static bool format_supported(const struct fb_var_screeninfo *var);

const char *ps_fbdev_discover(char *path, size_t capacity) {
    int32_t index;
    if (path == NULL || capacity < 12) {
        return NULL;
    }
    for (index = 0; index < 32; index++) {
        struct fb_var_screeninfo var;
        int fd;
        snprintf(path, capacity, "/dev/fb%d", index);
        fd = open(path, O_RDWR | O_CLOEXEC);
        if (fd < 0) {
            continue;
        }
        if (ioctl(fd, FBIOGET_VSCREENINFO, &var) == 0 && format_supported(&var)) {
            close(fd);
            return path;
        }
        close(fd);
    }
    return NULL;
}

static bool format_supported(const struct fb_var_screeninfo *var) {
    if (var == NULL || var->xres == 0 || var->yres == 0) {
        return false;
    }
    if (var->bits_per_pixel == 16) {
        bool rgb565 = var->red.offset == 11 && var->green.offset == 5 && var->blue.offset == 0 &&
                      var->red.length == 5 && var->green.length == 6 && var->blue.length == 5;
        bool bgr565 = var->red.offset == 0 && var->green.offset == 5 && var->blue.offset == 11 &&
                      var->red.length == 5 && var->green.length == 6 && var->blue.length == 5;
        return rgb565 || bgr565;
    }
    if (var->bits_per_pixel == 32) {
        if (var->red.length == 0 || var->green.length == 0 || var->blue.length == 0) {
            return false;
        }
        if (var->red.offset >= 32 || var->green.offset >= 32 || var->blue.offset >= 32 ||
            var->red.length > 32 - var->red.offset || var->green.length > 32 - var->green.offset ||
            var->blue.length > 32 - var->blue.offset) {
            return false;
        }
        return true;
    }
    return false;
}

ps_err_t ps_fbdev_open(ps_fbdev *fb, const char *path, int32_t rotation) {
    char discovered[PS_FBDEV_PATH_MAX];
    struct fb_var_screeninfo var;
    struct fb_fix_screeninfo fix;
    size_t length;
    size_t path_len;
    void *mem;
    int fd;
    if (fb == NULL || !rotation_valid(rotation)) {
        return PS_ERR_INVALID;
    }
    memset(fb, 0, sizeof(*fb));
    fb->fd = -1;
    if (path == NULL || path[0] == '\0') {
        path = ps_fbdev_discover(discovered, sizeof(discovered));
        if (path == NULL) {
            return PS_ERR_IO;
        }
    }
    path_len = strlen(path);
    if (path_len >= sizeof(fb->path)) {
        return PS_ERR_INVALID;
    }
    fd = open(path, O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        return PS_ERR_IO;
    }
    if (ioctl(fd, FBIOGET_VSCREENINFO, &var) != 0 || ioctl(fd, FBIOGET_FSCREENINFO, &fix) != 0 ||
        !format_supported(&var)) {
        close(fd);
        return PS_ERR_UNSUPPORTED;
    }
    if (var.xres == 0 || var.yres == 0 || var.xres > 16384 || var.yres > 16384 ||
        fix.line_length > (uint32_t)INT32_MAX || fix.line_length > PS_FBDEV_MAX_LINE_LENGTH ||
        (uint64_t)fix.line_length < (uint64_t)var.xres * (uint64_t)(var.bits_per_pixel / 8u) ||
        (size_t)fix.line_length > SIZE_MAX / (size_t)var.yres) {
        close(fd);
        return PS_ERR_UNSUPPORTED;
    }
    length = (size_t)fix.line_length * (size_t)var.yres;
    if (length == 0 || (fix.smem_len != 0 && fix.smem_len < length)) {
        close(fd);
        return PS_ERR_UNSUPPORTED;
    }
    fb->fd = fd;
    /* Some drivers return zero, UINT32_MAX or pixel counts for millimetres. */
    if (var.width >= 10 && var.height >= 10 && var.width <= 1000 && var.height <= 1000 &&
        !(var.width == var.xres && var.height == var.yres)) {
        fb->reported_diagonal_tenths =
            (int32_t)(sqrt((double)var.width * var.width + (double)var.height * var.height) / 2.54 +
                      0.5);
    }
    fb->phys_w = (int32_t)var.xres;
    fb->phys_h = (int32_t)var.yres;
    fb->stride = (int32_t)fix.line_length;
    fb->bpp = (uint8_t)var.bits_per_pixel;
    fb->swap_rb = var.bits_per_pixel == 16 && var.red.offset == 0;
    fb->r_off = (uint8_t)var.red.offset;
    fb->r_len = (uint8_t)var.red.length;
    fb->g_off = (uint8_t)var.green.offset;
    fb->g_len = (uint8_t)var.green.length;
    fb->b_off = (uint8_t)var.blue.offset;
    fb->b_len = (uint8_t)var.blue.length;
    if (var.bits_per_pixel == 32 && var.transp.length > 0 && var.transp.offset < 32 &&
        var.transp.length <= 32 && var.transp.offset + var.transp.length <= 32 &&
        var.transp.offset + var.transp.length <= var.bits_per_pixel) {
        fb->a_off = (uint8_t)var.transp.offset;
        fb->a_len = (uint8_t)var.transp.length;
    }
    fb->rotation = rotation;
    set_logical_size(fb);
    memcpy(fb->path, path, path_len + 1);
    fb->smem_len = fix.smem_len;
    fb->mem_size = length;
    fb->mem_owned = false;
    /* Unrotated 32bpp fbdev avoids a resident mapping by writing rows via pwrite.
     * Rotated/slow jzfb (Creality K1 Max) mappings already report 0 Rss and keep mmap. */
    if (rotation == 0 && var.bits_per_pixel == 32) {
        fb->row_buf = malloc((size_t)var.xres * 4u);
        if (fb->row_buf != NULL) {
            fb->pwrite_mode = true;
            (void)ps_fbdev_set_blank(fb, false);
            return PS_OK;
        }
    }
    mem = mmap(NULL, length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (mem == MAP_FAILED) {
        close(fd);
        memset(fb, 0, sizeof(*fb));
        fb->fd = -1;
        return PS_ERR_IO;
    }
    fb->mem = mem;
    (void)ps_fbdev_set_blank(fb, false);
    return PS_OK;
}

bool ps_fbdev_fallback_mmap(ps_fbdev *fb) {
    size_t length;
    void *mem;
    if (fb == NULL || fb->fd <= 0) {
        return false;
    }
    if (fb->mem != NULL) {
        free(fb->row_buf);
        fb->row_buf = NULL;
        fb->pwrite_mode = false;
        return true;
    }
    if (fb->mem_owned) {
        return false;
    }
    if (fb->pwrite_mode) {
        free(fb->row_buf);
        fb->row_buf = NULL;
        fb->pwrite_mode = false;
    }
    if (fb->stride <= 0 || fb->phys_h <= 0) {
        return false;
    }
    length = (size_t)fb->stride * (size_t)fb->phys_h;
    if (length == 0 || (fb->smem_len != 0 && fb->smem_len < length)) {
        return false;
    }
    mem = mmap(NULL, length, PROT_READ | PROT_WRITE, MAP_SHARED, fb->fd, 0);
    if (mem == MAP_FAILED) {
        return false;
    }
    fb->mem = mem;
    fb->mem_size = length;
    return true;
}

bool ps_fbdev_pwrite_row(ps_fbdev *fb, int32_t y, int32_t x, const uint8_t *data, size_t bytes) {
    size_t offset;
    if (fb == NULL || fb->fd <= 0 || fb->stride <= 0 || data == NULL || y < 0 || x < 0 ||
        bytes == 0) {
        return false;
    }
    offset = (size_t)y * (size_t)fb->stride + (size_t)x * 4u;
    while (bytes > 0) {
        ssize_t wrote = pwrite(fb->fd, data, bytes, (off_t)offset);
        if (wrote < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        if (wrote == 0) {
            return false;
        }
        data += (size_t)wrote;
        bytes -= (size_t)wrote;
        offset += (size_t)wrote;
    }
    return true;
}

bool ps_fbdev_set_blank(ps_fbdev *fb, bool blanked) {
    char sysfs[PS_FBDEV_PATH_MAX + 32];
    const char *name;
    int fd;
    ssize_t wrote;
    if (fb == NULL || fb->fd <= 0) {
        return false;
    }
    if (!fb->blank_ioctl_unsupported) {
        if (ioctl(fb->fd, FBIOBLANK, blanked ? FB_BLANK_POWERDOWN : FB_BLANK_UNBLANK) == 0) {
            fb->blanked = blanked;
            return true;
        }
        fb->blank_ioctl_unsupported = errno == ENOTTY || errno == EOPNOTSUPP || errno == ENOSYS;
    }
    /* simpledrm keeps the sysfs knob usable even when FBIOBLANK is refused. */
    name = strrchr(fb->path, '/');
    if (name == NULL ||
        snprintf(sysfs, sizeof(sysfs), "/sys/class/graphics%s/blank", name) >= (int)sizeof(sysfs)) {
        return false;
    }
    fd = open(sysfs, O_WRONLY | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    wrote = write(fd, blanked ? "1" : "0", 1);
    close(fd);
    if (wrote != 1) {
        return false;
    }
    fb->blanked = blanked;
    return true;
}

void ps_fbdev_close(ps_fbdev *fb) {
    if (fb == NULL) {
        return;
    }
    if (fb->blanked) {
        (void)ps_fbdev_set_blank(fb, false);
    }
    if (fb->mem != NULL) {
        if (fb->mem_owned) {
            free(fb->mem);
        } else {
            munmap(fb->mem, fb->mem_size);
        }
    }
    free(fb->row_buf);
    if (fb->fd > 0) {
        close(fb->fd);
    }
    memset(fb, 0, sizeof(*fb));
    fb->fd = -1;
}

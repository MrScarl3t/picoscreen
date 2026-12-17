/*
 * Purpose: Discovers, maps, rotates, and flushes Linux framebuffer surfaces.
 * Ownership: Opens fds/mappings only inside the caller's ps_fbdev.
 * Threading: Single-owner; ioctl/mmap/write happen on the render thread.
 * Lifetime: Mapping ends at ps_fbdev_close; discovery uses caller buffers.
 * Related: platform/ps_fbdev.h, app/ps_app.c.
 */
#include "platform/ps_fbdev.h"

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

static bool rotation_valid(int32_t rotation) {
    return rotation == 0 || rotation == 90 || rotation == 180 || rotation == 270;
}

uint32_t ps_fbdev_alpha_bits(const ps_fbdev *fb) {
    uint32_t mask;
    if (fb == NULL || fb->bpp != 32 || fb->a_len == 0 || fb->a_off >= 32 || fb->a_len > 32 ||
        (uint32_t)fb->a_off + (uint32_t)fb->a_len > 32) {
        return 0;
    }
    mask = fb->a_len >= 32 ? UINT32_MAX : ((1u << fb->a_len) - 1u);
    return mask << fb->a_off;
}

static void set_logical_size(ps_fbdev *fb) {
    if (fb->rotation == 90 || fb->rotation == 270) {
        fb->width = fb->phys_h;
        fb->height = fb->phys_w;
    } else {
        fb->width = fb->phys_w;
        fb->height = fb->phys_h;
    }
}

bool ps_fbdev_set_rotation(ps_fbdev *fb, int32_t rotation) {
    if (fb == NULL || !rotation_valid(rotation)) {
        return false;
    }
    fb->rotation = rotation;
    set_logical_size(fb);
    return true;
}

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
        if (ioctl(fd, FBIOGET_VSCREENINFO, &var) == 0 &&
            (var.bits_per_pixel == 16 || var.bits_per_pixel == 32) && var.xres > 0 &&
            var.yres > 0) {
            close(fd);
            return path;
        }
        close(fd);
    }
    return NULL;
}

static bool format_supported(const struct fb_var_screeninfo *var) {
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
        if (var->red.offset + var->red.length > 32 || var->green.offset + var->green.length > 32 ||
            var->blue.offset + var->blue.length > 32) {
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
    if (strlen(path) >= sizeof(fb->path)) {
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
    if ((size_t)fix.line_length > SIZE_MAX / (size_t)var.yres ||
        fix.line_length < (uint32_t)var.xres * (var.bits_per_pixel / 8u) || var.xres > 16384 ||
        var.yres > 16384) {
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
    memcpy(fb->path, path, strlen(path) + 1);
    fb->smem_len = fix.smem_len;
    fb->mem_size = length;
    fb->mem_owned = false;
    /* Unrotated 32bpp fbdev avoids a resident mapping by writing rows via pwrite.
     * Rotated/slow jzfb (.141) mappings already report 0 Rss and keep mmap. */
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
        free(fb->row_buf);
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
    if (fb == NULL || fb->fd < 0) {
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
    if (fb == NULL || fb->fd < 0 || data == NULL || y < 0 || x < 0 || bytes == 0) {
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
    if (fb == NULL || fb->fd < 0) {
        return false;
    }
    if (ioctl(fb->fd, FBIOBLANK, blanked ? FB_BLANK_POWERDOWN : FB_BLANK_UNBLANK) == 0) {
        fb->blanked = blanked;
        return true;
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

ps_err_t ps_fbdev_open_memory_ex(ps_fbdev *fb, int32_t width, int32_t height, uint8_t bpp,
                                 int32_t rotation) {
    size_t bytes_per_pixel;
    size_t stride;
    size_t bytes;
    if (fb == NULL || width <= 0 || height <= 0 || (bpp != 16 && bpp != 32) ||
        !rotation_valid(rotation)) {
        return PS_ERR_INVALID;
    }
    bytes_per_pixel = bpp / 8u;
    if (bytes_per_pixel < 1u || bytes_per_pixel > 4u ||
        (size_t)width > SIZE_MAX / bytes_per_pixel) {
        return PS_ERR_TOO_LARGE;
    }
    stride = (size_t)width * bytes_per_pixel;
    if (stride > (size_t)INT32_MAX || (size_t)height > SIZE_MAX / stride) {
        return PS_ERR_TOO_LARGE;
    }
    bytes = stride * (size_t)height;
    if (bytes == 0) {
        return PS_ERR_INVALID;
    }
    memset(fb, 0, sizeof(*fb));
    fb->fd = -1;
    fb->mem = calloc(1, bytes);
    if (fb->mem == NULL) {
        return PS_ERR_NOMEM;
    }
    fb->mem_size = bytes;
    fb->mem_owned = true;
    fb->phys_w = width;
    fb->phys_h = height;
    fb->stride = (int32_t)stride;
    fb->bpp = bpp;
    fb->rotation = rotation;
    fb->width = width;
    fb->height = height;
    if (bpp == 16) {
        fb->r_off = 11;
        fb->r_len = 5;
        fb->g_off = 5;
        fb->g_len = 6;
        fb->b_off = 0;
        fb->b_len = 5;
    } else {
        fb->r_off = 16;
        fb->r_len = 8;
        fb->g_off = 8;
        fb->g_len = 8;
        fb->b_off = 0;
        fb->b_len = 8;
    }
    set_logical_size(fb);
    return PS_OK;
}

ps_err_t ps_fbdev_open_memory(ps_fbdev *fb, int32_t width, int32_t height) {
    return ps_fbdev_open_memory_ex(fb, width, height, 16, 0);
}

static void clear_buf(uint8_t *buf, const ps_fbdev *fb) {
    size_t total;
    uint32_t alpha;
    int32_t x, y;
    if (buf == NULL || fb->stride <= 0 || fb->phys_w <= 0 || fb->phys_h <= 0) {
        return;
    }
    total = (size_t)fb->stride * (size_t)fb->phys_h;
    memset(buf, 0, total);
    alpha = ps_fbdev_alpha_bits(fb);
    if (alpha == 0) {
        return;
    }
    for (y = 0; y < fb->phys_h; y++) {
        uint8_t *row = buf + (size_t)y * (size_t)fb->stride;
        for (x = 0; x < fb->phys_w; x++) {
            memcpy(row + (size_t)x * 4u, &alpha, sizeof(alpha));
        }
    }
}

void ps_fbdev_clear(ps_fbdev *fb) {
    if (fb == NULL) {
        return;
    }
    if (fb->pwrite_mode) {
        size_t row_bytes;
        uint32_t alpha;
        int32_t x, y;
        if (fb->row_buf == NULL || fb->fd < 0 || fb->phys_w <= 0 || fb->phys_h <= 0) {
            if (ps_fbdev_fallback_mmap(fb)) {
                clear_buf(fb->mem, fb);
            }
            return;
        }
        row_bytes = (size_t)fb->phys_w * 4u;
        memset(fb->row_buf, 0, row_bytes);
        alpha = ps_fbdev_alpha_bits(fb);
        if (alpha != 0) {
            for (x = 0; x < fb->phys_w; x++) {
                memcpy(fb->row_buf + (size_t)x * 4u, &alpha, sizeof(alpha));
            }
        }
        for (y = 0; y < fb->phys_h; y++) {
            if (!ps_fbdev_pwrite_row(fb, y, 0, fb->row_buf, row_bytes)) {
                if (ps_fbdev_fallback_mmap(fb)) {
                    clear_buf(fb->mem, fb);
                }
                return;
            }
        }
        return;
    }
    clear_buf(fb->mem, fb);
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
    if (fb->fd >= 0) {
        close(fb->fd);
    }
    memset(fb, 0, sizeof(*fb));
    fb->fd = -1;
}

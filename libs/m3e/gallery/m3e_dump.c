/*
 * Purpose: headless RGB565 gallery renderer that dumps every page in dark and light modes.
 * Ownership: owns the LVGL display, framebuffer and output paths for the run.
 * Thread/reentrancy: single-threaded; requires lv_init() then this main().
 * Allocation/lifetime: framebuffer lives for the process; PNG buffers per file.
 * Related: m3e_gallery_ui.c, m3e_png.c.
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "lvgl.h"

#include "m3e/m3e.h"
#include "m3e_gallery_ui.h"
#include "m3e_png.h"

#define DUMP_W 800
#define DUMP_H 480
#define SEED 0x3B82F6u

static uint16_t s_fb[DUMP_W * DUMP_H];

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    int32_t w = lv_area_get_width(area);
    int32_t h = lv_area_get_height(area);
    const uint16_t *src = (const uint16_t *)px_map;
    for (int32_t y = 0; y < h; y++) {
        memcpy(&s_fb[(size_t)(area->y1 + y) * DUMP_W + (size_t)area->x1],
               &src[(size_t)y * (size_t)w], (size_t)w * sizeof(uint16_t));
    }
    lv_display_flush_ready(disp);
}

int main(int argc, char **argv) {
    const char *out_dir = argc > 1 ? argv[1] : "gallery-out";
    if (mkdir(out_dir, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "cannot create %s: %s\n", out_dir, strerror(errno));
        return 1;
    }

    lv_init();
    lv_display_t *disp = lv_display_create(DUMP_W, DUMP_H);
    static uint16_t draw_buf[DUMP_W * DUMP_H];
    lv_display_set_buffers(disp, draw_buf, NULL, sizeof(draw_buf), LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_flush_cb(disp, flush_cb);

    lv_obj_t *screen = lv_screen_active();
    int count = 0;
    static const m3e_mode_t modes[] = {M3E_MODE_DARK, M3E_MODE_LIGHT};
    for (size_t m = 0; m < sizeof(modes) / sizeof(modes[0]); m++) {
        m3e_mode_t mode = modes[m];
        m3e_tokens_init(SEED, mode);
        for (int page = 0; page < m3e_gallery_page_count(); page++) {
            lv_anim_delete_all();
            m3e_gallery_build(screen, page, mode);
            lv_obj_invalidate(screen);
            lv_refr_now(disp);

            char path[512];
            int n = snprintf(path, sizeof(path), "%s/%s-%s.png", out_dir,
                             m3e_gallery_page_name(page), mode == M3E_MODE_DARK ? "dark" : "light");
            if (n < 0 || (size_t)n >= sizeof(path)) {
                fprintf(stderr, "output path too long for %s\n", out_dir);
                return 1;
            }
            if (m3e_png_write_rgb565(path, s_fb, DUMP_W, DUMP_H) != 0) {
                fprintf(stderr, "failed to write %s\n", path);
                return 1;
            }
            printf("%s\n", path);
            count++;
        }
    }
    printf("wrote %d gallery snapshots to %s\n", count, out_dir);
    lv_deinit();
    return 0;
}
